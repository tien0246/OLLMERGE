#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"

#include "OLLMERGE/Core/IRUtils.h"
#include "OLLMERGE/Core/StringUtils.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Operator.h"
#include "llvm/Support/raw_ostream.h"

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

bool hasOnlyFixedArityDirectCalls(const llvm::Value &V, unsigned FixedArity, llvm::SmallPtrSet<const llvm::Value *, 16> &Visited) {
  if (!Visited.insert(&V).second) {
    return true;
  }

  for (const llvm::Use &U : V.uses()) {
    const llvm::User *Usr = U.getUser();
    const llvm::CallBase *CB = llvm::dyn_cast<llvm::CallBase>(Usr);
    if (CB != nullptr) {
      if (!CB->isCallee(&U)) {
        return false;
      }
      if (CB->arg_size() != FixedArity) {
        return false;
      }
      continue;
    }

    const llvm::Operator *Op = llvm::dyn_cast<llvm::Operator>(Usr);
    if (Op != nullptr && Op->getOpcode() == llvm::Instruction::BitCast) {
      if (hasOnlyFixedArityDirectCalls(*Op, FixedArity, Visited)) {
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

bool usesVarArgRuntimeInstructions(const llvm::Function &F) {
  for (const llvm::BasicBlock &BB : F) {
    for (const llvm::Instruction &I : BB) {
      if (llvm::isa<llvm::VAArgInst>(I)) {
        return true;
      }
      const llvm::CallInst *CI = llvm::dyn_cast<llvm::CallInst>(&I);
      if (CI == nullptr) {
        continue;
      }
      const llvm::Function *Callee = CI->getCalledFunction();
      if (Callee == nullptr || !Callee->isIntrinsic()) {
        continue;
      }
      switch (Callee->getIntrinsicID()) {
      case llvm::Intrinsic::vastart:
      case llvm::Intrinsic::vaend:
      case llvm::Intrinsic::vacopy:
        return true;
      default:
        break;
      }
    }
  }
  return false;
}

bool hasSimpleVarArgSemantics(const llvm::Function &F) {
  if (!F.isVarArg()) {
    return true;
  }
  if (usesVarArgRuntimeInstructions(F)) {
    return false;
  }
  llvm::SmallPtrSet<const llvm::Value *, 16> Visited;
  return hasOnlyFixedArityDirectCalls(F, F.getFunctionType()->getNumParams(), Visited);
}

bool isSupportedMergedScalarType(llvm::Type *Ty, const llvm::DataLayout &DL) {
  (void)DL;
  if (Ty->isVoidTy() || Ty->isTokenTy() || Ty->isLabelTy() || Ty->isMetadataTy() || Ty->isX86_AMXTy()) {
    return false;
  }
  return Ty->isSized();
}

} // namespace

const char *toString(UnsupportedFunctionReason Reason) {
  switch (Reason) {
  case UnsupportedFunctionReason::None:
    return "none";
  case UnsupportedFunctionReason::Declaration:
    return "declaration";
  case UnsupportedFunctionReason::Intrinsic:
    return "intrinsic";
  case UnsupportedFunctionReason::Empty:
    return "empty";
  case UnsupportedFunctionReason::VarArgComplex:
    return "vararg_complex";
  case UnsupportedFunctionReason::Personality:
    return "personality";
  case UnsupportedFunctionReason::GeneratedDispatcher:
    return "generated_dispatcher";
  case UnsupportedFunctionReason::TokenReturn:
    return "token_return";
  case UnsupportedFunctionReason::EHPad:
    return "eh_pad";
  case UnsupportedFunctionReason::EHInstruction:
    return "eh_instruction";
  case UnsupportedFunctionReason::MustTailCall:
    return "musttail";
  }
  return "unknown";
}

const char *toString(FunctionSelectionReason Reason) {
  switch (Reason) {
  case FunctionSelectionReason::Selected:
    return "selected";
  case FunctionSelectionReason::Blacklisted:
    return "blacklisted";
  case FunctionSelectionReason::NotWhitelisted:
    return "not_whitelisted";
  case FunctionSelectionReason::MergeDisabledByPolicy:
    return "policy";
  }
  return "unknown";
}

const char *toString(SignatureSupportReason Reason) {
  switch (Reason) {
  case SignatureSupportReason::Supported:
    return "supported";
  case SignatureSupportReason::ReturnTypeUnsupported:
    return "ret_type";
  case SignatureSupportReason::ArgumentTypeUnsupported:
    return "arg_type";
  }
  return "unknown";
}

UnsupportedFunctionReason getUnsupportedFunctionReason(const llvm::Function &F) {
  if (F.isDeclaration()) {
    return UnsupportedFunctionReason::Declaration;
  }
  if (F.isIntrinsic()) {
    return UnsupportedFunctionReason::Intrinsic;
  }
  if (F.empty()) {
    return UnsupportedFunctionReason::Empty;
  }
  if (F.isVarArg()) {
    if (!hasSimpleVarArgSemantics(F)) {
      return UnsupportedFunctionReason::VarArgComplex;
    }
  }

  if (F.hasPersonalityFn()) {
    return UnsupportedFunctionReason::Personality;
  }

  if (F.getName().starts_with("__ollmerge_merged_")) {
    return UnsupportedFunctionReason::GeneratedDispatcher;
  }

  if (F.getReturnType()->isTokenTy()) {
    return UnsupportedFunctionReason::TokenReturn;
  }

  for (const llvm::BasicBlock &BB : F) {
    if (BB.isEHPad()) {
      return UnsupportedFunctionReason::EHPad;
    }

    for (const llvm::Instruction &I : BB) {
      if (isEHInstruction(I)) {
        return UnsupportedFunctionReason::EHInstruction;
      }

      if (const llvm::CallInst *CI = llvm::dyn_cast<llvm::CallInst>(&I); CI != nullptr && CI->isMustTailCall()) {
        return UnsupportedFunctionReason::MustTailCall;
      }
    }
  }

  return UnsupportedFunctionReason::None;
}

bool isUnsupportedFunction(const llvm::Function &F) { return getUnsupportedFunctionReason(F) != UnsupportedFunctionReason::None; }

FunctionSelectionReason getFunctionSelectionReason(const llvm::Function &F, const std::set<std::string> &Whitelist, const std::set<std::string> &Blacklist, bool MergeAll, bool UseAnnotations,
                                                   const FunctionAnnotationMap &AnnMap) {
  const std::string Name = F.getName().str();

  if (Blacklist.find(Name) != Blacklist.end()) {
    return FunctionSelectionReason::Blacklisted;
  }

  if (!Whitelist.empty()) {
    if (Whitelist.find(Name) != Whitelist.end()) {
      return FunctionSelectionReason::Selected;
    }
    return FunctionSelectionReason::NotWhitelisted;
  }

  if (UseAnnotations && hasMergeAnnotation(F, AnnMap)) {
    return FunctionSelectionReason::Selected;
  }

  if (MergeAll) {
    return FunctionSelectionReason::Selected;
  }

  return FunctionSelectionReason::MergeDisabledByPolicy;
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
  return getFunctionSelectionReason(F, Whitelist, Blacklist, MergeAll, UseAnnotations, AnnMap) == FunctionSelectionReason::Selected;
}

SignatureSupportReason getSignatureSupportReason(const llvm::Function &F, const llvm::DataLayout &DL) {
  llvm::Type *RetTy = F.getReturnType();
  if (!RetTy->isVoidTy() && !isSupportedMergedScalarType(RetTy, DL)) {
    return SignatureSupportReason::ReturnTypeUnsupported;
  }

  for (llvm::Type *ArgTy : F.getFunctionType()->params()) {
    if (!isSupportedMergedScalarType(ArgTy, DL)) {
      return SignatureSupportReason::ArgumentTypeUnsupported;
    }
  }

  return SignatureSupportReason::Supported;
}

bool hasSupportedSignature(const llvm::Function &F, const llvm::DataLayout &DL) {
  return getSignatureSupportReason(F, DL) == SignatureSupportReason::Supported;
}

std::string getFunctionSignatureShapeKey(const llvm::Function &F) {
  std::string Key;
  llvm::raw_string_ostream OS(Key);
  F.getReturnType()->print(OS);
  OS << "(";
  bool First = true;
  for (llvm::Type *ArgTy : F.getFunctionType()->params()) {
    if (!First) {
      OS << ",";
    }
    ArgTy->print(OS);
    First = false;
  }
  OS << ")";
  return std::string(OS.str());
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
