#include "OLLMERGE/passes/MergeFunction/MergeFunctionOptions.h"

#include "OLLMERGE/Core/ConfigUtils.h"
#include "llvm/Support/YAMLTraits.h"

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
    IO.mapOptional("canonicalize_instcombine_max_insts", Cfg.CanonicalizeInstCombineMaxInsts, -1);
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

PluginOptionsState loadPluginOptions() {
  PluginOptionsState State;
  State.Path = getConfigPathNextToSharedObject(reinterpret_cast<const void *>(&getPluginOptionsState), "config.yaml");

  if (!loadYamlConfigFile(State.Path, State.Config, State.Error)) {
    State.Config = PluginOptions{};
    State.Error += ", using defaults";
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
