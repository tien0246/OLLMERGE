#include "OLLMERGE/Core/StringUtils.h"

#include "llvm/ADT/SmallVector.h"

namespace ollmerge {

std::vector<std::string> splitCSV(llvm::StringRef Text) {
  std::vector<std::string> Out;
  llvm::SmallVector<llvm::StringRef, 8> Tokens;
  Text.split(Tokens, ',', -1, false);

  for (llvm::StringRef Token : Tokens) {
    llvm::StringRef Trimmed = Token.trim();
    if (!Trimmed.empty()) {
      Out.push_back(Trimmed.str());
    }
  }

  return Out;
}

} // namespace ollmerge
