#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_REWRITE_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_REWRITE_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"

namespace ollmerge {

bool rewriteBlockToDispatcher(llvm::BasicBlock &BB, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap, llvm::AllocaInst *StateSlot, llvm::BasicBlock *DispatchBB);
bool rewriteBlockToDispatcher(llvm::BasicBlock &BB, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap, llvm::AllocaInst *StateSlot, llvm::BasicBlock *DispatchBB, llvm::ArrayRef<llvm::BasicBlock *> TrapDefaultTargets);

bool groupNeedsLocalDispatch(llvm::ArrayRef<llvm::BasicBlock *> Members, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap);

bool canRewriteGroupedInstructionBlock(llvm::BasicBlock &Rep, llvm::ArrayRef<llvm::BasicBlock *> Members, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap);

bool rewriteGroupedUncondBlockToDispatcher(llvm::BasicBlock &Rep, llvm::ArrayRef<llvm::BasicBlock *> Members, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap, llvm::AllocaInst *StateSlot, llvm::BasicBlock *DispatchBB, llvm::SwitchInst &DispatchSwitch);

bool rewriteGroupedInstructionBlockToDispatcher(llvm::BasicBlock &Rep, llvm::ArrayRef<llvm::BasicBlock *> Members, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap, llvm::AllocaInst *StateSlot, llvm::BasicBlock *DispatchBB, llvm::SwitchInst &DispatchSwitch);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_REWRITE_H
