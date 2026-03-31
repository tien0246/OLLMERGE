#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlatten.h"

#include <functional>
#include <map>
#include <string>
#include <utility>

#include "OLLMERGE/Core/IRUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenDedup.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenRewrite.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenValidation.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionOptions.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/CFG.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace ollmerge {
namespace {

bool hasOnlyUnconditionalPredecessors(const BasicBlock &BB) {
  if (pred_empty(&BB)) {
    return false;
  }
  for (const BasicBlock *Pred : predecessors(&BB)) {
    const BranchInst *Br = dyn_cast<BranchInst>(Pred->getTerminator());
    if (Br == nullptr || !Br->isUnconditional() || Br->getSuccessor(0) != &BB) {
      return false;
    }
  }
  return true;
}

bool isTrapDefaultBlock(const BasicBlock &BB) {
  if (!isa<UnreachableInst>(BB.getTerminator())) {
    return false;
  }

  bool SawTrap = false;
  for (const Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    const IntrinsicInst *II = dyn_cast<IntrinsicInst>(&I);
    if (II != nullptr && II->getIntrinsicID() == Intrinsic::trap) {
      SawTrap = true;
      continue;
    }
    return false;
  }
  return SawTrap;
}

} // namespace

unsigned flattenDispatcherToInstructionCases(Function &F, raw_ostream *Log) {
  if (F.empty()) {
    return 0;
  }

  const unsigned HoistedAllocaCount = hoistStaticAllocasToEntry(F);
  if (Log != nullptr && HoistedAllocaCount > 0) {
    *Log << "MergeFunction: flatten_hoist_alloca"
         << " merged_func=" << F.getName() << " moved=" << HoistedAllocaCount << "\n";
    Log->flush();
  }

  demoteAllPHIs(F);
  demoteCrossBlockRegisters(F);
  const unsigned PreSplitCount = splitToSinglePayloadBlocks(F);

  BasicBlock *Entry = &F.getEntryBlock();
  SmallVector<BasicBlock *, 256> CaseBlocks;
  SmallVector<BasicBlock *, 8> TrapDefaultTargets;
  unsigned PrunedTerminalCaseCount = 0;
  unsigned PrunedTrapDefaultCaseCount = 0;
  for (BasicBlock &BB : F) {
    if (&BB == Entry) {
      continue;
    }
    if (isTrapDefaultBlock(BB)) {
      TrapDefaultTargets.push_back(&BB);
      ++PrunedTrapDefaultCaseCount;
      continue;
    }
    if ((isa<ReturnInst>(BB.getTerminator()) || isa<UnreachableInst>(BB.getTerminator())) && hasOnlyUnconditionalPredecessors(BB)) {
      ++PrunedTerminalCaseCount;
      continue;
    }
    CaseBlocks.push_back(&BB);
  }
  if (CaseBlocks.empty()) {
    return 0;
  }

  const unsigned InputCaseCount = static_cast<unsigned>(CaseBlocks.size());
  unsigned UncondBucketCandidates = 0;
  unsigned UncondMergedGroupCount = 0;
  unsigned UncondMergedMemberCount = 0;
  unsigned ShapeBucketCandidates = 0;
  unsigned ShapeMergedGroupCount = 0;
  unsigned ShapeMergedRepresentativeCount = 0;
  unsigned GroupedInstructionRewriteCount = 0;
  unsigned GroupedUncondRewriteCount = 0;
  std::map<std::string, unsigned> ShapeDedupSkipReasons;

  LLVMContext &Ctx = F.getContext();
  IntegerType *StateTy = Type::getInt64Ty(Ctx);
  AllocaInst *StateSlot = createEntryAlloca(F, StateTy, "ollmerge.state");

  DenseMap<BasicBlock *, ConstantInt *> StateMap;
  uint64_t NextStateId = 1;
  for (BasicBlock *BB : CaseBlocks) {
    StateMap[BB] = ConstantInt::get(StateTy, NextStateId++);
  }

  DenseMap<BasicBlock *, BasicBlock *> RepresentativeByBlock;
  DenseMap<BasicBlock *, SmallVector<BasicBlock *, 8>> GroupMembersByRepresentative;
  const bool ShapeDedupAll = getPluginOptionsState().Config.Merge.ShapeDedupAll;
  if (!ShapeDedupAll) {
    for (BasicBlock *BB : CaseBlocks) {
      RepresentativeByBlock[BB] = BB;
      GroupMembersByRepresentative[BB].push_back(BB);
    }
  } else {
    std::map<std::string, SmallVector<BasicBlock *, 8>> Buckets;

    for (BasicBlock *BB : CaseBlocks) {
      BranchInst *Br = dyn_cast<BranchInst>(BB->getTerminator());
      if (Br == nullptr || !Br->isUnconditional()) {
        RepresentativeByBlock[BB] = BB;
        ++ShapeDedupSkipReasons["bucket_non_uncond"];
        continue;
      }
      const char *UnsafeReason = nullptr;
      if (!isSafePayloadForShapeDedup(*BB, /*RequireEmptyPayload=*/true, &UnsafeReason)) {
        RepresentativeByBlock[BB] = BB;
        ++ShapeDedupSkipReasons["bucket_unsafe_payload"];
        ++ShapeDedupSkipReasons[std::string("bucket_unsafe_payload_") + (UnsafeReason != nullptr ? UnsafeReason : "unknown")];
        continue;
      }
      ++UncondBucketCandidates;
      const std::string BucketKey = buildUncondBlockDedupKey(*BB, StateMap);
      if (BucketKey.empty()) {
        RepresentativeByBlock[BB] = BB;
        ++ShapeDedupSkipReasons["bucket_missing_dst_state"];
        continue;
      }
      Buckets[BucketKey].push_back(BB);
    }

    for (std::pair<const std::string, SmallVector<BasicBlock *, 8>> &KV : Buckets) {
      SmallVector<BasicBlock *, 8> &Group = KV.second;
      if (Group.empty()) {
        continue;
      }
      if (Group.size() > 1) {
        ++UncondMergedGroupCount;
        UncondMergedMemberCount += static_cast<unsigned>(Group.size());
      }
      BasicBlock *Rep = Group.front();
      GroupMembersByRepresentative[Rep] = Group;
      for (BasicBlock *BB : Group) {
        RepresentativeByBlock[BB] = Rep;
      }
    }

    DenseMap<BasicBlock *, SmallVector<BasicBlock *, 8>> MembersByRepresentative;
    for (BasicBlock *BB : CaseBlocks) {
      BasicBlock *Rep = RepresentativeByBlock.lookup(BB);
      if (Rep == nullptr) {
        Rep = BB;
        RepresentativeByBlock[BB] = BB;
      }
      MembersByRepresentative[Rep].push_back(BB);
    }

    std::map<std::string, SmallVector<BasicBlock *, 8>> ShapeRepresentativeBuckets;
    for (DenseMap<BasicBlock *, SmallVector<BasicBlock *, 8>>::value_type &KV : MembersByRepresentative) {
      BasicBlock *Rep = KV.first;
      SmallVector<BasicBlock *, 8> &Members = KV.second;
      const BranchInst *Br = dyn_cast<BranchInst>(Rep->getTerminator());
      if (Br == nullptr || !Br->isUnconditional()) {
        ++ShapeDedupSkipReasons["shape_non_uncond"];
        continue;
      }
      const char *UnsafeReason = nullptr;
      if (!isSafePayloadForShapeDedup(*Rep, /*RequireEmptyPayload=*/false, &UnsafeReason)) {
        ++ShapeDedupSkipReasons["shape_unsafe_payload"];
        ++ShapeDedupSkipReasons[std::string("shape_unsafe_payload_") + (UnsafeReason != nullptr ? UnsafeReason : "unknown")];
        continue;
      }
      SmallVector<Instruction *, 8> RepPayload;
      collectPayloadInstructions(*Rep, RepPayload);
      if (RepPayload.empty()) {
        ++ShapeDedupSkipReasons["shape_non_single_payload"];
        continue;
      }
      bool MemberUnsafe = false;
      for (BasicBlock *Member : Members) {
        const char *MemberUnsafeReason = nullptr;
        if (isSafePayloadForShapeDedup(*Member, /*RequireEmptyPayload=*/false, &MemberUnsafeReason)) {
          continue;
        }
        ++ShapeDedupSkipReasons["shape_member_unsafe_payload"];
        ++ShapeDedupSkipReasons[std::string("shape_member_unsafe_payload_") + (MemberUnsafeReason != nullptr ? MemberUnsafeReason : "unknown")];
        MemberUnsafe = true;
        break;
      }
      if (MemberUnsafe) {
        continue;
      }
      ++ShapeBucketCandidates;
      const char *SkipReason = nullptr;
      const std::string ShapeKey = buildBlockShapeKey(*Rep, &SkipReason);
      if (ShapeKey.empty()) {
        ++ShapeDedupSkipReasons[SkipReason != nullptr ? SkipReason : "shape_key_empty"];
        continue;
      }
      ShapeRepresentativeBuckets[ShapeKey].push_back(Rep);
    }

    for (std::pair<const std::string, SmallVector<BasicBlock *, 8>> &KV : ShapeRepresentativeBuckets) {
      SmallVector<BasicBlock *, 8> &RepGroup = KV.second;
      if (RepGroup.size() < 2) {
        continue;
      }

      BasicBlock *FinalRep = RepGroup.front();
      SmallVector<BasicBlock *, 32> FinalMembers;
      for (BasicBlock *Rep : RepGroup) {
        DenseMap<BasicBlock *, SmallVector<BasicBlock *, 8>>::iterator It = MembersByRepresentative.find(Rep);
        if (It == MembersByRepresentative.end()) {
          continue;
        }
        FinalMembers.append(It->second.begin(), It->second.end());
      }

      if (!canRewriteGroupedInstructionBlock(*FinalRep, FinalMembers, StateMap)) {
        ++ShapeDedupSkipReasons["shape_merge_not_rewritable"];
        continue;
      }

      ++ShapeMergedGroupCount;
      ShapeMergedRepresentativeCount += static_cast<unsigned>(RepGroup.size());
      for (BasicBlock *Rep : RepGroup) {
        DenseMap<BasicBlock *, SmallVector<BasicBlock *, 8>>::iterator It = MembersByRepresentative.find(Rep);
        if (It == MembersByRepresentative.end()) {
          continue;
        }
        for (BasicBlock *Member : It->second) {
          RepresentativeByBlock[Member] = FinalRep;
        }
      }
    }

    std::function<BasicBlock *(BasicBlock *)> normalizeRepresentative = [&](BasicBlock *BB) {
      BasicBlock *Rep = BB;
      while (true) {
        BasicBlock *Next = RepresentativeByBlock.lookup(Rep);
        if (Next == nullptr || Next == Rep) {
          return Rep;
        }
        Rep = Next;
      }
    };

    GroupMembersByRepresentative.clear();
    for (BasicBlock *BB : CaseBlocks) {
      BasicBlock *Rep = normalizeRepresentative(BB);
      RepresentativeByBlock[BB] = Rep;
      GroupMembersByRepresentative[Rep].push_back(BB);
    }
  }

  SmallVector<BasicBlock *, 128> DuplicateBlocks;
  for (BasicBlock *BB : CaseBlocks) {
    BasicBlock *Rep = RepresentativeByBlock.lookup(BB);
    if (Rep == nullptr) {
      RepresentativeByBlock[BB] = BB;
      continue;
    }
    if (Rep != BB) {
      DuplicateBlocks.push_back(BB);
    }
  }

  BasicBlock *DispatchBB = BasicBlock::Create(Ctx, "dispatch", &F, CaseBlocks.front());
  BasicBlock *DispatchDefaultBB = BasicBlock::Create(Ctx, "dispatch.default", &F);

  IRBuilder<> DispatchBuilder(DispatchBB);
  LoadInst *State = DispatchBuilder.CreateLoad(StateTy, StateSlot, "state");
  SwitchInst *DispatchSwitch = DispatchBuilder.CreateSwitch(State, DispatchDefaultBB, CaseBlocks.size());
  for (BasicBlock *BB : CaseBlocks) {
    BasicBlock *DispatchTarget = RepresentativeByBlock.lookup(BB);
    if (DispatchTarget == nullptr) {
      DispatchTarget = BB;
    }
    DispatchSwitch->addCase(StateMap.lookup(BB), DispatchTarget);
  }

  emitTrapAndUnreachable(*DispatchDefaultBB);

  for (BasicBlock *BB : CaseBlocks) {
    BasicBlock *Rep = RepresentativeByBlock.lookup(BB);
    if (Rep != nullptr && Rep != BB) {
      continue;
    }

    DenseMap<BasicBlock *, SmallVector<BasicBlock *, 8>>::iterator GroupIt = GroupMembersByRepresentative.find(BB);
    if (GroupIt != GroupMembersByRepresentative.end() && GroupIt->second.size() > 1) {
      if (rewriteGroupedInstructionBlockToDispatcher(*BB, GroupIt->second, StateMap, StateSlot, DispatchBB, *DispatchSwitch)) {
        DuplicateBlocks.push_back(BB);
        ++GroupedInstructionRewriteCount;
        continue;
      }

      if (groupNeedsLocalDispatch(GroupIt->second, StateMap)) {
        if (!rewriteGroupedUncondBlockToDispatcher(*BB, GroupIt->second, StateMap, StateSlot, DispatchBB, *DispatchSwitch)) {
          return 0;
        }
        DuplicateBlocks.push_back(BB);
        ++GroupedUncondRewriteCount;
      } else if (!rewriteBlockToDispatcher(*BB, StateMap, StateSlot, DispatchBB, TrapDefaultTargets)) {
        return 0;
      }
      continue;
    }

    if (!rewriteBlockToDispatcher(*BB, StateMap, StateSlot, DispatchBB, TrapDefaultTargets)) {
      return 0;
    }
  }
  if (!rewriteBlockToDispatcher(*Entry, StateMap, StateSlot, DispatchBB, TrapDefaultTargets)) {
    return 0;
  }

  for (BasicBlock *DeadBB : DuplicateBlocks) {
    if (!DeadBB->use_empty()) {
      continue;
    }
    while (!DeadBB->empty()) {
      Instruction &I = DeadBB->back();
      I.dropAllReferences();
      I.eraseFromParent();
    }
    DeadBB->eraseFromParent();
  }

  demoteAllPHIs(F);
  demoteCrossBlockRegisters(F);

  const unsigned PostSplitCount = splitDispatchCaseTargetsToSinglePayload(*DispatchSwitch);
  unsigned PostCasePayloadDedupCount = 0;
  // Disabled for stability: strict post-case trampoline dedup can still alter
  // execution ordering in edge cases of heavily flattened mega-dispatchers.

  if (Log != nullptr) {
    *Log << "MergeFunction: flatten_dedup_stats"
         << " merged_func=" << F.getName() << " input_cases=" << InputCaseCount << " pre_split=" << PreSplitCount << " post_split=" << PostSplitCount << " duplicate_cases=" << DuplicateBlocks.size() << " pruned_terminal_cases=" << PrunedTerminalCaseCount << " pruned_trap_cases=" << PrunedTrapDefaultCaseCount << " shape_dedup_all=" << (ShapeDedupAll ? "on" : "off") << " grouped_policy=side_effect_strict" << " uncond_bucket_candidates=" << UncondBucketCandidates << " uncond_merged_groups=" << UncondMergedGroupCount << " uncond_merged_members=" << UncondMergedMemberCount << " shape_bucket_candidates=" << ShapeBucketCandidates << " shape_merged_groups=" << ShapeMergedGroupCount << " shape_merged_reps=" << ShapeMergedRepresentativeCount << " rewrite_grouped_instruction=" << GroupedInstructionRewriteCount << " rewrite_grouped_uncond=" << GroupedUncondRewriteCount << " post_case_payload_dedup=" << PostCasePayloadDedupCount;
    for (const std::pair<const std::string, unsigned> &KV : ShapeDedupSkipReasons) {
      *Log << " " << KV.first << "=" << KV.second;
    }
    *Log << "\n";
    Log->flush();
  }

  return static_cast<unsigned>(CaseBlocks.size());
}

} // namespace ollmerge
