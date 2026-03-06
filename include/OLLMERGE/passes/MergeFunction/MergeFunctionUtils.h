#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H

#include "llvm/IR/DataLayout.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace ollmerge {

using FunctionAnnotationMap = std::map<const llvm::Function *, std::vector<std::string>>;

enum class UnsupportedFunctionReason {
  None = 0,
  Declaration,
  Intrinsic,
  Empty,
  VarArgComplex,
  Personality,
  GeneratedDispatcher,
  TokenReturn,
  EHPad,
  EHInstruction,
  MustTailCall
};

enum class FunctionSelectionReason {
  Selected = 0,
  Blacklisted,
  NotWhitelisted,
  MergeDisabledByPolicy
};

enum class SignatureSupportReason {
  Supported = 0,
  ReturnTypeUnsupported,
  ArgumentTypeUnsupported
};

const char *toString(UnsupportedFunctionReason Reason);

const char *toString(FunctionSelectionReason Reason);

const char *toString(SignatureSupportReason Reason);

UnsupportedFunctionReason getUnsupportedFunctionReason(const llvm::Function &F);

bool isUnsupportedFunction(const llvm::Function &F);

std::set<std::string> parseFunctionNameFilter(const std::vector<std::string> &Values);

std::size_t countInstructions(const llvm::Function &F);

FunctionAnnotationMap collectAnnotations(llvm::Module &M);

bool shouldProcessFunction(const llvm::Function &F, const std::set<std::string> &Whitelist, const std::set<std::string> &Blacklist, bool MergeAll, bool UseAnnotations, const FunctionAnnotationMap &AnnMap);

FunctionSelectionReason getFunctionSelectionReason(const llvm::Function &F, const std::set<std::string> &Whitelist, const std::set<std::string> &Blacklist, bool MergeAll, bool UseAnnotations, const FunctionAnnotationMap &AnnMap);

SignatureSupportReason getSignatureSupportReason(const llvm::Function &F, const llvm::DataLayout &DL);

bool hasSupportedSignature(const llvm::Function &F, const llvm::DataLayout &DL);

std::string getFunctionSignatureShapeKey(const llvm::Function &F);

llvm::AllocaInst *createEntryAlloca(llvm::Function &F, llvm::Type *Ty, llvm::StringRef Name);

void storeValueToI8Slot(llvm::Value *V, llvm::Value *SlotI8, llvm::IRBuilder<> &B);

llvm::Value *loadValueFromI8Slot(llvm::Type *Ty, llvm::Value *SlotI8, llvm::IRBuilder<> &B);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H
