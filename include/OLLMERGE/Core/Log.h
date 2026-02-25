#ifndef OLLMERGE_CORE_LOG_H
#define OLLMERGE_CORE_LOG_H

#include "llvm/Support/raw_ostream.h"

#include <memory>

namespace llvm {
class raw_fd_ostream;
}

namespace ollmerge {

class Log {
public:
  static Log &instance();

  void init();
  llvm::raw_ostream &stream();

private:
  Log() = default;

  bool Initialized = false;
  bool Enabled = true;
  std::unique_ptr<llvm::raw_fd_ostream> FileStream;
};

} // namespace ollmerge

#endif // OLLMERGE_CORE_LOG_H