#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_H

#include "llvm/IR/Function.h"
#include "llvm/Support/raw_ostream.h"

namespace ollmerge {

unsigned flattenDispatcherToInstructionCases(llvm::Function &F, llvm::raw_ostream *Log = nullptr);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_H