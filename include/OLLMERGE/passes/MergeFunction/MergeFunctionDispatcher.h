#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_DISPATCHER_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_DISPATCHER_H

#include <cstddef>

#include "llvm/ADT/ArrayRef.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/raw_ostream.h"

namespace ollmerge {

struct SlotABIMetrics {
  std::size_t WrapperFunctionsRewritten = 0;
  std::size_t WrapperArgSlots = 0;
  std::size_t WrapperRetSlots = 0;
  std::size_t WrapperPaddingSlots = 0;
  std::size_t InternalCallsRewritten = 0;
  std::size_t InternalCallArgSlots = 0;
  std::size_t InternalCallRetSlots = 0;
  std::size_t InternalCallPaddingSlots = 0;

  void merge(const SlotABIMetrics &Other) {
    WrapperFunctionsRewritten += Other.WrapperFunctionsRewritten;
    WrapperArgSlots += Other.WrapperArgSlots;
    WrapperRetSlots += Other.WrapperRetSlots;
    WrapperPaddingSlots += Other.WrapperPaddingSlots;
    InternalCallsRewritten += Other.InternalCallsRewritten;
    InternalCallArgSlots += Other.InternalCallArgSlots;
    InternalCallRetSlots += Other.InternalCallRetSlots;
    InternalCallPaddingSlots += Other.InternalCallPaddingSlots;
  }
};

bool explodeToOneInstructionBlocks(llvm::Function &F, std::size_t &SplitCounter, llvm::raw_ostream *Log = nullptr);

llvm::Function *buildMergedDispatcher(llvm::Module &M, llvm::ArrayRef<llvm::Function *> Group, unsigned MaxArgs, unsigned DispatcherIndex,
                                      SlotABIMetrics *Metrics = nullptr,
                                      llvm::raw_ostream *Log = nullptr);

void rewriteFunctionAsWrapper(llvm::Function &F, llvm::Function &Merged, unsigned SelectorIndex, unsigned MaxArgs, SlotABIMetrics *Metrics = nullptr);

void promoteEntryAllocas(llvm::Function &F);

void canonicalizeMergedDispatcher(llvm::Function &F, llvm::raw_ostream *Log = nullptr);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_DISPATCHER_H
