#ifndef OLLMERGE_PASSES_MERGE_FUNCTION_OPTIONS_H
#define OLLMERGE_PASSES_MERGE_FUNCTION_OPTIONS_H

#include <string>
#include <vector>

namespace ollmerge {

struct MergeOptions {
  bool Enabled = true;
  bool AllFunctions = true;
  bool UseAnnotations = true;
  std::vector<std::string> Whitelist;
  std::vector<std::string> Blacklist;
  unsigned MinFunctions = 2;
  unsigned MaxFunctions = 0;
  bool SplitBeforeMerge = true;
  bool CanonicalizeDispatcher = true;
  int CanonicalizeInstCombineMaxInsts = -1;
  bool FlattenDispatcher = true;
  bool ShapeDedupAll = false;
};

struct PluginOptions {
  MergeOptions Merge;
};

struct PluginOptionsState {
  PluginOptions Config;
  std::string Path;
  bool LoadedFromDisk = false;
  std::string Error;
};

const PluginOptionsState &getPluginOptionsState();

} // namespace ollmerge

#endif // OLLMERGE_PASSES_MERGE_FUNCTION_OPTIONS_H
