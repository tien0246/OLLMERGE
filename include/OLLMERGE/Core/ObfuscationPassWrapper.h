#ifndef OLLMERGE_CORE_OBFUSCATION_PASS_WRAPPER_H
#define OLLMERGE_CORE_OBFUSCATION_PASS_WRAPPER_H

#include "OLLMERGE/Core/ObfuscationPass.h"
#include "llvm/IR/PassManager.h"

#include <memory>

namespace ollmerge {

class ObfuscationPassWrapper : public llvm::PassInfoMixin<ObfuscationPassWrapper> {
public:
  explicit ObfuscationPassWrapper(std::unique_ptr<ObfuscationPass> Pass) : PassImpl(std::move(Pass)) {}

  llvm::PreservedAnalyses run(llvm::Module &M, llvm::ModuleAnalysisManager &AM) { return PassImpl->run(M, AM); }

private:
  std::unique_ptr<ObfuscationPass> PassImpl;
};

} // namespace ollmerge

#endif // OLLMERGE_CORE_OBFUSCATION_PASS_WRAPPER_H