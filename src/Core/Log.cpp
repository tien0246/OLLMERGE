#include "OLLMERGE/Core/Log.h"

#include "llvm/Support/FileSystem.h"

#include <cstdlib>
#include <string>

namespace ollmerge {

Log &Log::instance() {
  static Log Logger;
  return Logger;
}

void Log::init() {
  if (Initialized) {
    return;
  }

#ifdef OLLMERGE_ENABLE_LOG
  const char *EnabledEnv = std::getenv("OLLMERGE_LOG");
  if (EnabledEnv != nullptr && std::string(EnabledEnv) == "0") {
    Enabled = false;
  }

  const char *PathEnv = std::getenv("OLLMERGE_LOG_FILE");
  const char *LogPath = PathEnv != nullptr ? PathEnv : "OLLMERGE.log";

  std::error_code EC;
  const llvm::sys::fs::OpenFlags OpenFlags = static_cast<llvm::sys::fs::OpenFlags>(llvm::sys::fs::OF_Text | llvm::sys::fs::OF_Append);
  FileStream = std::make_unique<llvm::raw_fd_ostream>(LogPath, EC, OpenFlags);
  if (EC) {
    Enabled = false;
    FileStream.reset();
  }
#else
  Enabled = false;
#endif

  Initialized = true;
}

llvm::raw_ostream &Log::stream() {
  if (!Initialized) {
    init();
  }

  if (!Enabled || !FileStream) {
    return llvm::nulls();
  }

  return *FileStream;
}

} // namespace ollmerge
