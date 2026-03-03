#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenValidation.h"

#include "OLLMERGE/Core/IRUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/IntrinsicInst.h"

using namespace llvm;

namespace ollmerge {
namespace {

bool isSafeIntrinsicForShapeDedup(const IntrinsicInst &II) {
  if (II.getType()->isTokenTy()) {
    return false;
  }
  return true;
}

bool isSafeCallForShapeDedup(const CallBase &CB) {
  if (CB.isMustTailCall() || CB.isConvergent() || CB.hasFnAttr(Attribute::ReturnsTwice)) {
    return false;
  }
  if (CB.isInlineAsm()) {
    return false;
  }

  if (const IntrinsicInst *II = dyn_cast<IntrinsicInst>(&CB)) {
    return isSafeIntrinsicForShapeDedup(*II);
  }

  return true;
}

} // namespace

bool shouldKeepExactGroupedOperand(const Instruction &Inst, unsigned OpIndex) {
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

bool isPortableGroupedOperand(const Value *V, const Function &F, const DominatorTree &DT, ArrayRef<BasicBlock *> RequiredBlocks) {
  if (isPortablePhiOperand(V)) {
    return true;
  }
  const Instruction *I = dyn_cast<Instruction>(V);
  if (I == nullptr) {
    return false;
  }
  if (I->getFunction() != &F) {
    return false;
  }
  if (I->isDebugOrPseudoInst() || I->isTerminator()) {
    return false;
  }
  if (I->getParent() == &F.getEntryBlock()) {
    return true;
  }
  for (BasicBlock *BB : RequiredBlocks) {
    if (BB == nullptr) {
      continue;
    }
    if (!DT.dominates(I->getParent(), BB)) {
      return false;
    }
  }
  return true;
}

bool isSafeInstructionForGroupedShapeDedup(const Instruction &I) {
  if (I.isDebugOrPseudoInst() || I.isTerminator()) {
    return false;
  }
  if (isa<AllocaInst>(I) || isa<PHINode>(I) || I.isEHPad() || isEHInstruction(I)) {
    return false;
  }
  if (I.getType()->isTokenTy()) {
    return false;
  }
  if (const CallBase *CB = dyn_cast<CallBase>(&I)) {
    return isSafeCallForShapeDedup(*CB);
  }
  return true;
}

bool isSafePayloadForShapeDedup(const BasicBlock &BB, bool RequireEmptyPayload, const char **Reason) {
  auto Reject = [&](const char *R) {
    if (Reason != nullptr) {
      *Reason = R;
    }
    return false;
  };

  const unsigned PayloadCount = countPayloadInstructions(BB);
  if (RequireEmptyPayload && PayloadCount != 0) {
    return Reject("payload_not_empty");
  }
  if (!RequireEmptyPayload && PayloadCount == 0) {
    return Reject("payload_empty");
  }
  if (hasValuesUsedOutsideBlock(BB)) {
    return Reject("value_used_outside");
  }

  for (const Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    if (isa<AllocaInst>(I) || isa<PHINode>(I) || isEHInstruction(I)) {
      return Reject("unsupported_instruction");
    }
    if (const CallBase *CB = dyn_cast<CallBase>(&I)) {
      if (!isSafeCallForShapeDedup(*CB)) {
        return Reject("unsupported_call");
      }
    }
  }
  if (Reason != nullptr) {
    *Reason = "ok";
  }
  return true;
}

} // namespace ollmerge
