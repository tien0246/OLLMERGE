#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenDedup.h"

#include <functional>
#include <string>

#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionOptions.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace ollmerge {
namespace {

std::string buildInstructionShapeKey(const Instruction &I, const char **SkipReason) {
  std::function<std::string(const char *)> Skip = [&](const char *Reason) {
    if (SkipReason != nullptr) {
      *SkipReason = Reason;
    }
    return std::string();
  };

  const bool ShapeDedupAll = getPluginOptionsState().Config.Merge.ShapeDedupAll;
  if (!ShapeDedupAll) {
    return Skip("disabled");
  }
  if (isa<AllocaInst>(I) || isEHInstruction(I)) {
    return Skip("unsupported_instruction");
  }

  std::string Key;
  raw_string_ostream OS(Key);
  OS << I.getOpcodeName() << "|ty=";
  I.getType()->print(OS);
  OS << "|ops=" << I.getNumOperands();
  for (const Value *Op : I.operands()) {
    OS << "|opty=";
    Op->getType()->print(OS);
  }

  if (const BinaryOperator *BO = dyn_cast<BinaryOperator>(&I)) {
    OS << "|nuw=" << BO->hasNoUnsignedWrap() << "|nsw=" << BO->hasNoSignedWrap() << "|exact=" << BO->isExact();
  }
  if (const ICmpInst *CI = dyn_cast<ICmpInst>(&I)) {
    OS << "|pred=" << static_cast<unsigned>(CI->getPredicate());
  }
  if (const FCmpInst *CF = dyn_cast<FCmpInst>(&I)) {
    OS << "|pred=" << static_cast<unsigned>(CF->getPredicate());
    OS << "|fmf=" << CF->getFastMathFlags();
  }
  if (const SelectInst *SI = dyn_cast<SelectInst>(&I)) {
    OS << "|fmf=" << SI->getFastMathFlags();
  }
  if (const GetElementPtrInst *GEP = dyn_cast<GetElementPtrInst>(&I)) {
    OS << "|inbounds=" << GEP->isInBounds() << "|nusw=" << GEP->hasNoUnsignedWrap() << "|nuw=" << GEP->hasNoUnsignedSignedWrap();
  }
  if (const LoadInst *LI = dyn_cast<LoadInst>(&I)) {
    OS << "|volatile=" << LI->isVolatile() << "|atomic=" << LI->isAtomic() << "|ord=" << static_cast<unsigned>(LI->getOrdering()) << "|sync=" << static_cast<unsigned>(LI->getSyncScopeID()) << "|align=" << LI->getAlign().value();
  }
  if (const StoreInst *SI = dyn_cast<StoreInst>(&I)) {
    OS << "|volatile=" << SI->isVolatile() << "|atomic=" << SI->isAtomic() << "|ord=" << static_cast<unsigned>(SI->getOrdering()) << "|sync=" << static_cast<unsigned>(SI->getSyncScopeID()) << "|align=" << SI->getAlign().value();
  }
  if (const AtomicRMWInst *RMW = dyn_cast<AtomicRMWInst>(&I)) {
    OS << "|op=" << static_cast<unsigned>(RMW->getOperation()) << "|volatile=" << RMW->isVolatile() << "|ord=" << static_cast<unsigned>(RMW->getOrdering()) << "|sync=" << static_cast<unsigned>(RMW->getSyncScopeID());
  }
  if (const AtomicCmpXchgInst *CX = dyn_cast<AtomicCmpXchgInst>(&I)) {
    OS << "|weak=" << CX->isWeak() << "|volatile=" << CX->isVolatile() << "|sord=" << static_cast<unsigned>(CX->getSuccessOrdering()) << "|ford=" << static_cast<unsigned>(CX->getFailureOrdering()) << "|sync=" << static_cast<unsigned>(CX->getSyncScopeID());
  }
  if (const FenceInst *Fence = dyn_cast<FenceInst>(&I)) {
    OS << "|ord=" << static_cast<unsigned>(Fence->getOrdering()) << "|sync=" << static_cast<unsigned>(Fence->getSyncScopeID());
  }
  if (const ExtractValueInst *EV = dyn_cast<ExtractValueInst>(&I)) {
    OS << "|idx=";
    for (unsigned Idx : EV->getIndices()) {
      OS << Idx << ",";
    }
  }
  if (const InsertValueInst *IV = dyn_cast<InsertValueInst>(&I)) {
    OS << "|idx=";
    for (unsigned Idx : IV->getIndices()) {
      OS << Idx << ",";
    }
  }

  if (const CallBase *CB = dyn_cast<CallBase>(&I)) {
    if (CB->isMustTailCall() || CB->isConvergent() || CB->hasFnAttr(Attribute::ReturnsTwice)) {
      return Skip("unsupported_call");
    }

    if (CB->isInlineAsm()) {
      const InlineAsm *IA = cast<InlineAsm>(CB->getCalledOperand());
      OS << "|callee=inlineasm";
      OS << "|asm=" << IA->getAsmString();
      OS << "|constraints=" << IA->getConstraintString();
      OS << "|asm_sidefx=" << static_cast<unsigned>(IA->hasSideEffects());
      OS << "|asm_alignstack=" << static_cast<unsigned>(IA->isAlignStack());
      OS << "|asm_inteldialect=" << static_cast<unsigned>(IA->getDialect() == InlineAsm::AsmDialect::AD_Intel);
    } else if (const IntrinsicInst *II = dyn_cast<IntrinsicInst>(&I)) {
      if (II->getType()->isTokenTy()) {
        return Skip("unsupported_call");
      }
      OS << "|callee=intrinsic|intr=" << static_cast<unsigned>(II->getIntrinsicID());
    } else if (const Function *Callee = CB->getCalledFunction()) {
      OS << "|callee=direct:" << Callee->getName();
    } else {
      OS << "|callee=indirect";
      if (const Value *Called = CB->getCalledOperand()) {
        OS << "|called_ty=";
        Called->getType()->print(OS);
      }
      OS << "|sig=";
      CB->getFunctionType()->print(OS);
    }

    OS << "|cc=" << static_cast<unsigned>(CB->getCallingConv()) << "|tail=" << static_cast<unsigned>(CB->isTailCall()) << "|musttail=" << static_cast<unsigned>(CB->isMustTailCall()) << "|attrs=";
    CB->getAttributes().print(OS);
  }

  return std::string(OS.str());
}

std::string buildUncondBlockPayloadSignature(const BasicBlock &BB) {
  std::string Key;
  raw_string_ostream OS(Key);
  OS << "payload";

  for (const Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    OS << "[" << buildInstructionIdentityKey(I) << "]";
  }

  return std::string(OS.str());
}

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

bool isPortableGroupedOperand(const Value *V, const Function &F) {
  if (isPortablePhiOperand(V)) {
    return true;
  }
  const Instruction *I = dyn_cast<Instruction>(V);
  if (I == nullptr) {
    return false;
  }
  return I->getParent() == &F.getEntryBlock();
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
  std::function<bool(const char *)> Reject = [&](const char *R) {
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

std::string buildBlockShapeKey(const BasicBlock &BB, const char **SkipReason) {
  std::function<std::string(const char *)> Skip = [&](const char *Reason) {
    if (SkipReason != nullptr) {
      *SkipReason = Reason;
    }
    return std::string();
  };

  const bool ShapeDedupAll = getPluginOptionsState().Config.Merge.ShapeDedupAll;
  if (!ShapeDedupAll) {
    return Skip("disabled");
  }

  SmallVector<const Instruction *, 8> Payload;
  collectPayloadInstructions(BB, Payload);
  if (Payload.empty()) {
    return Skip("shape_empty_payload");
  }

  std::string Key;
  raw_string_ostream OS(Key);
  OS << "n=" << Payload.size();
  for (const Instruction *I : Payload) {
    const char *InstSkipReason = nullptr;
    const std::string InstShapeKey = buildInstructionShapeKey(*I, &InstSkipReason);
    if (InstShapeKey.empty()) {
      return Skip(InstSkipReason != nullptr ? InstSkipReason : "shape_inst_key_empty");
    }
    OS << "|[" << InstShapeKey << "]";
  }
  return std::string(OS.str());
}

std::string buildUncondBlockDedupKey(const BasicBlock &BB, const DenseMap<BasicBlock *, ConstantInt *> &StateMap) {
  const BranchInst *Br = dyn_cast<BranchInst>(BB.getTerminator());
  if (Br == nullptr || !Br->isUnconditional()) {
    return std::string();
  }

  DenseMap<BasicBlock *, ConstantInt *>::const_iterator DstIt = StateMap.find(Br->getSuccessor(0));
  if (DstIt == StateMap.end()) {
    return std::string();
  }

  std::string Key;
  raw_string_ostream OS(Key);
  OS << buildUncondBlockPayloadSignature(BB);
  OS << "|dst_state=" << DstIt->second->getZExtValue();
  return std::string(OS.str());
}

} // namespace ollmerge