#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_DEDUP_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_DEDUP_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Value.h"

#include <string>

namespace ollmerge {

bool isPortableGroupedOperand(const llvm::Value *V, const llvm::Function &F);

bool isSafeInstructionForGroupedShapeDedup(const llvm::Instruction &I);

bool isSafePayloadForShapeDedup(const llvm::BasicBlock &BB, bool RequireEmptyPayload, const char **Reason = nullptr);

std::string buildBlockShapeKey(const llvm::BasicBlock &BB, const char **SkipReason = nullptr);

std::string buildUncondBlockDedupKey(const llvm::BasicBlock &BB, const llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_DEDUP_H