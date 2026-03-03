#include "OLLMERGE/Core/IRUtils.h"

#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Intrinsics.h"

namespace ollmerge {

bool isEHInstruction(const llvm::Instruction &I) { return llvm::isa<llvm::LandingPadInst>(I) || llvm::isa<llvm::CatchPadInst>(I) || llvm::isa<llvm::CatchSwitchInst>(I) || llvm::isa<llvm::CleanupPadInst>(I) || llvm::isa<llvm::ResumeInst>(I) || llvm::isa<llvm::CatchReturnInst>(I) || llvm::isa<llvm::CleanupReturnInst>(I) || llvm::isa<llvm::InvokeInst>(I) || llvm::isa<llvm::CallBrInst>(I); }

void emitTrapAndUnreachable(llvm::BasicBlock &BB) {
  llvm::Function *Parent = BB.getParent();
  if (Parent == nullptr || Parent->getParent() == nullptr) {
    return;
  }

  llvm::IRBuilder<> Builder(&BB);
  llvm::Function *Trap = llvm::Intrinsic::getDeclaration(Parent->getParent(), llvm::Intrinsic::trap);
  Builder.CreateCall(Trap);
  Builder.CreateUnreachable();
}

} // namespace ollmerge
