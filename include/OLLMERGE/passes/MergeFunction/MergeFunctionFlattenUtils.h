#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_UTILS_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_UTILS_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Twine.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Type.h"

#include <string>

namespace ollmerge {

void demoteAllPHIs(llvm::Function &F);

void demoteCrossBlockRegisters(llvm::Function &F);

bool getStateForSuccessor(llvm::BasicBlock *Succ, llvm::DenseMap<llvm::BasicBlock *, llvm::ConstantInt *> &StateMap, llvm::Value *&OutState);

llvm::AllocaInst *createLocalStateSlot(llvm::Function &F, llvm::Type *StateTy, const llvm::Twine &Name);

std::string buildInstructionIdentityKey(const llvm::Instruction &I);

bool hasValuesUsedOutsideBlock(const llvm::BasicBlock &BB);

unsigned countPayloadInstructions(const llvm::BasicBlock &BB);

void collectPayloadInstructions(llvm::BasicBlock &BB, llvm::SmallVectorImpl<llvm::Instruction *> &Out);

void collectPayloadInstructions(const llvm::BasicBlock &BB, llvm::SmallVectorImpl<const llvm::Instruction *> &Out);

unsigned hoistStaticAllocasToEntry(llvm::Function &F);

llvm::Instruction *findSecondSplitCandidate(llvm::BasicBlock &BB);

unsigned splitToSinglePayloadBlocks(llvm::Function &F);

unsigned splitDispatchCaseTargetsToSinglePayload(llvm::SwitchInst &DispatchSwitch);

bool isPortablePhiOperand(const llvm::Value *V);

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_FLATTEN_UTILS_H