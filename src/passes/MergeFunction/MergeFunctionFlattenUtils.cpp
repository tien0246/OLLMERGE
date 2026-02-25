#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlattenUtils.h"

#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/Transforms/Utils/Local.h"

using namespace llvm;

namespace ollmerge {

static bool isSyntheticReg2MemInstruction(const Instruction &I) {
  const LoadInst *LI = dyn_cast<LoadInst>(&I);
  if (LI != nullptr) {
    const Value *Ptr = LI->getPointerOperand()->stripPointerCasts();
    const AllocaInst *AI = dyn_cast<AllocaInst>(Ptr);
    if (AI != nullptr && AI->getName().contains(".reg2mem")) {
      return true;
    }
  }

  const StoreInst *SI = dyn_cast<StoreInst>(&I);
  if (SI != nullptr) {
    const Value *Ptr = SI->getPointerOperand()->stripPointerCasts();
    const AllocaInst *AI = dyn_cast<AllocaInst>(Ptr);
    if (AI == nullptr) {
      return false;
    }
    if (AI->getName().contains(".reg2mem")) {
      return true;
    }
    if (AI->getName().starts_with("ollmerge.state")) {
      return true;
    }
  }

  return false;
}

static Instruction *findSecondPayloadInstructionStrict(BasicBlock &BB) {
  unsigned SeenPayload = 0;
  for (Instruction &I : BB) {
    if (I.isDebugOrPseudoInst()) {
      continue;
    }
    if (isa<PHINode>(I) || I.isEHPad() || isEHInstruction(I)) {
      continue;
    }
    if (I.isTerminator()) {
      break;
    }
    ++SeenPayload;
    if (SeenPayload >= 2) {
      return &I;
    }
  }
  return nullptr;
}

void demoteAllPHIs(Function &F) {
  SmallVector<PHINode *, 64> PHIs;
  for (BasicBlock &BB : F) {
    for (Instruction &I : BB) {
      PHINode *PN = dyn_cast<PHINode>(&I);
      if (PN == nullptr) {
        break;
      }
      PHIs.push_back(PN);
    }
  }
  for (PHINode *PN : PHIs) {
    DemotePHIToStack(PN);
  }
}

void demoteCrossBlockRegisters(Function &F) {
  if (F.empty()) {
    return;
  }

  SmallVector<Instruction *, 256> CrossBlockDefs;
  for (BasicBlock &BB : F) {
    for (Instruction &I : BB) {
      if (I.isDebugOrPseudoInst() || I.isTerminator() || I.getType()->isVoidTy()) {
        continue;
      }
      if (isa<PHINode>(I) || isa<AllocaInst>(I) || I.isEHPad() || isEHInstruction(I)) {
        continue;
      }
      if (!I.getType()->isFirstClassType()) {
        continue;
      }

      bool UsedOutsideBlock = false;
      for (const User *U : I.users()) {
        const Instruction *UI = dyn_cast<Instruction>(U);
        if (UI == nullptr || UI->getParent() != &BB) {
          UsedOutsideBlock = true;
          break;
        }
      }
      if (UsedOutsideBlock) {
        CrossBlockDefs.push_back(&I);
      }
    }
  }

  for (Instruction *Def : CrossBlockDefs) {
    if (Def == nullptr || Def->getParent() == nullptr) {
      continue;
    }
    BasicBlock::iterator AllocaPoint = F.getEntryBlock().getFirstInsertionPt();
    DemoteRegToStack(*Def, false, AllocaPoint);
  }
}

bool getStateForSuccessor(BasicBlock *Succ, DenseMap<BasicBlock *, ConstantInt *> &StateMap, Value *&OutState) {
  DenseMap<BasicBlock *, ConstantInt *>::iterator It = StateMap.find(Succ);
  if (It == StateMap.end()) {
    return false;
  }
  OutState = It->second;
  return true;
}

AllocaInst *createLocalStateSlot(Function &F, Type *StateTy, const Twine &Name) {
  BasicBlock &Entry = F.getEntryBlock();
  BasicBlock::iterator InsertPt = Entry.getFirstInsertionPt();
  return new AllocaInst(StateTy, 0, Name, &*InsertPt);
}

std::string buildInstructionIdentityKey(const Instruction &I) {
  std::string Key;
  raw_string_ostream OS(Key);

  OS << I.getOpcodeName() << "|ty=";
  I.getType()->print(OS);
  OS << "|ops=" << I.getNumOperands();

  if (const CallBase *CB = dyn_cast<CallBase>(&I)) {
    OS << "|cc=" << static_cast<unsigned>(CB->getCallingConv());
    if (const Function *Callee = CB->getCalledFunction()) {
      OS << "|callee=" << Callee->getName();
    } else {
      OS << "|callee=indirect";
    }
  }

  for (Value *Op : I.operands()) {
    OS << "|";
    if (const Constant *C = dyn_cast<Constant>(Op)) {
      C->print(OS, false);
    } else {
      OS << "v@" << static_cast<const void *>(Op) << ":";
      Op->getType()->print(OS);
    }
  }

  return std::string(OS.str());
}

bool hasValuesUsedOutsideBlock(const BasicBlock &BB) {
  for (const Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    if (I.getType()->isVoidTy()) {
      continue;
    }
    for (const User *U : I.users()) {
      const Instruction *UI = dyn_cast<Instruction>(U);
      if (UI == nullptr || UI->getParent() != &BB) {
        return true;
      }
    }
  }
  return false;
}

unsigned countPayloadInstructions(const BasicBlock &BB) {
  unsigned Count = 0;
  for (const Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    ++Count;
  }
  return Count;
}

void collectPayloadInstructions(BasicBlock &BB, SmallVectorImpl<Instruction *> &Out) {
  Out.clear();
  for (Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    Out.push_back(&I);
  }
}

void collectPayloadInstructions(const BasicBlock &BB, SmallVectorImpl<const Instruction *> &Out) {
  Out.clear();
  for (const Instruction &I : BB) {
    if (I.isDebugOrPseudoInst() || I.isTerminator()) {
      continue;
    }
    Out.push_back(&I);
  }
}

unsigned hoistStaticAllocasToEntry(Function &F) {
  if (F.empty()) {
    return 0;
  }

  BasicBlock &Entry = F.getEntryBlock();
  SmallVector<AllocaInst *, 128> ToMove;

  for (BasicBlock &BB : F) {
    if (&BB == &Entry) {
      continue;
    }
    for (Instruction &I : BB) {
      AllocaInst *AI = dyn_cast<AllocaInst>(&I);
      if (AI == nullptr || !AI->isStaticAlloca()) {
        continue;
      }
      ToMove.push_back(AI);
    }
  }

  for (AllocaInst *AI : ToMove) {
    AI->moveBefore(Entry, Entry.getFirstInsertionPt());
  }

  return static_cast<unsigned>(ToMove.size());
}

Instruction *findSecondSplitCandidate(BasicBlock &BB) {
  unsigned SeenPayload = 0;
  for (Instruction &I : BB) {
    if (I.isDebugOrPseudoInst()) {
      continue;
    }
    if (isa<PHINode>(I) || I.isEHPad() || isEHInstruction(I)) {
      continue;
    }
    if (I.isTerminator()) {
      break;
    }
    if (isSyntheticReg2MemInstruction(I)) {
      continue;
    }
    ++SeenPayload;
    if (SeenPayload >= 2) {
      return &I;
    }
  }
  return nullptr;
}

unsigned splitToSinglePayloadBlocks(Function &F) {
  if (F.empty()) {
    return 0;
  }

  unsigned SplitCount = 0;
  bool Progress = true;
  while (Progress) {
    Progress = false;
    SmallVector<BasicBlock *, 128> Blocks;
    for (BasicBlock &BB : F) {
      Blocks.push_back(&BB);
    }

    for (BasicBlock *BB : Blocks) {
      if (BB == nullptr || BB == &F.getEntryBlock() || BB->isEHPad()) {
        continue;
      }
      Instruction *SplitPoint = findSecondSplitCandidate(*BB);
      if (SplitPoint == nullptr) {
        continue;
      }
      BB->splitBasicBlock(SplitPoint, BB->getName() + ".i");
      ++SplitCount;
      Progress = true;
    }
  }

  return SplitCount;
}

unsigned splitDispatchCaseTargetsToSinglePayload(SwitchInst &DispatchSwitch) {
  DenseSet<BasicBlock *> SeenTargets;
  SmallVector<BasicBlock *, 128> Targets;

  for (SwitchInst::CaseHandle Case : DispatchSwitch.cases()) {
    BasicBlock *Target = Case.getCaseSuccessor();
    if (SeenTargets.insert(Target).second) {
      Targets.push_back(Target);
    }
  }

  unsigned SplitCount = 0;
  for (BasicBlock *Target : Targets) {
    while (true) {
      Instruction *SplitPoint = findSecondPayloadInstructionStrict(*Target);
      if (SplitPoint == nullptr) {
        break;
      }
      Target->splitBasicBlock(SplitPoint, Target->getName() + ".case");
      ++SplitCount;
    }
  }

  return SplitCount;
}

bool isPortablePhiOperand(const Value *V) { return isa<Constant>(V) || isa<Argument>(V); }

} // namespace ollmerge