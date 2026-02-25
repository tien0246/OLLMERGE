#ifndef OLLMERGE_CORE_OBFUSCATION_PASS_H
#define OLLMERGE_CORE_OBFUSCATION_PASS_H

#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"

namespace ollmerge {

class ObfuscationPass {
public:
  virtual ~ObfuscationPass() = default;
  virtual llvm::PreservedAnalyses run(llvm::Module &M, llvm::ModuleAnalysisManager &AM) = 0;
};

} // namespace ollmerge

#endif // OLLMERGE_CORE_OBFUSCATION_PASS_H