#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_H

#include "OLLMERGE/Core/ObfuscationPass.h"

namespace ollmerge {

class MergeFunction : public ObfuscationPass {
public:
  llvm::PreservedAnalyses run(llvm::Module &M, llvm::ModuleAnalysisManager &AM) override;
};

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_H