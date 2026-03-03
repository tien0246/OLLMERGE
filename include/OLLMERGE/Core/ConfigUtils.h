#ifndef OLLMERGE_CORE_CONFIG_UTILS_H
#define OLLMERGE_CORE_CONFIG_UTILS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/YAMLTraits.h"

#include <string>

namespace ollmerge {

std::string getConfigPathNextToSharedObject(const void *AnchorSymbol, llvm::StringRef FileName);

template <typename ConfigT> bool loadYamlConfigFile(llvm::StringRef Path, ConfigT &OutConfig, std::string &OutError) {
  llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> BufferOrErr = llvm::MemoryBuffer::getFile(Path);
  if (!BufferOrErr) {
    OutError = "cannot open " + Path.str() + " (" + BufferOrErr.getError().message() + ")";
    return false;
  }

  llvm::yaml::Input Yin(BufferOrErr.get()->getBuffer());
  Yin >> OutConfig;
  if (std::error_code Err = Yin.error()) {
    OutError = "yaml parse error in " + Path.str() + ": " + Err.message();
    return false;
  }

  OutError.clear();
  return true;
}

} // namespace ollmerge

#endif // OLLMERGE_CORE_CONFIG_UTILS_H
