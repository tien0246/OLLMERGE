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
#include "llvm/Transforms/InstCombine/InstCombine.h"
#include "llvm/Transforms/Scalar/EarlyCSE.h"
#include "llvm/Transforms/Utils/Cloning.h"
#include "llvm/Transforms/Utils/Local.h"
#include "llvm/Transforms/Utils/PromoteMemToReg.h"
#include "llvm/Transforms/Utils/ValueMapper.h"

using namespace llvm;

namespace ollmerge {
namespace {

void remapAndFixReturns(Function &Src, ValueToValueMapTy &VMap, BasicBlock *RetBB, PHINode *RetPhi) {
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
      RetPhi->addIncoming(packToI64(RI->getReturnValue(), B), NewBB);
    } else {
      RetPhi->addIncoming(ConstantInt::get(Type::getInt64Ty(Src.getContext()), 0), NewBB);
    }

    BranchInst::Create(RetBB, RI);
    RI->eraseFromParent();
  }
}

void rewriteInternalCallsToDispatcher(Function &Merged, ArrayRef<Function *> Group, unsigned MaxArgs, raw_ostream *Log = nullptr) {
  DenseMap<const Function *, unsigned> SelectorByFunction;
  for (unsigned I = 0; I < Group.size(); ++I) {
    SelectorByFunction[Group[I]] = I;
  }

  std::size_t RewrittenCalls = 0;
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

      unsigned PackedCount = 0;
      for (Value *Arg : CI->args()) {
        PackedArgs.push_back(packToI64(Arg, B));
        ++PackedCount;
      }
      while (PackedCount < MaxArgs) {
        PackedArgs.push_back(ConstantInt::get(Type::getInt64Ty(Merged.getContext()), 0));
        ++PackedCount;
      }

      CallInst *DispatchCall = B.CreateCall(&Merged, PackedArgs);
      DispatchCall->setCallingConv(Merged.getCallingConv());

      if (CI->getType()->isVoidTy()) {
        CI->eraseFromParent();
        continue;
      }

      Value *Result = unpackFromI64(DispatchCall, CI->getType(), B);
      CI->replaceAllUsesWith(Result);
      CI->eraseFromParent();
      ++RewrittenCalls;
    }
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

Function *buildMergedDispatcher(Module &M, ArrayRef<Function *> Group, unsigned MaxArgs, unsigned DispatcherIndex, raw_ostream *Log) {
  LLVMContext &Ctx = M.getContext();
  SmallVector<Type *, 16> ParamTypes;
  ParamTypes.push_back(Type::getInt32Ty(Ctx));
  for (unsigned I = 0; I < MaxArgs; ++I) {
    ParamTypes.push_back(Type::getInt64Ty(Ctx));
  }
  FunctionType *MergedTy = FunctionType::get(Type::getInt64Ty(Ctx), ParamTypes, false);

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

  Argument *Selector = &*Merged->arg_begin();
  Selector->setName("selector");

  IRBuilder<> EntryBuilder(EntryBB);
  SwitchInst *Switch = EntryBuilder.CreateSwitch(Selector, DefaultBB, static_cast<unsigned>(Group.size()));

  emitTrapAndUnreachable(*DefaultBB);

  IRBuilder<> RetBuilder(RetBB);
  PHINode *RetPhi = RetBuilder.CreatePHI(Type::getInt64Ty(Ctx), 8, "retv64");
  RetBuilder.CreateRet(RetPhi);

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
    ++MergedArgIt;
    for (Argument &Arg : F->args()) {
      Value *PackedArg = &*MergedArgIt;
      Value *UnpackedArg = unpackFromI64(PackedArg, Arg.getType(), CaseBuilder);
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
    remapAndFixReturns(*F, VMap, RetBB, RetPhi);

    if (Log != nullptr) {
      *Log << "MergeFunction: dispatcher_case_done"
           << " index=" << I << " func=" << F->getName() << "\n";
      Log->flush();
    }
  }

  rewriteInternalCallsToDispatcher(*Merged, Group, MaxArgs, Log);
  if (Log != nullptr) {
    *Log << "MergeFunction: dispatcher_build_done"
         << " merged_func=" << Merged->getName() << "\n";
    Log->flush();
  }

  return Merged;
}

void rewriteFunctionAsWrapper(Function &F, Function &Merged, unsigned SelectorIndex, unsigned MaxArgs) {
  FunctionType *OrigTy = F.getFunctionType();
  LLVMContext &Ctx = F.getContext();

  F.deleteBody();
  BasicBlock *Entry = BasicBlock::Create(Ctx, "entry", &F);
  IRBuilder<> B(Entry);

  SmallVector<Value *, 16> Args;
  Args.push_back(ConstantInt::get(Type::getInt32Ty(Ctx), SelectorIndex));

  unsigned ArgIndex = 0;
  for (Argument &A : F.args()) {
    Args.push_back(packToI64(&A, B));
    ++ArgIndex;
  }
  while (ArgIndex < MaxArgs) {
    Args.push_back(ConstantInt::get(Type::getInt64Ty(Ctx), 0));
    ++ArgIndex;
  }

  CallInst *Call = B.CreateCall(&Merged, Args);
  Call->setCallingConv(Merged.getCallingConv());

  if (OrigTy->getReturnType()->isVoidTy()) {
    if (F.hasFnAttribute(Attribute::NoReturn)) {
      B.CreateUnreachable();
    } else {
      B.CreateRetVoid();
    }
    return;
  }

  B.CreateRet(unpackFromI64(Call, OrigTy->getReturnType(), B));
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

void canonicalizeMergedDispatcher(Function &F, int InstCombineMaxInsts, raw_ostream *Log) {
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

  const unsigned InstCount = countInstructions(F);
  const bool SkipByPolicy = InstCombineMaxInsts < 0;
  const bool SkipBySize = InstCombineMaxInsts > 0 && InstCount > static_cast<unsigned>(InstCombineMaxInsts);
  if (SkipByPolicy || SkipBySize) {
    logCanonicalizeStage(Log, F, "InstCombine", "skipped", 0);
    if (Log != nullptr) {
      *Log << "MergeFunction: canonicalize_instcombine_limit"
           << " func=" << F.getName() << " insts=" << InstCount << " max_insts=" << InstCombineMaxInsts << "\n";
      Log->flush();
    }
    return;
  }

  logCanonicalizeStage(Log, F, "InstCombine", "begin", 0);
  std::chrono::steady_clock::time_point CombineBegin = std::chrono::steady_clock::now();
  {
    FunctionPassManager CombineFPM;
    CombineFPM.addPass(InstCombinePass());
    CombineFPM.run(F, FAM);
  }
  std::chrono::steady_clock::time_point CombineEnd = std::chrono::steady_clock::now();
  const std::size_t CombineElapsedMs = static_cast<std::size_t>(std::chrono::duration_cast<std::chrono::milliseconds>(CombineEnd - CombineBegin).count());
  logCanonicalizeStage(Log, F, "InstCombine", "end", CombineElapsedMs);
}

} // namespace ollmerge
