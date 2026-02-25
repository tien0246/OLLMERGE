#include "OLLMERGE/passes/MergeFunction/MergeFunctionOptions.h"

#include "llvm/ADT/SmallString.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/YAMLTraits.h"

#include <dlfcn.h>
#include <system_error>

namespace llvm {
namespace yaml {

template <> struct MappingTraits<ollmerge::MergeOptions> {
  static void mapping(IO &IO, ollmerge::MergeOptions &Cfg) {
    IO.mapOptional("enabled", Cfg.Enabled, true);
    IO.mapOptional("all_functions", Cfg.AllFunctions, true);
    IO.mapOptional("use_annotations", Cfg.UseAnnotations, true);
    IO.mapOptional("whitelist", Cfg.Whitelist, std::vector<std::string>{});
    IO.mapOptional("blacklist", Cfg.Blacklist, std::vector<std::string>{});
    IO.mapOptional("min_functions", Cfg.MinFunctions, 2U);
    IO.mapOptional("max_functions", Cfg.MaxFunctions, 0U);
    IO.mapOptional("split_before_merge", Cfg.SplitBeforeMerge, true);
    IO.mapOptional("canonicalize_dispatcher", Cfg.CanonicalizeDispatcher, true);
    IO.mapOptional("flatten_dispatcher", Cfg.FlattenDispatcher, true);
    IO.mapOptional("shape_dedup_all", Cfg.ShapeDedupAll, false);
  }
};

template <> struct MappingTraits<ollmerge::PluginOptions> {
  static void mapping(IO &IO, ollmerge::PluginOptions &Cfg) { IO.mapOptional("merge", Cfg.Merge); }
};

} // namespace yaml
} // namespace llvm

namespace ollmerge {
namespace {

std::string getDefaultConfigPath() {
  Dl_info Info{};
  if (dladdr(reinterpret_cast<const void *>(&getDefaultConfigPath), &Info) == 0 || Info.dli_fname == nullptr) {
    return "config.yaml";
  }

  llvm::SmallString<256> Path(Info.dli_fname);
  llvm::sys::path::remove_filename(Path);
  llvm::sys::path::append(Path, "config.yaml");
  return std::string(Path.str());
}

PluginOptionsState loadPluginOptions() {
  PluginOptionsState State;
  State.Path = getDefaultConfigPath();

  llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> BufferOrErr = llvm::MemoryBuffer::getFile(State.Path);
  if (!BufferOrErr) {
    State.Error = "cannot open config.yaml (" + BufferOrErr.getError().message() + "), using defaults";
    return State;
  }

  llvm::yaml::Input Yin(BufferOrErr.get()->getBuffer());
  Yin >> State.Config;
  if (std::error_code Err = Yin.error()) {
    State.Config = PluginOptions{};
    State.Error = "yaml parse error: " + Err.message() + ", using defaults";
    return State;
  }

  State.LoadedFromDisk = true;
  return State;
}

} // namespace

const PluginOptionsState &getPluginOptionsState() {
  static const PluginOptionsState State = loadPluginOptions();
  return State;
}

} // namespace ollmerge