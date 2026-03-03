#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_VALIDATION_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_VALIDATION_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Value.h"

namespace ollmerge {

bool shouldKeepExactGroupedOperand(const llvm::Instruction &Inst, unsigned OpIndex);

bool isPortableGroupedOperand(const llvm::Value *V, const llvm::Function &F, const llvm::DominatorTree &DT, llvm::ArrayRef<llvm::BasicBlock *> RequiredBlocks);

bool isSafeInstructionForGroupedShapeDedup(const llvm::Instruction &I);

bool isSafePayloadForShapeDedup(const llvm::BasicBlock &BB, bool RequireEmptyPayload, const char **Reason = nullptr);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_VALIDATION_H
