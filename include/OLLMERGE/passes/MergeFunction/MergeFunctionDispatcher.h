#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_DISPATCHER_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_DISPATCHER_H

#include <cstddef>

#include "llvm/ADT/ArrayRef.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/raw_ostream.h"

namespace ollmerge {

bool explodeToOneInstructionBlocks(llvm::Function &F, std::size_t &SplitCounter, llvm::raw_ostream *Log = nullptr);

llvm::Function *buildMergedDispatcher(llvm::Module &M, llvm::ArrayRef<llvm::Function *> Group, unsigned MaxArgs, unsigned DispatcherIndex, llvm::raw_ostream *Log = nullptr);

void rewriteFunctionAsWrapper(llvm::Function &F, llvm::Function &Merged, unsigned SelectorIndex, unsigned MaxArgs);

void promoteEntryAllocas(llvm::Function &F);

void canonicalizeMergedDispatcher(llvm::Function &F, int InstCombineMaxInsts = -1, llvm::raw_ostream *Log = nullptr);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_DISPATCHER_H
