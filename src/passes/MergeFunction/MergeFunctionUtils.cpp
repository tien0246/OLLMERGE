#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"

#include "OLLMERGE/Core/IRUtils.h"
#include "OLLMERGE/Core/StringUtils.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Operator.h"

namespace ollmerge {
namespace {

bool hasMergeAnnotation(const llvm::Function &F, const FunctionAnnotationMap &AnnMap) {
  FunctionAnnotationMap::const_iterator It = AnnMap.find(&F);
  if (It == AnnMap.end()) {
    return false;
  }

  for (const std::string &Tok : It->second) {
    if (Tok == "mergefunction") {
      return true;
    }
  }

  return false;
}

bool hasOnlyAnnotationConstantUses(const llvm::Value &V, llvm::SmallPtrSet<const llvm::Value *, 16> &Visited) {
  if (!Visited.insert(&V).second) {
    return true;
  }

  for (const llvm::Use &U : V.uses()) {
    const llvm::User *Usr = U.getUser();
    const llvm::GlobalVariable *GV = llvm::dyn_cast<llvm::GlobalVariable>(Usr);
    if (GV != nullptr && GV->getName() == "llvm.global.annotations") {
      continue;
    }

    const llvm::Constant *C = llvm::dyn_cast<llvm::Constant>(Usr);
    if (C != nullptr && hasOnlyAnnotationConstantUses(*C, Visited)) {
      continue;
    }

    return false;
  }

  return true;
}

bool hasOnlyDirectCalleeUses(const llvm::Value &V, llvm::SmallPtrSet<const llvm::Value *, 16> &Visited) {
  if (!Visited.insert(&V).second) {
    return true;
  }

  for (const llvm::Use &U : V.uses()) {
    const llvm::User *Usr = U.getUser();
    const llvm::CallBase *CB = llvm::dyn_cast<llvm::CallBase>(Usr);
    if (CB != nullptr) {
      if (CB->isCallee(&U)) {
        continue;
      }
      return false;
    }

    const llvm::Operator *Op = llvm::dyn_cast<llvm::Operator>(Usr);
    if (Op != nullptr && Op->getOpcode() == llvm::Instruction::BitCast) {
      if (hasOnlyDirectCalleeUses(*Op, Visited)) {
        continue;
      }
    }

    const llvm::Constant *C = llvm::dyn_cast<llvm::Constant>(Usr);
    if (C != nullptr && hasOnlyAnnotationConstantUses(*C, Visited)) {
      continue;
    }

    return false;
  }

  return true;
}

bool isSupportedMergedScalarType(llvm::Type *Ty, const llvm::DataLayout &DL) {
  (void)DL;
  if (Ty->isVoidTy() || Ty->isTokenTy() || Ty->isLabelTy() || Ty->isMetadataTy() || Ty->isX86_AMXTy()) {
    return false;
  }
  return Ty->isSized();
}

} // namespace

bool isUnsupportedFunction(const llvm::Function &F) {
  if (F.isDeclaration() || F.isIntrinsic() || F.empty() || F.isVarArg()) {
    return true;
  }

  if (F.hasPersonalityFn()) {
    return true;
  }

  if (F.getName().starts_with("__ollmerge_merged_")) {
    return true;
  }

  if (F.getReturnType()->isTokenTy()) {
    return true;
  }

  llvm::SmallPtrSet<const llvm::Value *, 16> VisitedUses;
  if (!hasOnlyDirectCalleeUses(F, VisitedUses)) {
    return true;
  }

  for (const llvm::BasicBlock &BB : F) {
    if (BB.isEHPad()) {
      return true;
    }

    for (const llvm::Instruction &I : BB) {
      if (isEHInstruction(I)) {
        return true;
      }

      if (const llvm::CallInst *CI = llvm::dyn_cast<llvm::CallInst>(&I); CI != nullptr && CI->isMustTailCall()) {
        return true;
      }
    }
  }

  return false;
}

std::set<std::string> parseFunctionNameFilter(const std::vector<std::string> &Values) {
  std::set<std::string> Names;

  for (const std::string &Value : Values) {
    for (const std::string &Name : splitCSV(Value)) {
      Names.insert(Name);
    }
  }

  return Names;
}

std::size_t countInstructions(const llvm::Function &F) {
  std::size_t Count = 0;

  for (const llvm::BasicBlock &BB : F) {
    for (const llvm::Instruction &I : BB) {
      if (!I.isDebugOrPseudoInst()) {
        ++Count;
      }
    }
  }

  return Count;
}

FunctionAnnotationMap collectAnnotations(llvm::Module &M) {
  FunctionAnnotationMap Map;

  llvm::GlobalVariable *AnnGV = M.getGlobalVariable("llvm.global.annotations");
  if (AnnGV == nullptr || !AnnGV->hasInitializer()) {
    return Map;
  }

  const llvm::ConstantArray *AnnArray = llvm::dyn_cast<llvm::ConstantArray>(AnnGV->getInitializer());
  if (AnnArray == nullptr) {
    return Map;
  }

  for (const llvm::Use &Op : AnnArray->operands()) {
    const llvm::ConstantStruct *AnnStruct = llvm::dyn_cast<llvm::ConstantStruct>(Op.get());
    if (AnnStruct == nullptr || AnnStruct->getNumOperands() < 2) {
      continue;
    }

    const llvm::Function *Fn = llvm::dyn_cast<llvm::Function>(AnnStruct->getOperand(0)->stripPointerCasts());
    const llvm::GlobalVariable *TextGV = llvm::dyn_cast<llvm::GlobalVariable>(AnnStruct->getOperand(1)->stripPointerCasts());
    if (Fn == nullptr || TextGV == nullptr || !TextGV->hasInitializer()) {
      continue;
    }

    const llvm::ConstantDataArray *Text = llvm::dyn_cast<llvm::ConstantDataArray>(TextGV->getInitializer());
    if (Text == nullptr || !Text->isCString()) {
      continue;
    }

    for (const std::string &Token : splitCSV(Text->getAsCString())) {
      Map[Fn].push_back(Token);
    }
  }

  return Map;
}

bool shouldProcessFunction(const llvm::Function &F, const std::set<std::string> &Whitelist, const std::set<std::string> &Blacklist, bool MergeAll, bool UseAnnotations, const FunctionAnnotationMap &AnnMap) {
  const std::string Name = F.getName().str();

  if (Blacklist.find(Name) != Blacklist.end()) {
    return false;
  }

  if (!Whitelist.empty()) {
    return Whitelist.find(Name) != Whitelist.end();
  }

  if (UseAnnotations && hasMergeAnnotation(F, AnnMap)) {
    return true;
  }

  return MergeAll;
}

bool hasSupportedSignature(const llvm::Function &F, const llvm::DataLayout &DL) {
  llvm::Type *RetTy = F.getReturnType();
  if (!RetTy->isVoidTy() && !isSupportedMergedScalarType(RetTy, DL)) {
    return false;
  }

  for (llvm::Type *ArgTy : F.getFunctionType()->params()) {
    if (!isSupportedMergedScalarType(ArgTy, DL)) {
      return false;
    }
  }

  return true;
}

llvm::AllocaInst *createEntryAlloca(llvm::Function &F, llvm::Type *Ty, llvm::StringRef Name) {
  llvm::BasicBlock &Entry = F.getEntryBlock();
  llvm::BasicBlock::iterator InsertIt = Entry.getFirstNonPHIOrDbgOrAlloca();
  if (InsertIt != Entry.end()) {
    llvm::IRBuilder<> B(&*InsertIt);
    return B.CreateAlloca(Ty, nullptr, Name);
  }
  llvm::IRBuilder<> B(&Entry);
  return B.CreateAlloca(Ty, nullptr, Name);
}

void storeValueToI8Slot(llvm::Value *V, llvm::Value *SlotI8, llvm::IRBuilder<> &B) {
  llvm::Value *TypedPtr = B.CreateBitCast(SlotI8, V->getType()->getPointerTo());
  B.CreateStore(V, TypedPtr);
}

llvm::Value *loadValueFromI8Slot(llvm::Type *Ty, llvm::Value *SlotI8, llvm::IRBuilder<> &B) {
  llvm::Value *TypedPtr = B.CreateBitCast(SlotI8, Ty->getPointerTo());
  return B.CreateLoad(Ty, TypedPtr);
}

} // namespace ollmerge
