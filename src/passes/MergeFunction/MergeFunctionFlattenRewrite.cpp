#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenRewrite.h"

#include <functional>
#include <map>
#include <string>
#include <utility>

#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenDedup.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Intrinsics.h"

using namespace llvm;

namespace ollmerge {
namespace {

bool mustKeepExactOperand(const Instruction &Inst, unsigned OpIndex) {
  if (const CallBase *CB = dyn_cast<CallBase>(&Inst)) {
    if (CB->isCallee(&CB->getOperandUse(OpIndex))) {
      return true;
    }

    for (unsigned ArgNo = 0; ArgNo < CB->arg_size(); ++ArgNo) {
      if (&CB->getArgOperandUse(ArgNo) != &CB->getOperandUse(OpIndex)) {
        continue;
      }
      if (CB->paramHasAttr(ArgNo, Attribute::ImmArg)) {
        return true;
      }
      break;
    }
  }

  if (isa<GetElementPtrInst>(Inst) && OpIndex > 0) {
    return true;
  }

  return false;
}

bool retargetDispatchCases(SwitchInst &DispatchSwitch, ArrayRef<ConstantInt *> SrcStates, ArrayRef<BasicBlock *> NewTargets) {
  if (SrcStates.size() != NewTargets.size()) {
    return false;
  }
  if (SrcStates.empty()) {
    return true;
  }

  DenseMap<ConstantInt *, BasicBlock *> TargetByState;
  for (unsigned I = 0; I < SrcStates.size(); ++I) {
    TargetByState[SrcStates[I]] = NewTargets[I];
  }

  unsigned Patched = 0;
  for (SwitchInst::CaseHandle Case : DispatchSwitch.cases()) {
    DenseMap<ConstantInt *, BasicBlock *>::iterator It = TargetByState.find(Case.getCaseValue());
    if (It == TargetByState.end()) {
      continue;
    }
    Case.setSuccessor(It->second);
    ++Patched;
  }
  return Patched == SrcStates.size();
}

} // namespace

bool rewriteBlockToDispatcher(BasicBlock &BB, DenseMap<BasicBlock *, ConstantInt *> &StateMap, AllocaInst *StateSlot, BasicBlock *DispatchBB) {
  Instruction *Term = BB.getTerminator();
  if (isa<ReturnInst>(Term) || isa<UnreachableInst>(Term)) {
    return true;
  }

  IRBuilder<> B(Term);
  Value *NextState = nullptr;

  if (BranchInst *Br = dyn_cast<BranchInst>(Term)) {
    if (Br->isUnconditional()) {
      if (!getStateForSuccessor(Br->getSuccessor(0), StateMap, NextState)) {
        return false;
      }
    } else {
      Value *TrueState = nullptr;
      Value *FalseState = nullptr;
      if (!getStateForSuccessor(Br->getSuccessor(0), StateMap, TrueState)) {
        return false;
      }
      if (!getStateForSuccessor(Br->getSuccessor(1), StateMap, FalseState)) {
        return false;
      }
      NextState = B.CreateSelect(Br->getCondition(), TrueState, FalseState);
    }
  } else if (SwitchInst *SI = dyn_cast<SwitchInst>(Term)) {
    if (!getStateForSuccessor(SI->getDefaultDest(), StateMap, NextState)) {
      return false;
    }
    for (SwitchInst::CaseHandle Case : SI->cases()) {
      Value *CaseState = nullptr;
      if (!getStateForSuccessor(Case.getCaseSuccessor(), StateMap, CaseState)) {
        return false;
      }
      Value *IsMatch = B.CreateICmpEQ(SI->getCondition(), Case.getCaseValue());
      NextState = B.CreateSelect(IsMatch, CaseState, NextState);
    }
  } else {
    return false;
  }

  B.CreateStore(NextState, StateSlot);
  B.CreateBr(DispatchBB);
  Term->eraseFromParent();
  return true;
}

bool groupNeedsLocalDispatch(ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap) {
  if (Members.size() < 2) {
    return false;
  }

  ConstantInt *FirstDstState = nullptr;
  for (BasicBlock *Member : Members) {
    const BranchInst *Br = dyn_cast<BranchInst>(Member->getTerminator());
    if (Br == nullptr || !Br->isUnconditional()) {
      return true;
    }

    DenseMap<BasicBlock *, ConstantInt *>::iterator DstIt = StateMap.find(Br->getSuccessor(0));
    if (DstIt == StateMap.end()) {
      return true;
    }

    if (FirstDstState == nullptr) {
      FirstDstState = DstIt->second;
      continue;
    }
    if (DstIt->second != FirstDstState) {
      return true;
    }
  }

  return false;
}

bool rewriteGroupedUncondBlockToDispatcher(BasicBlock &Rep, ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap, AllocaInst *StateSlot, BasicBlock *DispatchBB, SwitchInst &DispatchSwitch) {
  if (Members.empty()) {
    return false;
  }

  SmallVector<std::pair<ConstantInt *, ConstantInt *>, 8> Routes;
  Routes.reserve(Members.size());
  for (BasicBlock *Member : Members) {
    BranchInst *Br = dyn_cast<BranchInst>(Member->getTerminator());
    if (Br == nullptr || !Br->isUnconditional()) {
      return false;
    }
    DenseMap<BasicBlock *, ConstantInt *>::iterator SrcIt = StateMap.find(Member);
    DenseMap<BasicBlock *, ConstantInt *>::iterator DstIt = StateMap.find(Br->getSuccessor(0));
    if (SrcIt == StateMap.end() || DstIt == StateMap.end()) {
      return false;
    }
    Routes.emplace_back(SrcIt->second, DstIt->second);
  }

  LLVMContext &Ctx = Rep.getContext();
  Function *Parent = Rep.getParent();
  Type *StateTy = StateSlot->getAllocatedType();
  IntegerType *StateIntTy = dyn_cast<IntegerType>(StateTy);
  if (StateIntTy == nullptr) {
    return false;
  }

  AllocaInst *LocalStateSlot = createLocalStateSlot(*Parent, StateTy, Rep.getName() + ".state.local");
  SmallVector<ConstantInt *, 8> RouteStates;
  SmallVector<ConstantInt *, 8> LocalStateIds;
  SmallVector<BasicBlock *, 8> RouteEntryBBs;
  RouteStates.reserve(Routes.size());
  LocalStateIds.reserve(Routes.size());
  RouteEntryBBs.reserve(Routes.size());
  for (unsigned I = 0; I < Routes.size(); ++I) {
    RouteStates.push_back(Routes[I].first);
    LocalStateIds.push_back(ConstantInt::get(StateIntTy, static_cast<uint64_t>(I + 1)));
    RouteEntryBBs.push_back(BasicBlock::Create(Ctx, Rep.getName() + ".state.route.entry", Parent, DispatchBB));
  }
  if (!retargetDispatchCases(DispatchSwitch, RouteStates, RouteEntryBBs)) {
    return false;
  }

  Instruction *OldTerm = Rep.getTerminator();
  IRBuilder<> B(OldTerm);

  BasicBlock *StateDispatchBB = BasicBlock::Create(Ctx, Rep.getName() + ".state.dispatch", Parent, DispatchBB);
  BasicBlock *StateDefaultBB = BasicBlock::Create(Ctx, Rep.getName() + ".state.default", Parent, DispatchBB);

  B.CreateBr(StateDispatchBB);
  OldTerm->eraseFromParent();

  for (unsigned I = 0; I < Routes.size(); ++I) {
    IRBuilder<> RouteEntryBuilder(RouteEntryBBs[I]);
    RouteEntryBuilder.CreateStore(LocalStateIds[I], LocalStateSlot);
    RouteEntryBuilder.CreateBr(StateDispatchBB);
  }

  IRBuilder<> StateBuilder(StateDispatchBB);
  LoadInst *LocalState = StateBuilder.CreateLoad(StateTy, LocalStateSlot, "state.local.in");
  SwitchInst *StateSwitch = StateBuilder.CreateSwitch(LocalState, StateDefaultBB, Routes.size());
  for (unsigned I = 0; I < Routes.size(); ++I) {
    BasicBlock *StoreBB = BasicBlock::Create(Ctx, Rep.getName() + ".state.case", Parent, DispatchBB);
    IRBuilder<> StoreBuilder(StoreBB);
    StoreBuilder.CreateStore(Routes[I].second, StateSlot);
    StoreBuilder.CreateBr(DispatchBB);
    StateSwitch->addCase(LocalStateIds[I], StoreBB);
  }

  IRBuilder<> DefaultBuilder(StateDefaultBB);
  Function *Trap = Intrinsic::getDeclaration(Parent->getParent(), Intrinsic::trap);
  DefaultBuilder.CreateCall(Trap);
  DefaultBuilder.CreateUnreachable();

  return true;
}

bool canRewriteGroupedInstructionBlock(BasicBlock &Rep, ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap) {
  if (Members.size() < 2) {
    return false;
  }

  const char *RepUnsafeReason = nullptr;
  if (!isSafePayloadForShapeDedup(Rep, /*RequireEmptyPayload=*/false, &RepUnsafeReason)) {
    return false;
  }

  SmallVector<const Instruction *, 16> RepPayload;
  collectPayloadInstructions(Rep, RepPayload);
  if (RepPayload.empty()) {
    return false;
  }

  const std::string ShapeKey = buildBlockShapeKey(Rep);
  if (ShapeKey.empty()) {
    return false;
  }

  struct RouteInstRef {
    const BasicBlock *Block = nullptr;
    SmallVector<const Instruction *, 16> Payload;
    DenseMap<const Instruction *, unsigned> PayloadIndex;
  };

  DenseMap<const Instruction *, unsigned> RepPayloadIndex;
  for (unsigned I = 0; I < RepPayload.size(); ++I) {
    RepPayloadIndex[RepPayload[I]] = I;
  }

  SmallVector<RouteInstRef, 8> Routes;
  Routes.reserve(Members.size());
  for (BasicBlock *Member : Members) {
    const char *MemberUnsafeReason = nullptr;
    if (!isSafePayloadForShapeDedup(*Member, /*RequireEmptyPayload=*/false, &MemberUnsafeReason)) {
      return false;
    }

    BranchInst *Br = dyn_cast<BranchInst>(Member->getTerminator());
    if (Br == nullptr || !Br->isUnconditional()) {
      return false;
    }
    if (buildBlockShapeKey(*Member) != ShapeKey) {
      return false;
    }

    SmallVector<const Instruction *, 16> RoutePayload;
    collectPayloadInstructions(*Member, RoutePayload);
    if (RoutePayload.size() != RepPayload.size()) {
      return false;
    }

    DenseMap<BasicBlock *, ConstantInt *>::iterator SrcIt = StateMap.find(Member);
    DenseMap<BasicBlock *, ConstantInt *>::iterator DstIt = StateMap.find(Br->getSuccessor(0));
    if (SrcIt == StateMap.end() || DstIt == StateMap.end()) {
      return false;
    }

    RouteInstRef Route;
    Route.Block = Member;
    Route.Payload = std::move(RoutePayload);
    for (unsigned I = 0; I < Route.Payload.size(); ++I) {
      Route.PayloadIndex[Route.Payload[I]] = I;
    }
    Routes.push_back(std::move(Route));
  }

  for (unsigned InstIndex = 0; InstIndex < RepPayload.size(); ++InstIndex) {
    const Instruction *RepInst = RepPayload[InstIndex];
    if (!isSafeInstructionForGroupedShapeDedup(*RepInst)) {
      return false;
    }

    for (unsigned OpIndex = 0; OpIndex < RepInst->getNumOperands(); ++OpIndex) {
      Value *RepOp = RepInst->getOperand(OpIndex);
      Type *ExpectedTy = RepOp->getType();
      const Instruction *RepOpInst = dyn_cast<Instruction>(RepOp);
      const bool KeepExact = mustKeepExactOperand(*RepInst, OpIndex);
      const bool RepOpIsInternal = RepOpInst != nullptr && RepOpInst->getParent() == &Rep && RepPayloadIndex.count(RepOpInst) != 0;

      for (const RouteInstRef &Route : Routes) {
        const Instruction *RouteInst = Route.Payload[InstIndex];
        if (!isSafeInstructionForGroupedShapeDedup(*RouteInst)) {
          return false;
        }
        Value *RouteOp = RouteInst->getOperand(OpIndex);
        if (RouteOp->getType() != ExpectedTy) {
          return false;
        }

        if (RepOpIsInternal) {
          unsigned DepIdx = RepPayloadIndex.lookup(RepOpInst);
          if (DepIdx >= InstIndex) {
            return false;
          }
          const Instruction *RouteOpInst = dyn_cast<Instruction>(RouteOp);
          if (RouteOpInst == nullptr || RouteOpInst->getParent() != Route.Block) {
            return false;
          }
          if (Route.PayloadIndex.count(RouteOpInst) == 0 || Route.PayloadIndex.lookup(RouteOpInst) != DepIdx) {
            return false;
          }
          continue;
        }

        if (KeepExact) {
          if (RouteOp != RepOp) {
            return false;
          }
          continue;
        }

        if (!RepOp->getType()->isFirstClassType()) {
          if (RouteOp != RepOp) {
            return false;
          }
          continue;
        }
        if (!isPortableGroupedOperand(RepOp, *Rep.getParent()) || !isPortableGroupedOperand(RouteOp, *Rep.getParent())) {
          return false;
        }
      }
    }
  }

  return true;
}

bool rewriteGroupedInstructionBlockToDispatcher(BasicBlock &Rep, ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap, AllocaInst *StateSlot, BasicBlock *DispatchBB, SwitchInst &DispatchSwitch) {
  if (Members.size() < 2) {
    return false;
  }

  if (!canRewriteGroupedInstructionBlock(Rep, Members, StateMap)) {
    return false;
  }

  SmallVector<Instruction *, 16> RepPayload;
  collectPayloadInstructions(Rep, RepPayload);
  if (RepPayload.empty()) {
    return false;
  }
  const std::string ShapeKey = buildBlockShapeKey(Rep);
  if (ShapeKey.empty()) {
    return false;
  }

  struct RouteInst {
    ConstantInt *SrcState = nullptr;
    ConstantInt *DstState = nullptr;
    BasicBlock *Block = nullptr;
    SmallVector<Instruction *, 16> Payload;
    DenseMap<Instruction *, unsigned> PayloadIndex;
  };

  SmallVector<RouteInst, 8> Routes;
  Routes.reserve(Members.size());
  for (BasicBlock *Member : Members) {
    BranchInst *Br = dyn_cast<BranchInst>(Member->getTerminator());
    if (Br == nullptr || !Br->isUnconditional()) {
      return false;
    }

    if (buildBlockShapeKey(*Member) != ShapeKey) {
      return false;
    }

    SmallVector<Instruction *, 16> RoutePayload;
    collectPayloadInstructions(*Member, RoutePayload);
    if (RoutePayload.size() != RepPayload.size()) {
      return false;
    }

    DenseMap<BasicBlock *, ConstantInt *>::iterator SrcIt = StateMap.find(Member);
    DenseMap<BasicBlock *, ConstantInt *>::iterator DstIt = StateMap.find(Br->getSuccessor(0));
    if (SrcIt == StateMap.end() || DstIt == StateMap.end()) {
      return false;
    }

    RouteInst Route;
    Route.SrcState = SrcIt->second;
    Route.DstState = DstIt->second;
    Route.Block = Member;
    Route.Payload = std::move(RoutePayload);
    for (unsigned I = 0; I < Route.Payload.size(); ++I) {
      Route.PayloadIndex[Route.Payload[I]] = I;
    }
    Routes.push_back(std::move(Route));
  }

  DenseMap<Instruction *, unsigned> RepPayloadIndex;
  for (unsigned I = 0; I < RepPayload.size(); ++I) {
    RepPayloadIndex[RepPayload[I]] = I;
  }

  for (unsigned InstIndex = 0; InstIndex < RepPayload.size(); ++InstIndex) {
    Instruction *RepInst = RepPayload[InstIndex];
    if (!isSafeInstructionForGroupedShapeDedup(*RepInst)) {
      return false;
    }

    for (unsigned OpIndex = 0; OpIndex < RepInst->getNumOperands(); ++OpIndex) {
      Value *RepOp = RepInst->getOperand(OpIndex);
      Type *ExpectedTy = RepOp->getType();
      const Instruction *RepOpInst = dyn_cast<Instruction>(RepOp);
      const bool KeepExact = mustKeepExactOperand(*RepInst, OpIndex);
      const bool RepOpIsInternal = RepOpInst != nullptr && RepOpInst->getParent() == &Rep && RepPayloadIndex.count(RepOpInst) != 0;

      for (const RouteInst &Route : Routes) {
        Instruction *RouteInst = Route.Payload[InstIndex];
        if (!isSafeInstructionForGroupedShapeDedup(*RouteInst)) {
          return false;
        }
        Value *RouteOp = RouteInst->getOperand(OpIndex);
        if (RouteOp->getType() != ExpectedTy) {
          return false;
        }

        if (RepOpIsInternal) {
          unsigned DepIdx = RepPayloadIndex.lookup(const_cast<Instruction *>(RepOpInst));
          if (DepIdx >= InstIndex) {
            return false;
          }
          Instruction *RouteOpInst = dyn_cast<Instruction>(RouteOp);
          if (RouteOpInst == nullptr || RouteOpInst->getParent() != Route.Block) {
            return false;
          }
          if (Route.PayloadIndex.count(RouteOpInst) == 0 || Route.PayloadIndex.lookup(RouteOpInst) != DepIdx) {
            return false;
          }
          continue;
        }

        if (KeepExact) {
          if (RouteOp != RepOp) {
            return false;
          }
          continue;
        }

        if (!RepOp->getType()->isFirstClassType()) {
          if (RouteOp != RepOp) {
            return false;
          }
          continue;
        }
        if (!isPortableGroupedOperand(RepOp, *Rep.getParent()) || !isPortableGroupedOperand(RouteOp, *Rep.getParent())) {
          return false;
        }
      }
    }
  }

  LLVMContext &Ctx = Rep.getContext();
  Function *Parent = Rep.getParent();
  Type *StateTy = StateSlot->getAllocatedType();
  IntegerType *StateIntTy = dyn_cast<IntegerType>(StateTy);
  if (StateIntTy == nullptr) {
    return false;
  }
  AllocaInst *LocalStateSlot = createLocalStateSlot(*Parent, StateTy, Rep.getName() + ".shape.local");
  SmallVector<ConstantInt *, 8> RouteStates;
  SmallVector<ConstantInt *, 8> LocalStateIds;
  SmallVector<BasicBlock *, 8> RouteEntryBBs;
  RouteStates.reserve(Routes.size());
  LocalStateIds.reserve(Routes.size());
  RouteEntryBBs.reserve(Routes.size());
  for (unsigned I = 0; I < Routes.size(); ++I) {
    RouteStates.push_back(Routes[I].SrcState);
    LocalStateIds.push_back(ConstantInt::get(StateIntTy, static_cast<uint64_t>(I + 1)));
    RouteEntryBBs.push_back(BasicBlock::Create(Ctx, Rep.getName() + ".shape.route.entry", Parent, DispatchBB));
  }
  if (!retargetDispatchCases(DispatchSwitch, RouteStates, RouteEntryBBs)) {
    return false;
  }

  Instruction *OldTerm = Rep.getTerminator();
  IRBuilder<> StateBuilder(OldTerm);

  BasicBlock *StateDispatchBB = BasicBlock::Create(Ctx, Rep.getName() + ".shape.dispatch", Parent, DispatchBB);
  BasicBlock *StateDefaultBB = BasicBlock::Create(Ctx, Rep.getName() + ".shape.default", Parent, DispatchBB);
  BasicBlock *ExecBB = BasicBlock::Create(Ctx, Rep.getName() + ".shape.exec", Parent, DispatchBB);

  SmallVector<BasicBlock *, 8> RouteBlocks;
  RouteBlocks.reserve(Routes.size());

  for (unsigned I = 0; I < Routes.size(); ++I) {
    RouteBlocks.push_back(BasicBlock::Create(Ctx, Rep.getName() + ".shape.route", Parent, DispatchBB));
  }

  StateBuilder.CreateBr(StateDispatchBB);
  OldTerm->eraseFromParent();

  for (unsigned I = 0; I < Routes.size(); ++I) {
    IRBuilder<> RouteEntryBuilder(RouteEntryBBs[I]);
    RouteEntryBuilder.CreateStore(LocalStateIds[I], LocalStateSlot);
    RouteEntryBuilder.CreateBr(StateDispatchBB);
  }

  IRBuilder<> DispatchBuilder(StateDispatchBB);
  LoadInst *LocalState = DispatchBuilder.CreateLoad(StateTy, LocalStateSlot, "state.local.in");
  SwitchInst *StateSwitch = DispatchBuilder.CreateSwitch(LocalState, StateDefaultBB, Routes.size());
  for (unsigned I = 0; I < Routes.size(); ++I) {
    StateSwitch->addCase(LocalStateIds[I], RouteBlocks[I]);
  }

  for (BasicBlock *RouteBB : RouteBlocks) {
    IRBuilder<> RouteBuilder(RouteBB);
    RouteBuilder.CreateBr(ExecBB);
  }

  std::map<std::pair<unsigned, unsigned>, PHINode *> OperandPhis;

  std::function<PHINode *(Type *, const Twine &)> CreatePhiAtTop = [&](Type *Ty, const Twine &Name) {
    IRBuilder<> PhiBuilder(ExecBB, ExecBB->begin());
    return PhiBuilder.CreatePHI(Ty, Routes.size(), Name);
  };

  PHINode *NextStatePhi = CreatePhiAtTop(StateTy, "next.phi");
  for (unsigned I = 0; I < Routes.size(); ++I) {
    NextStatePhi->addIncoming(Routes[I].DstState, RouteBlocks[I]);
  }

  for (unsigned InstIndex = 0; InstIndex < RepPayload.size(); ++InstIndex) {
    Instruction *RepInst = RepPayload[InstIndex];
    for (unsigned OpIndex = 0; OpIndex < RepInst->getNumOperands(); ++OpIndex) {
      Value *RepOp = RepInst->getOperand(OpIndex);
      Instruction *RepOpInst = dyn_cast<Instruction>(RepOp);
      const bool KeepExact = mustKeepExactOperand(*RepInst, OpIndex);
      const bool RepOpIsInternal = RepOpInst != nullptr && RepOpInst->getParent() == &Rep && RepPayloadIndex.count(RepOpInst) != 0;

      if (KeepExact || RepOpIsInternal || !RepOp->getType()->isFirstClassType()) {
        continue;
      }

      PHINode *OpPhi = CreatePhiAtTop(RepOp->getType(), "op.phi");
      for (unsigned I = 0; I < Routes.size(); ++I) {
        OpPhi->addIncoming(Routes[I].Payload[InstIndex]->getOperand(OpIndex), RouteBlocks[I]);
      }
      OperandPhis[std::make_pair(InstIndex, OpIndex)] = OpPhi;
    }
  }

  IRBuilder<> ExecBuilder(ExecBB);
  SmallVector<Instruction *, 16> MergedPayload;
  MergedPayload.reserve(RepPayload.size());
  for (unsigned InstIndex = 0; InstIndex < RepPayload.size(); ++InstIndex) {
    Instruction *RepInst = RepPayload[InstIndex];
    ExecBuilder.SetInsertPoint(ExecBB);
    Instruction *MergedInst = RepInst->clone();
    ExecBuilder.Insert(MergedInst);

    for (unsigned OpIndex = 0; OpIndex < RepInst->getNumOperands(); ++OpIndex) {
      Value *RepOp = RepInst->getOperand(OpIndex);
      Value *NewOp = nullptr;
      Instruction *RepOpInst = dyn_cast<Instruction>(RepOp);
      const bool KeepExact = mustKeepExactOperand(*RepInst, OpIndex);
      const bool RepOpIsInternal = RepOpInst != nullptr && RepOpInst->getParent() == &Rep && RepPayloadIndex.count(RepOpInst) != 0;

      if (RepOpIsInternal) {
        const unsigned DepIdx = RepPayloadIndex.lookup(const_cast<Instruction *>(RepOpInst));
        if (DepIdx >= InstIndex) {
          return false;
        }
        NewOp = MergedPayload[DepIdx];
      } else if (KeepExact) {
        NewOp = RepOp;
      } else if (!RepOp->getType()->isFirstClassType()) {
        NewOp = RepOp;
      } else {
        std::map<std::pair<unsigned, unsigned>, PHINode *>::iterator It = OperandPhis.find(std::make_pair(InstIndex, OpIndex));
        if (It == OperandPhis.end()) {
          return false;
        }
        NewOp = It->second;
      }
      MergedInst->setOperand(OpIndex, NewOp);
    }
    MergedPayload.push_back(MergedInst);
  }

  ExecBuilder.CreateStore(NextStatePhi, StateSlot);
  ExecBuilder.CreateBr(DispatchBB);

  IRBuilder<> DefaultBuilder(StateDefaultBB);
  Function *Trap = Intrinsic::getDeclaration(Parent->getParent(), Intrinsic::trap);
  DefaultBuilder.CreateCall(Trap);
  DefaultBuilder.CreateUnreachable();

  for (SmallVector<Instruction *, 16>::reverse_iterator It = RepPayload.rbegin(); It != RepPayload.rend(); ++It) {
    (*It)->eraseFromParent();
  }

  return true;
}

} // namespace ollmerge