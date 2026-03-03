#ifndef OLLMERGE_CORE_STRING_UTILS_H
#define OLLMERGE_CORE_STRING_UTILS_H

#include "llvm/ADT/StringRef.h"

#include <string>
#include <vector>

namespace ollmerge {

std::vector<std::string> splitCSV(llvm::StringRef Text);

} // namespace ollmerge

#endif // OLLMERGE_CORE_STRING_UTILS_H
