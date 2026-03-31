#include "OLLMERGE/passes/MergeFunction/MergeFunctionDispatcher.h"

#include <chrono>
#include <string>

#include "OLLMERGE/Core/IRUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Analysis/AssumptionCache.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/PassManager.h"
#include "llvm/IR/Type.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Scalar/EarlyCSE.h"
#include "llvm/Transforms/Utils/Cloning.h"
#include "llvm/Transforms/Utils/Local.h"
#include "llvm/Transforms/Utils/PromoteMemToReg.h"
#include "llvm/Transforms/Utils/ValueMapper.h"

using namespace llvm;

namespace ollmerge {
namespace {

Value *extractDispatcherArgSlot(const LoadInst &LI, PointerType *I8PtrTy, IRBuilder<> &B) {
  const Value *LoadPtr = LI.getPointerOperand();
  if (LoadPtr == nullptr) {
    return nullptr;
  }

  if (LoadPtr->getType() == I8PtrTy) {
    return const_cast<Value *>(LoadPtr);
  }
  if (LoadPtr->getType()->isPointerTy()) {
    return B.CreateBitCast(const_cast<Value *>(LoadPtr), I8PtrTy);
  }

  Value *Slot = nullptr;
  if (auto *BC = dyn_cast<BitCastInst>(LoadPtr)) {
    Slot = BC->getOperand(0);
  } else if (auto *AS = dyn_cast<AddrSpaceCastInst>(LoadPtr)) {
    Slot = AS->getOperand(0);
  } else if (auto *CE = dyn_cast<ConstantExpr>(LoadPtr); CE != nullptr && CE->isCast()) {
    Slot = CE->getOperand(0);
  }

  if (Slot != nullptr && Slot->getType() == I8PtrTy) {
    return Slot;
  }
  return nullptr;
}

bool hasMemoryWriteBetween(const Instruction &Start, const Instruction &End) {
  if (Start.getParent() != End.getParent() || !Start.comesBefore(&End)) {
    return true;
  }

  for (const Instruction *I = Start.getNextNode(); I != nullptr && I != &End; I = I->getNextNode()) {
    if (I->mayWriteToMemory()) {
      return true;
    }
  }

  return false;
}

Value *tryReuseDispatcherArgSlot(Value *Arg, Type *ExpectedType, PointerType *I8PtrTy, CallBase &CB, IRBuilder<> &B) {
  LoadInst *LI = dyn_cast<LoadInst>(Arg);
  if (LI == nullptr || LI->getType() != ExpectedType) {
    return nullptr;
  }
  if (LI->isVolatile() || LI->isAtomic()) {
    return nullptr;
  }
  if (hasMemoryWriteBetween(*LI, CB)) {
    return nullptr;
  }
  return extractDispatcherArgSlot(*LI, I8PtrTy, B);
}

void remapAndFixReturns(Function &Src, ValueToValueMapTy &VMap, BasicBlock *RetBB, Value *RetSlotI8) {
  for (BasicBlock &OldBB : Src) {
    BasicBlock *NewBB = cast<BasicBlock>(VMap[&OldBB]);
    for (Instruction &I : *NewBB) {
      RemapInstruction(&I, VMap, RF_NoModuleLevelChanges | RF_IgnoreMissingLocals);
    }
  }

  for (BasicBlock &OldBB : Src) {
    BasicBlock *NewBB = cast<BasicBlock>(VMap[&OldBB]);
    ReturnInst *RI = dyn_cast<ReturnInst>(NewBB->getTerminator());
    if (RI == nullptr) {
      continue;
    }

    if (RI->getReturnValue() != nullptr) {
      IRBuilder<> B(RI);
      storeValueToI8Slot(RI->getReturnValue(), RetSlotI8, B);
    }

    BranchInst::Create(RetBB, RI);
    RI->eraseFromParent();
  }
}

void rewriteInternalCallsToDispatcher(Function &Merged, ArrayRef<Function *> Group, unsigned MaxArgs, SlotABIMetrics *Metrics = nullptr, raw_ostream *Log = nullptr) {
  DenseMap<const Function *, unsigned> SelectorByFunction;
  // Internal dispatch calls are synchronous, so one reusable slot per return
  // type is enough for the whole merged function.
  DenseMap<Type *, AllocaInst *> ReturnSlotByType;
  for (unsigned I = 0; I < Group.size(); ++I) {
    SelectorByFunction[Group[I]] = I;
  }

  std::size_t RewrittenCalls = 0;
  std::size_t ArgSlotCount = 0;
  std::size_t RetSlotCount = 0;
  std::size_t PaddingSlotCount = 0;
  PointerType *I8PtrTy = PointerType::getUnqual(Type::getInt8Ty(Merged.getContext()));
  for (BasicBlock &BB : Merged) {
    for (BasicBlock::iterator It = BB.begin(), End = BB.end(); It != End;) {
      Instruction *Inst = &*It++;
      CallInst *CI = dyn_cast<CallInst>(Inst);
      if (CI == nullptr) {
        continue;
      }

      Function *Callee = CI->getCalledFunction();
      if (Callee == nullptr) {
        continue;
      }

      DenseMap<const Function *, unsigned>::iterator SelIt = SelectorByFunction.find(Callee);
      if (SelIt == SelectorByFunction.end()) {
        continue;
      }

      IRBuilder<> B(CI);
      SmallVector<Value *, 16> PackedArgs;
      PackedArgs.push_back(ConstantInt::get(Type::getInt32Ty(Merged.getContext()), SelIt->second));
      AllocaInst *RetSlot = nullptr;
      if (CI->getType()->isVoidTy()) {
        PackedArgs.push_back(ConstantPointerNull::get(I8PtrTy));
      } else {
        DenseMap<Type *, AllocaInst *>::iterator RetIt = ReturnSlotByType.find(CI->getType());
        if (RetIt == ReturnSlotByType.end()) {
          RetSlot = createEntryAlloca(Merged, CI->getType(), "dispatch.ret.slot");
          ReturnSlotByType[CI->getType()] = RetSlot;
          ++RetSlotCount;
        } else {
          RetSlot = RetIt->second;
        }
        PackedArgs.push_back(B.CreateBitCast(RetSlot, I8PtrTy));
      }

      unsigned PackedCount = 0;
      for (unsigned ArgNo = 0; ArgNo < CI->arg_size(); ++ArgNo) {
        Value *Arg = CI->getArgOperand(ArgNo);
        Value *ReusableSlot = tryReuseDispatcherArgSlot(Arg, CI->getFunctionType()->getParamType(ArgNo), I8PtrTy, *CI, B);
        if (ReusableSlot != nullptr) {
          PackedArgs.push_back(ReusableSlot);
          ++PackedCount;
          continue;
        }
        AllocaInst *ArgSlot = createEntryAlloca(Merged, Arg->getType(), "dispatch.arg.slot");
        B.CreateStore(Arg, ArgSlot);
        PackedArgs.push_back(B.CreateBitCast(ArgSlot, I8PtrTy));
        ++PackedCount;
        ++ArgSlotCount;
      }
      while (PackedCount < MaxArgs) {
        PackedArgs.push_back(ConstantPointerNull::get(I8PtrTy));
        ++PackedCount;
        ++PaddingSlotCount;
      }

      CallInst *DispatchCall = B.CreateCall(&Merged, PackedArgs);
      DispatchCall->setCallingConv(Merged.getCallingConv());

      if (CI->getType()->isVoidTy()) {
        CI->eraseFromParent();
      ++RewrittenCalls;
      continue;
      }

      Value *Result = B.CreateLoad(CI->getType(), RetSlot);
      CI->replaceAllUsesWith(Result);
      CI->eraseFromParent();
      ++RewrittenCalls;
    }
  }

  if (Metrics != nullptr) {
    Metrics->InternalCallsRewritten += RewrittenCalls;
    Metrics->InternalCallArgSlots += ArgSlotCount;
    Metrics->InternalCallRetSlots += RetSlotCount;
    Metrics->InternalCallPaddingSlots += PaddingSlotCount;
  }

  if (Log != nullptr) {
    *Log << "MergeFunction: internal_call_rewrite_done"
         << " merged_func=" << Merged.getName() << " rewritten_calls=" << RewrittenCalls << "\n";
    Log->flush();
  }
}

void logCanonicalizeStage(raw_ostream *Log, const Function &F, const char *Stage, const char *Phase, std::size_t Ms) {
  if (Log == nullptr) {
    return;
  }

  *Log << "MergeFunction: canonicalize_stage"
       << " func=" << F.getName() << " stage=" << Stage << " phase=" << Phase << " blocks=" << F.size() << " insts=" << countInstructions(F);
  if (std::string(Phase) == "end") {
    *Log << " elapsed_ms=" << Ms;
  }
  *Log << "\n";
  Log->flush();
}

} // namespace

bool explodeToOneInstructionBlocks(Function &F, std::size_t &SplitCounter, raw_ostream *Log) {
  if (F.isDeclaration() || F.empty()) {
    return false;
  }

  const std::size_t StartSplitCounter = SplitCounter;
  const unsigned LocalSplitCount = splitToSinglePayloadBlocks(F);
  SplitCounter += LocalSplitCount;

  if (Log != nullptr) {
    *Log << "MergeFunction: split_done"
         << " func=" << F.getName() << " local_splits=" << (SplitCounter - StartSplitCounter) << " total_splits=" << SplitCounter << "\n";
    Log->flush();
  }

  return LocalSplitCount != 0;
}

Function *buildMergedDispatcher(Module &M, ArrayRef<Function *> Group, unsigned MaxArgs, unsigned DispatcherIndex, SlotABIMetrics *Metrics, raw_ostream *Log) {
  LLVMContext &Ctx = M.getContext();
  SmallVector<Type *, 16> ParamTypes;
  PointerType *I8PtrTy = PointerType::getUnqual(Type::getInt8Ty(Ctx));
  ParamTypes.push_back(Type::getInt32Ty(Ctx));
  ParamTypes.push_back(I8PtrTy);
  for (unsigned I = 0; I < MaxArgs; ++I) {
    ParamTypes.push_back(I8PtrTy);
  }
  FunctionType *MergedTy = FunctionType::get(Type::getVoidTy(Ctx), ParamTypes, false);

  const std::string DispatcherName = "__ollmerge_merged_" + std::to_string(DispatcherIndex);
  Function *Merged = Function::Create(MergedTy, GlobalValue::InternalLinkage, DispatcherName, &M);
  Merged->setCallingConv(CallingConv::C);
  Merged->addFnAttr(Attribute::NoInline);

  if (Log != nullptr) {
    *Log << "MergeFunction: dispatcher_build_begin"
         << " merged_func=" << Merged->getName() << " case_count=" << Group.size() << " max_args=" << MaxArgs << "\n";
    Log->flush();
  }

  BasicBlock *EntryBB = BasicBlock::Create(Ctx, "entry", Merged);
  BasicBlock *DefaultBB = BasicBlock::Create(Ctx, "invalid", Merged);
  BasicBlock *RetBB = BasicBlock::Create(Ctx, "ret", Merged);

  Function::arg_iterator ArgIt = Merged->arg_begin();
  Argument *Selector = &*ArgIt++;
  Selector->setName("selector");
  Argument *RetSlotI8 = &*ArgIt++;
  RetSlotI8->setName("ret.slot");

  IRBuilder<> EntryBuilder(EntryBB);
  SwitchInst *Switch = EntryBuilder.CreateSwitch(Selector, DefaultBB, static_cast<unsigned>(Group.size()));

  emitTrapAndUnreachable(*DefaultBB);

  IRBuilder<> RetBuilder(RetBB);
  RetBuilder.CreateRetVoid();

  for (unsigned I = 0; I < Group.size(); ++I) {
    Function *F = Group[I];
    if (Log != nullptr) {
      *Log << "MergeFunction: dispatcher_case_begin"
           << " index=" << I << " func=" << F->getName() << " blocks=" << F->size() << " insts=" << countInstructions(*F) << "\n";
      Log->flush();
    }

    BasicBlock *CaseBB = BasicBlock::Create(Ctx, "case." + F->getName().str(), Merged);
    Switch->addCase(ConstantInt::get(Type::getInt32Ty(Ctx), I), CaseBB);
    IRBuilder<> CaseBuilder(CaseBB);

    SmallVector<AllocaInst *, 16> SourceEntryAllocas;
    for (Instruction &Inst : F->getEntryBlock()) {
      if (Inst.isDebugOrPseudoInst()) {
        continue;
      }
      AllocaInst *AI = dyn_cast<AllocaInst>(&Inst);
      if (AI == nullptr || !AI->isStaticAlloca()) {
        continue;
      }
      SourceEntryAllocas.push_back(AI);
    }

    ValueToValueMapTy VMap;
    Function::arg_iterator MergedArgIt = Merged->arg_begin();
    ++MergedArgIt; // selector
    ++MergedArgIt; // ret.slot
    for (Argument &Arg : F->args()) {
      Value *PackedArgSlot = &*MergedArgIt;
      Value *UnpackedArg = loadValueFromI8Slot(Arg.getType(), PackedArgSlot, CaseBuilder);
      VMap[&Arg] = UnpackedArg;
      ++MergedArgIt;
    }

    for (BasicBlock &BB : *F) {
      BasicBlock *ClonedBB = CloneBasicBlock(&BB, VMap, ".m", Merged);
      VMap[&BB] = ClonedBB;
    }

    Instruction *AllocaInsertPt = EntryBB->getTerminator();
    for (AllocaInst *SourceAI : SourceEntryAllocas) {
      AllocaInst *ClonedAI = dyn_cast_or_null<AllocaInst>(VMap.lookup(SourceAI));
      if (ClonedAI == nullptr) {
        continue;
      }
      ClonedAI->moveBefore(AllocaInsertPt);
    }

    CaseBuilder.CreateBr(cast<BasicBlock>(VMap[&F->getEntryBlock()]));
    remapAndFixReturns(*F, VMap, RetBB, RetSlotI8);

    if (Log != nullptr) {
      *Log << "MergeFunction: dispatcher_case_done"
           << " index=" << I << " func=" << F->getName() << "\n";
      Log->flush();
    }
  }

  rewriteInternalCallsToDispatcher(*Merged, Group, MaxArgs, Metrics, Log);
  if (Log != nullptr) {
    *Log << "MergeFunction: dispatcher_build_done"
         << " merged_func=" << Merged->getName() << "\n";
    Log->flush();
  }

  return Merged;
}

void rewriteFunctionAsWrapper(Function &F, Function &Merged, unsigned SelectorIndex, unsigned MaxArgs, SlotABIMetrics *Metrics) {
  FunctionType *OrigTy = F.getFunctionType();
  LLVMContext &Ctx = F.getContext();
  PointerType *I8PtrTy = PointerType::getUnqual(Type::getInt8Ty(Ctx));

  F.deleteBody();
  BasicBlock *Entry = BasicBlock::Create(Ctx, "entry", &F);
  IRBuilder<> B(Entry);

  SmallVector<Value *, 16> Args;
  Args.push_back(ConstantInt::get(Type::getInt32Ty(Ctx), SelectorIndex));
  AllocaInst *RetSlot = nullptr;
  if (OrigTy->getReturnType()->isVoidTy()) {
    Args.push_back(ConstantPointerNull::get(I8PtrTy));
  } else {
    RetSlot = B.CreateAlloca(OrigTy->getReturnType(), nullptr, "ret.slot");
    Args.push_back(B.CreateBitCast(RetSlot, I8PtrTy));
    if (Metrics != nullptr) {
      ++Metrics->WrapperRetSlots;
    }
  }

  unsigned ArgIndex = 0;
  for (Argument &A : F.args()) {
    AllocaInst *ArgSlot = B.CreateAlloca(A.getType(), nullptr, "arg.slot");
    B.CreateStore(&A, ArgSlot);
    Args.push_back(B.CreateBitCast(ArgSlot, I8PtrTy));
    ++ArgIndex;
    if (Metrics != nullptr) {
      ++Metrics->WrapperArgSlots;
    }
  }
  while (ArgIndex < MaxArgs) {
    Args.push_back(ConstantPointerNull::get(I8PtrTy));
    ++ArgIndex;
    if (Metrics != nullptr) {
      ++Metrics->WrapperPaddingSlots;
    }
  }

  if (Metrics != nullptr) {
    ++Metrics->WrapperFunctionsRewritten;
  }

  CallInst *DispatchCall = B.CreateCall(&Merged, Args);
  (void)DispatchCall;
  DispatchCall->setCallingConv(Merged.getCallingConv());

  if (OrigTy->getReturnType()->isVoidTy()) {
    if (F.hasFnAttribute(Attribute::NoReturn)) {
      B.CreateUnreachable();
    } else {
      B.CreateRetVoid();
    }
    return;
  }

  B.CreateRet(B.CreateLoad(OrigTy->getReturnType(), RetSlot));
}

void promoteEntryAllocas(Function &F) {
  if (F.empty()) {
    return;
  }

  BasicBlock &Entry = F.getEntryBlock();
  SmallVector<AllocaInst *, 16> Allocas;
  for (Instruction &I : Entry) {
    AllocaInst *AI = dyn_cast<AllocaInst>(&I);
    if (AI == nullptr) {
      continue;
    }
    if (isAllocaPromotable(AI)) {
      Allocas.push_back(AI);
    }
  }

  if (Allocas.empty()) {
    return;
  }

  DominatorTree DT(F);
  AssumptionCache AC(F);
  PromoteMemToReg(Allocas, DT, &AC);
}

void canonicalizeMergedDispatcher(Function &F, raw_ostream *Log) {
  PassBuilder PB;
  LoopAnalysisManager LAM;
  FunctionAnalysisManager FAM;
  CGSCCAnalysisManager CGAM;
  ModuleAnalysisManager MAM;

  PB.registerLoopAnalyses(LAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerModuleAnalyses(MAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  logCanonicalizeStage(Log, F, "EarlyCSE", "begin", 0);
  std::chrono::steady_clock::time_point EarlyBegin = std::chrono::steady_clock::now();
  {
    FunctionPassManager EarlyFPM;
    EarlyFPM.addPass(EarlyCSEPass());
    EarlyFPM.run(F, FAM);
  }
  std::chrono::steady_clock::time_point EarlyEnd = std::chrono::steady_clock::now();
  const std::size_t ElapsedMs = static_cast<std::size_t>(std::chrono::duration_cast<std::chrono::milliseconds>(EarlyEnd - EarlyBegin).count());
  logCanonicalizeStage(Log, F, "EarlyCSE", "end", ElapsedMs);

  logCanonicalizeStage(Log, F, "InstCombine", "skipped", 0);
  if (Log != nullptr) {
    *Log << "MergeFunction: canonicalize_instcombine_skipped"
         << " func=" << F.getName() << " policy=fixed_off"
         << " insts=" << countInstructions(F) << "\n";
    Log->flush();
  }
}

} // namespace ollmerge
