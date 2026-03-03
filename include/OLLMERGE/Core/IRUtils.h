#ifndef OLLMERGE_CORE_IR_UTILS_H
#define OLLMERGE_CORE_IR_UTILS_H

#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Instruction.h"

namespace ollmerge {

bool isEHInstruction(const llvm::Instruction &I);
void emitTrapAndUnreachable(llvm::BasicBlock &BB);

} // namespace ollmerge

#endif // OLLMERGE_CORE_IR_UTILS_H
