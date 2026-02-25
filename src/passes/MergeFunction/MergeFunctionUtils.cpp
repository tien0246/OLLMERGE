#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"

#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Operator.h"

namespace ollmerge {
namespace {

std::vector<std::string> splitCSV(llvm::StringRef Text) {
  std::vector<std::string> Out;
  llvm::SmallVector<llvm::StringRef, 8> Tokens;
  Text.split(Tokens, ',', -1, false);

  for (llvm::StringRef Token : Tokens) {
    llvm::StringRef Trimmed = Token.trim();
    if (!Trimmed.empty()) {
      Out.push_back(Trimmed.str());
    }
  }

  return Out;
}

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
  if (Ty->isIntegerTy()) {
    return Ty->getIntegerBitWidth() <= 64;
  }

  if (Ty->isPointerTy()) {
    return DL.getPointerTypeSizeInBits(Ty) <= 64;
  }

  return Ty->isFloatTy() || Ty->isDoubleTy();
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
      if (llvm::isa<llvm::InvokeInst>(I) || llvm::isa<llvm::CallBrInst>(I) || llvm::isa<llvm::LandingPadInst>(I) || llvm::isa<llvm::CatchPadInst>(I) || llvm::isa<llvm::CatchSwitchInst>(I) || llvm::isa<llvm::CleanupPadInst>(I) || llvm::isa<llvm::CleanupReturnInst>(I) || llvm::isa<llvm::CatchReturnInst>(I) || llvm::isa<llvm::ResumeInst>(I)) {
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

llvm::Value *packToI64(llvm::Value *V, llvm::IRBuilder<> &B) {
  llvm::Type *Ty = V->getType();
  llvm::Type *I64 = llvm::Type::getInt64Ty(B.getContext());

  if (Ty->isIntegerTy()) {
    unsigned Bits = Ty->getIntegerBitWidth();
    if (Bits == 64) {
      return V;
    }
    return B.CreateZExt(V, I64);
  }

  if (Ty->isPointerTy()) {
    return B.CreatePtrToInt(V, I64);
  }

  if (Ty->isFloatTy()) {
    llvm::Value *I32 = B.CreateBitCast(V, llvm::Type::getInt32Ty(B.getContext()));
    return B.CreateZExt(I32, I64);
  }

  if (Ty->isDoubleTy()) {
    return B.CreateBitCast(V, I64);
  }

  llvm_unreachable("unsupported type in packToI64");
}

llvm::Value *unpackFromI64(llvm::Value *V, llvm::Type *DstTy, llvm::IRBuilder<> &B) {
  if (DstTy->isIntegerTy()) {
    unsigned Bits = DstTy->getIntegerBitWidth();
    if (Bits == 64) {
      return V;
    }
    return B.CreateTrunc(V, DstTy);
  }

  if (DstTy->isPointerTy()) {
    return B.CreateIntToPtr(V, DstTy);
  }

  if (DstTy->isFloatTy()) {
    llvm::Value *I32 = B.CreateTrunc(V, llvm::Type::getInt32Ty(B.getContext()));
    return B.CreateBitCast(I32, DstTy);
  }

  if (DstTy->isDoubleTy()) {
    return B.CreateBitCast(V, DstTy);
  }

  llvm_unreachable("unsupported type in unpackFromI64");
}

bool isEHInstruction(const llvm::Instruction &I) { return llvm::isa<llvm::LandingPadInst>(I) || llvm::isa<llvm::CatchPadInst>(I) || llvm::isa<llvm::CatchSwitchInst>(I) || llvm::isa<llvm::CleanupPadInst>(I) || llvm::isa<llvm::ResumeInst>(I) || llvm::isa<llvm::CatchReturnInst>(I) || llvm::isa<llvm::CleanupReturnInst>(I) || llvm::isa<llvm::InvokeInst>(I) || llvm::isa<llvm::CallBrInst>(I); }

} // namespace ollmerge