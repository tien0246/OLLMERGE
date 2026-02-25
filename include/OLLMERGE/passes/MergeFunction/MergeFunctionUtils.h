#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H

#include "llvm/IR/DataLayout.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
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

llvm::Value *packToI64(llvm::Value *V, llvm::IRBuilder<> &B);

llvm::Value *unpackFromI64(llvm::Value *V, llvm::Type *DstTy, llvm::IRBuilder<> &B);

bool isEHInstruction(const llvm::Instruction &I);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_UTILS_H