#ifndef OLLMERGE_CORE_LOG_H
#define OLLMERGE_CORE_LOG_H

#include "llvm/Support/raw_ostream.h"

#include <memory>
#include <utility>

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

class LogLine {
public:
  explicit LogLine(llvm::raw_ostream &Output) : Out(&Output) {}
  ~LogLine() { finalize(); }

  LogLine(const LogLine &) = delete;
  LogLine &operator=(const LogLine &) = delete;

  LogLine(LogLine &&Other) noexcept : Out(Other.Out) { Other.Out = nullptr; }

  LogLine &operator=(LogLine &&Other) noexcept {
    if (this != &Other) {
      finalize();
      Out = Other.Out;
      Other.Out = nullptr;
    }
    return *this;
  }

  template <typename T> LogLine &operator<<(const T &Value) {
    if (Out != nullptr) {
      *Out << Value;
    }
    return *this;
  }

private:
  void finalize() {
    if (Out == nullptr) {
      return;
    }
    *Out << '\n';
    Out->flush();
    Out = nullptr;
  }

  llvm::raw_ostream *Out = nullptr;
};

inline LogLine logLine() { return LogLine(Log::instance().stream()); }

inline LogLine logLine(llvm::raw_ostream &Out) { return LogLine(Out); }

} // namespace ollmerge

#endif // OLLMERGE_CORE_LOG_H
