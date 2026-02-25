#include "OLLMERGE/Core/Log.h"
#include "OLLMERGE/Core/ObfuscationPassWrapper.h"
#include "OLLMERGE/Core/PassFactory.h"

#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"

#include <functional>
#include <unistd.h>

using namespace llvm;

namespace {

void registerOLLMERGEPasses(PassBuilder &PB) {
  ollmerge::Log &Logger = ollmerge::Log::instance();
  Logger.init();
  Logger.stream() << "OLLMERGE: register callbacks pid=" << getpid() << "\n";
  Logger.stream().flush();

  std::function<bool(ModulePassManager &, const char *)> addMergePass = [](ModulePassManager &MPM, const char *OriginTag) -> bool {
    ollmerge::Log &Logger = ollmerge::Log::instance();
    Logger.init();
    Logger.stream() << "OLLMERGE: pipeline callback origin=" << OriginTag << " pid=" << getpid() << "\n";
    Logger.stream().flush();

    ollmerge::PassFactory &Factory = ollmerge::PassFactory::instance();
    std::unique_ptr<ollmerge::ObfuscationPass> MergePass = Factory.createPass("merge");
    if (!MergePass) {
      Logger.stream() << "OLLMERGE: unable to create built-in pass 'merge'"
                      << " origin=" << OriginTag << " pid=" << getpid() << "\n";
      Logger.stream().flush();
      return false;
    }

    Logger.stream() << "OLLMERGE: register pass 'merge'"
                    << " origin=" << OriginTag << " pid=" << getpid() << "\n";
    Logger.stream().flush();
    MPM.addPass(ollmerge::ObfuscationPassWrapper(std::move(MergePass)));
    return true;
  };

  PB.registerPipelineEarlySimplificationEPCallback([addMergePass](ModulePassManager &MPM, OptimizationLevel) { addMergePass(MPM, "clang-ep"); });

  PB.registerPipelineParsingCallback([addMergePass](StringRef Name, ModulePassManager &MPM, ArrayRef<PassBuilder::PipelineElement>) {
    if (Name != "merge") {
      return false;
    }
    return addMergePass(MPM, "opt-pipeline");
  });
}

} // namespace

extern "C" LLVM_ATTRIBUTE_WEAK __attribute__((visibility("default"))) ::llvm::PassPluginLibraryInfo llvmGetPassPluginInfo() {
  ollmerge::Log &Logger = ollmerge::Log::instance();
  Logger.init();
  Logger.stream() << "OLLMERGE: plugin info requested pid=" << getpid() << "\n";
  Logger.stream().flush();

  return {LLVM_PLUGIN_API_VERSION, "OLLMERGE", "0.1.0", [](PassBuilder &PB) { registerOLLMERGEPasses(PB); }};
}