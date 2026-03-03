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

bool isUnsupportedFunction(const llvm::Function &F);

std::set<std::string> parseFunctionNameFilter(const std::vector<std::string> &Values);

std::size_t countInstructions(const llvm::Function &F);

FunctionAnnotationMap collectAnnotations(llvm::Module &M);

bool shouldProcessFunction(const llvm::Function &F, const std::set<std::string> &Whitelist, const std::set<std::string> &Blacklist, bool MergeAll, bool UseAnnotations, const FunctionAnnotationMap &AnnMap);

bool hasSupportedSignature(const llvm::Function &F, const llvm::DataLayout &DL);

llvm::AllocaInst *createEntryAlloca(llvm::Function &F, llvm::Type *Ty, llvm::StringRef Name);

void storeValueToI8Slot(llvm::Value *V, llvm::Value *SlotI8, llvm::IRBuilder<> &B);

llvm::Value *loadValueFromI8Slot(llvm::Type *Ty, llvm::Value *SlotI8, llvm::IRBuilder<> &B);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H
