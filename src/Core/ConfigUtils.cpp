#include "OLLMERGE/Core/ConfigUtils.h"

#include "llvm/ADT/SmallString.h"
#include "llvm/Support/Path.h"

#include <dlfcn.h>

namespace ollmerge {

std::string getConfigPathNextToSharedObject(const void *AnchorSymbol, llvm::StringRef FileName) {
  Dl_info Info{};
  if (dladdr(AnchorSymbol, &Info) == 0 || Info.dli_fname == nullptr) {
    return FileName.str();
  }

  llvm::SmallString<256> Path(Info.dli_fname);
  llvm::sys::path::remove_filename(Path);
  llvm::sys::path::append(Path, FileName);
  return std::string(Path.str());
}

} // namespace ollmerge
