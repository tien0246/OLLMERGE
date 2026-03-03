#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenRewrite.h"

#include <functional>
#include <map>
#include <string>
#include <utility>

#include "OLLMERGE/Core/IRUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenDedup.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenValidation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"

using namespace llvm;

namespace ollmerge {
namespace {

bool isTrapDefaultTarget(BasicBlock *Succ, ArrayRef<BasicBlock *> TrapDefaultTargets) {
  for (BasicBlock *TrapTarget : TrapDefaultTargets) {
    if (TrapTarget == Succ) {
      return true;
    }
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

struct LocalDispatchSetup {
  AllocaInst *LocalStateSlot = nullptr;
  SmallVector<ConstantInt *, 8> LocalStateIds;
  SmallVector<BasicBlock *, 8> RouteEntryBBs;
  BasicBlock *StateDispatchBB = nullptr;
  BasicBlock *StateDefaultBB = nullptr;
  SwitchInst *StateSwitch = nullptr;
};

bool setupLocalDispatchForRoutes(BasicBlock &Rep, ArrayRef<ConstantInt *> RouteStates, AllocaInst *StateSlot, BasicBlock *DispatchBB, SwitchInst &DispatchSwitch, StringRef Prefix, LocalDispatchSetup &Out) {
  if (RouteStates.empty()) {
    return false;
  }

  Function *Parent = Rep.getParent();
  LLVMContext &Ctx = Rep.getContext();
  Type *StateTy = StateSlot->getAllocatedType();
  IntegerType *StateIntTy = dyn_cast<IntegerType>(StateTy);
  if (StateIntTy == nullptr) {
    return false;
  }

  Out.LocalStateSlot = createLocalStateSlot(*Parent, StateTy, Rep.getName() + "." + Prefix + ".local");
  Out.LocalStateIds.clear();
  Out.RouteEntryBBs.clear();
  Out.LocalStateIds.reserve(RouteStates.size());
  Out.RouteEntryBBs.reserve(RouteStates.size());

  for (unsigned I = 0; I < RouteStates.size(); ++I) {
    Out.LocalStateIds.push_back(ConstantInt::get(StateIntTy, static_cast<uint64_t>(I + 1)));
    Out.RouteEntryBBs.push_back(BasicBlock::Create(Ctx, Rep.getName() + "." + Prefix + ".route.entry", Parent, DispatchBB));
  }
  if (!retargetDispatchCases(DispatchSwitch, RouteStates, Out.RouteEntryBBs)) {
    return false;
  }

  Instruction *OldTerm = Rep.getTerminator();
  IRBuilder<> EntryBuilder(OldTerm);
  Out.StateDispatchBB = BasicBlock::Create(Ctx, Rep.getName() + "." + Prefix + ".dispatch", Parent, DispatchBB);
  Out.StateDefaultBB = BasicBlock::Create(Ctx, Rep.getName() + "." + Prefix + ".default", Parent, DispatchBB);

  EntryBuilder.CreateBr(Out.StateDispatchBB);
  OldTerm->eraseFromParent();

  for (unsigned I = 0; I < RouteStates.size(); ++I) {
    IRBuilder<> RouteEntryBuilder(Out.RouteEntryBBs[I]);
    RouteEntryBuilder.CreateStore(Out.LocalStateIds[I], Out.LocalStateSlot);
    RouteEntryBuilder.CreateBr(Out.StateDispatchBB);
  }

  IRBuilder<> StateBuilder(Out.StateDispatchBB);
  LoadInst *LocalState = StateBuilder.CreateLoad(StateTy, Out.LocalStateSlot, "state.local.in");
  Out.StateSwitch = StateBuilder.CreateSwitch(LocalState, Out.StateDefaultBB, RouteStates.size());
  return true;
}

struct GroupedRouteData {
  ConstantInt *SrcState = nullptr;
  ConstantInt *DstState = nullptr;
  BasicBlock *Block = nullptr;
  SmallVector<Instruction *, 16> Payload;
  DenseMap<Instruction *, unsigned> PayloadIndex;
};

struct GroupedInstructionPlan {
  SmallVector<Instruction *, 16> RepPayload;
  DenseMap<Instruction *, unsigned> RepPayloadIndex;
  SmallVector<GroupedRouteData, 8> Routes;
};

bool buildGroupedInstructionPlan(BasicBlock &Rep, ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap, GroupedInstructionPlan &Plan) {
  Plan.RepPayload.clear();
  Plan.RepPayloadIndex.clear();
  Plan.Routes.clear();

  if (Members.size() < 2) {
    return false;
  }

  const char *RepUnsafeReason = nullptr;
  if (!isSafePayloadForShapeDedup(Rep, /*RequireEmptyPayload=*/false, &RepUnsafeReason)) {
    return false;
  }

  collectPayloadInstructions(Rep, Plan.RepPayload);
  if (Plan.RepPayload.empty()) {
    return false;
  }

  const std::string ShapeKey = buildBlockShapeKey(Rep);
  if (ShapeKey.empty()) {
    return false;
  }

  for (unsigned I = 0; I < Plan.RepPayload.size(); ++I) {
    Plan.RepPayloadIndex[Plan.RepPayload[I]] = I;
  }

  Plan.Routes.reserve(Members.size());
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

    SmallVector<Instruction *, 16> RoutePayload;
    collectPayloadInstructions(*Member, RoutePayload);
    if (RoutePayload.size() != Plan.RepPayload.size()) {
      return false;
    }

    DenseMap<BasicBlock *, ConstantInt *>::iterator SrcIt = StateMap.find(Member);
    DenseMap<BasicBlock *, ConstantInt *>::iterator DstIt = StateMap.find(Br->getSuccessor(0));
    if (SrcIt == StateMap.end() || DstIt == StateMap.end()) {
      return false;
    }

    GroupedRouteData Route;
    Route.SrcState = SrcIt->second;
    Route.DstState = DstIt->second;
    Route.Block = Member;
    Route.Payload = std::move(RoutePayload);
    for (unsigned I = 0; I < Route.Payload.size(); ++I) {
      Route.PayloadIndex[Route.Payload[I]] = I;
    }
    Plan.Routes.push_back(std::move(Route));
  }

  DominatorTree DT(*Rep.getParent());
  for (unsigned InstIndex = 0; InstIndex < Plan.RepPayload.size(); ++InstIndex) {
    Instruction *RepInst = Plan.RepPayload[InstIndex];
    if (!isSafeInstructionForGroupedShapeDedup(*RepInst)) {
      return false;
    }

    SmallVector<Instruction *, 8> RouteInsts;
    RouteInsts.reserve(Plan.Routes.size());
    for (const GroupedRouteData &Route : Plan.Routes) {
      Instruction *RouteInst = Route.Payload[InstIndex];
      if (!isSafeInstructionForGroupedShapeDedup(*RouteInst)) {
        return false;
      }
      RouteInsts.push_back(RouteInst);
    }

    for (unsigned OpIndex = 0; OpIndex < RepInst->getNumOperands(); ++OpIndex) {
      Value *RepOp = RepInst->getOperand(OpIndex);
      Type *ExpectedTy = RepOp->getType();
      const Instruction *RepOpInst = dyn_cast<Instruction>(RepOp);
      const bool KeepExact = shouldKeepExactGroupedOperand(*RepInst, OpIndex);
      const bool RepOpIsInternal = RepOpInst != nullptr && RepOpInst->getParent() == &Rep && Plan.RepPayloadIndex.count(const_cast<Instruction *>(RepOpInst)) != 0;

      for (unsigned RouteIndex = 0; RouteIndex < Plan.Routes.size(); ++RouteIndex) {
        const GroupedRouteData &Route = Plan.Routes[RouteIndex];
        Instruction *RouteInst = RouteInsts[RouteIndex];
        Value *RouteOp = RouteInst->getOperand(OpIndex);
        if (RouteOp->getType() != ExpectedTy) {
          return false;
        }

        if (RepOpIsInternal) {
          const unsigned DepIdx = Plan.RepPayloadIndex.lookup(const_cast<Instruction *>(RepOpInst));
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
        if (!isPortableGroupedOperand(RepOp, *Rep.getParent(), DT, Members) || !isPortableGroupedOperand(RouteOp, *Rep.getParent(), DT, Members)) {
          return false;
        }
      }
    }
  }

  return true;
}

} // namespace

bool rewriteBlockToDispatcher(BasicBlock &BB, DenseMap<BasicBlock *, ConstantInt *> &StateMap, AllocaInst *StateSlot, BasicBlock *DispatchBB) { return rewriteBlockToDispatcher(BB, StateMap, StateSlot, DispatchBB, {}); }

bool rewriteBlockToDispatcher(BasicBlock &BB, DenseMap<BasicBlock *, ConstantInt *> &StateMap, AllocaInst *StateSlot, BasicBlock *DispatchBB, ArrayRef<BasicBlock *> TrapDefaultTargets) {
  Instruction *Term = BB.getTerminator();
  if (isa<ReturnInst>(Term) || isa<UnreachableInst>(Term)) {
    return true;
  }

  IRBuilder<> B(Term);
  Value *NextState = nullptr;
  IntegerType *StateTy = dyn_cast<IntegerType>(StateSlot->getAllocatedType());
  if (StateTy == nullptr) {
    return false;
  }
  auto ResolveState = [&](BasicBlock *Succ, Value *&OutState) -> bool {
    if (getStateForSuccessor(Succ, StateMap, OutState)) {
      return true;
    }
    if (isTrapDefaultTarget(Succ, TrapDefaultTargets)) {
      OutState = ConstantInt::get(StateTy, 0);
      return true;
    }
    return false;
  };

  if (BranchInst *Br = dyn_cast<BranchInst>(Term)) {
    if (Br->isUnconditional()) {
      BasicBlock *Succ = Br->getSuccessor(0);
      if (!ResolveState(Succ, NextState)) {
        if (isa<ReturnInst>(Succ->getTerminator()) || isa<UnreachableInst>(Succ->getTerminator())) {
          return true;
        }
        return false;
      }
    } else {
      Value *TrueState = nullptr;
      Value *FalseState = nullptr;
      if (!ResolveState(Br->getSuccessor(0), TrueState)) {
        return false;
      }
      if (!ResolveState(Br->getSuccessor(1), FalseState)) {
        return false;
      }
      NextState = B.CreateSelect(Br->getCondition(), TrueState, FalseState);
    }
  } else if (SwitchInst *SI = dyn_cast<SwitchInst>(Term)) {
    if (!ResolveState(SI->getDefaultDest(), NextState)) {
      return false;
    }
    for (SwitchInst::CaseHandle Case : SI->cases()) {
      Value *CaseState = nullptr;
      if (!ResolveState(Case.getCaseSuccessor(), CaseState)) {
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

  SmallVector<ConstantInt *, 8> RouteStates;
  RouteStates.reserve(Routes.size());
  for (unsigned I = 0; I < Routes.size(); ++I) {
    RouteStates.push_back(Routes[I].first);
  }

  LocalDispatchSetup Routing;
  if (!setupLocalDispatchForRoutes(Rep, RouteStates, StateSlot, DispatchBB, DispatchSwitch, "state", Routing)) {
    return false;
  }

  LLVMContext &Ctx = Rep.getContext();
  Function *Parent = Rep.getParent();
  for (unsigned I = 0; I < Routes.size(); ++I) {
    BasicBlock *StoreBB = BasicBlock::Create(Ctx, Rep.getName() + ".state.case", Parent, DispatchBB);
    IRBuilder<> StoreBuilder(StoreBB);
    StoreBuilder.CreateStore(Routes[I].second, StateSlot);
    StoreBuilder.CreateBr(DispatchBB);
    Routing.StateSwitch->addCase(Routing.LocalStateIds[I], StoreBB);
  }

  emitTrapAndUnreachable(*Routing.StateDefaultBB);

  return true;
}

bool canRewriteGroupedInstructionBlock(BasicBlock &Rep, ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap) {
  GroupedInstructionPlan Plan;
  return buildGroupedInstructionPlan(Rep, Members, StateMap, Plan);
}

bool rewriteGroupedInstructionBlockToDispatcher(BasicBlock &Rep, ArrayRef<BasicBlock *> Members, DenseMap<BasicBlock *, ConstantInt *> &StateMap, AllocaInst *StateSlot, BasicBlock *DispatchBB, SwitchInst &DispatchSwitch) {
  GroupedInstructionPlan Plan;
  if (!buildGroupedInstructionPlan(Rep, Members, StateMap, Plan)) {
    return false;
  }

  SmallVector<Instruction *, 16> &RepPayload = Plan.RepPayload;
  DenseMap<Instruction *, unsigned> &RepPayloadIndex = Plan.RepPayloadIndex;
  SmallVector<GroupedRouteData, 8> &Routes = Plan.Routes;

  LLVMContext &Ctx = Rep.getContext();
  Function *Parent = Rep.getParent();

  SmallVector<ConstantInt *, 8> RouteStates;
  RouteStates.reserve(Routes.size());
  for (unsigned I = 0; I < Routes.size(); ++I) {
    RouteStates.push_back(Routes[I].SrcState);
  }

  LocalDispatchSetup Routing;
  if (!setupLocalDispatchForRoutes(Rep, RouteStates, StateSlot, DispatchBB, DispatchSwitch, "shape", Routing)) {
    return false;
  }

  BasicBlock *ExecBB = BasicBlock::Create(Ctx, Rep.getName() + ".shape.exec", Parent, DispatchBB);

  SmallVector<BasicBlock *, 8> RouteBlocks;
  RouteBlocks.reserve(Routes.size());

  for (unsigned I = 0; I < Routes.size(); ++I) {
    RouteBlocks.push_back(BasicBlock::Create(Ctx, Rep.getName() + ".shape.route", Parent, DispatchBB));
  }
  for (unsigned I = 0; I < Routes.size(); ++I) {
    Routing.StateSwitch->addCase(Routing.LocalStateIds[I], RouteBlocks[I]);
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

  PHINode *NextStatePhi = CreatePhiAtTop(StateSlot->getAllocatedType(), "next.phi");
  for (unsigned I = 0; I < Routes.size(); ++I) {
    NextStatePhi->addIncoming(Routes[I].DstState, RouteBlocks[I]);
  }

  for (unsigned InstIndex = 0; InstIndex < RepPayload.size(); ++InstIndex) {
    Instruction *RepInst = RepPayload[InstIndex];
    for (unsigned OpIndex = 0; OpIndex < RepInst->getNumOperands(); ++OpIndex) {
      Value *RepOp = RepInst->getOperand(OpIndex);
      Instruction *RepOpInst = dyn_cast<Instruction>(RepOp);
      const bool KeepExact = shouldKeepExactGroupedOperand(*RepInst, OpIndex);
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
      const bool KeepExact = shouldKeepExactGroupedOperand(*RepInst, OpIndex);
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

  emitTrapAndUnreachable(*Routing.StateDefaultBB);

  for (SmallVector<Instruction *, 16>::reverse_iterator It = RepPayload.rbegin(); It != RepPayload.rend(); ++It) {
    (*It)->eraseFromParent();
  }

  return true;
}

} // namespace ollmerge
