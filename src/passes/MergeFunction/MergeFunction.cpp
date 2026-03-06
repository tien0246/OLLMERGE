#include "OLLMERGE/passes/MergeFunction/MergeFunction.h"

#include <unistd.h>

#include <algorithm>
#include <map>
#include <set>
#include <vector>

#include "OLLMERGE/Core/Log.h"
#include "OLLMERGE/Core/PassRegistry.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionDispatcher.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionFlatten.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionOptions.h"
#include "OLLMERGE/passes/MergeFunction/MergeFunctionUtils.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/PassManager.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace ollmerge {

OLLMERGE_REGISTER_PASS(MergeFunction, "merge");

PreservedAnalyses MergeFunction::run(Module &M, ModuleAnalysisManager &) {
  const PluginOptionsState &ConfigState = getPluginOptionsState();
  const MergeOptions &Cfg = ConfigState.Config.Merge;
  std::set<std::string> Whitelist = parseFunctionNameFilter(Cfg.Whitelist);
  std::set<std::string> Blacklist = parseFunctionNameFilter(Cfg.Blacklist);
  const bool MergeAll = Cfg.AllFunctions;
  const bool UseAnnotations = Cfg.UseAnnotations;
  const unsigned MinFunctions = std::max(2U, Cfg.MinFunctions);

  raw_ostream &Log = ollmerge::Log::instance().stream();
  logLine(Log) << "MergeFunction: begin"
               << " pid=" << getpid() << " module=" << M.getName() << " config_path=" << ConfigState.Path;

  if (!Cfg.Enabled) {
    logLine(Log) << "MergeFunction: disabled config_path=" << ConfigState.Path;
    return PreservedAnalyses::all();
  }

  if (!ConfigState.Error.empty()) {
    logLine(Log) << "MergeFunction: config_warning path=" << ConfigState.Path << " message=\"" << ConfigState.Error << "\"";
  }

  FunctionAnnotationMap AnnMap = collectAnnotations(M);
  const DataLayout &DL = M.getDataLayout();

  SmallVector<Function *, 32> Candidates;
  unsigned CandidateMaxArgs = 0;
  std::size_t UnsupportedSkipCount = 0;
  std::size_t SelectionSkipCount = 0;
  std::size_t SignatureSkipCount = 0;
  std::map<std::string, std::size_t> UnsupportedSkipReasons;
  std::map<std::string, std::size_t> SelectionSkipReasons;
  std::map<std::string, std::size_t> SignatureSkipReasons;
  for (Function &F : M) {
    const UnsupportedFunctionReason UnsupportedReason = getUnsupportedFunctionReason(F);
    if (UnsupportedReason != UnsupportedFunctionReason::None) {
      ++UnsupportedSkipCount;
      ++UnsupportedSkipReasons[toString(UnsupportedReason)];
      continue;
    }
    const FunctionSelectionReason SelectionReason = getFunctionSelectionReason(F, Whitelist, Blacklist, MergeAll, UseAnnotations, AnnMap);
    if (SelectionReason != FunctionSelectionReason::Selected) {
      ++SelectionSkipCount;
      ++SelectionSkipReasons[toString(SelectionReason)];
      continue;
    }
    const SignatureSupportReason SignatureReason = getSignatureSupportReason(F, DL);
    if (SignatureReason != SignatureSupportReason::Supported) {
      ++SignatureSkipCount;
      ++SignatureSkipReasons[toString(SignatureReason)];
      continue;
    }

    Candidates.push_back(&F);
    CandidateMaxArgs = std::max(CandidateMaxArgs, static_cast<unsigned>(F.arg_size()));

    logLine(Log) << "MergeFunction: candidate_selected"
                 << " func=" << F.getName() << " blocks=" << F.size() << " insts=" << countInstructions(F);
  }

  logLine(Log) << "MergeFunction: candidate_scan_done"
               << " candidates=" << Candidates.size() << " max_args=" << CandidateMaxArgs;
  logLine(Log) << "MergeFunction: skip_metrics_summary"
               << " unsupported_total=" << UnsupportedSkipCount << " selection_total=" << SelectionSkipCount << " signature_total=" << SignatureSkipCount;
  for (const std::pair<const std::string, std::size_t> &KV : UnsupportedSkipReasons) {
    logLine(Log) << "MergeFunction: skip_metrics_detail category=unsupported reason=" << KV.first << " count=" << KV.second;
  }
  for (const std::pair<const std::string, std::size_t> &KV : SelectionSkipReasons) {
    logLine(Log) << "MergeFunction: skip_metrics_detail category=selection reason=" << KV.first << " count=" << KV.second;
  }
  for (const std::pair<const std::string, std::size_t> &KV : SignatureSkipReasons) {
    logLine(Log) << "MergeFunction: skip_metrics_detail category=signature reason=" << KV.first << " count=" << KV.second;
  }

  if (Candidates.size() < MinFunctions) {
    logLine(Log) << "MergeFunction: skipped reason=insufficient_candidates"
                 << " candidate_count=" << Candidates.size() << " min_functions=" << MinFunctions << " config_path=" << ConfigState.Path;
    return PreservedAnalyses::all();
  }

  std::size_t SplitCounter = 0;
  if (Cfg.SplitBeforeMerge) {
    for (Function *F : Candidates) {
      logLine(Log) << "MergeFunction: split_begin"
                   << " func=" << F->getName() << " blocks_before=" << F->size() << " insts_before=" << countInstructions(*F);

      explodeToOneInstructionBlocks(*F, SplitCounter, &Log);

      logLine(Log) << "MergeFunction: split_end"
                   << " func=" << F->getName() << " blocks_after=" << F->size() << " insts_after=" << countInstructions(*F) << " total_splits=" << SplitCounter;
    }
  }

  const unsigned CandidateCount = static_cast<unsigned>(Candidates.size());
  const unsigned MaxFunctionsPerDispatcher = Cfg.MaxFunctions == 0 ? CandidateCount : std::max(1U, Cfg.MaxFunctions);
  std::vector<std::vector<Function *>> DispatcherGroups;
  std::vector<std::string> DispatcherGroupShapes;
  std::map<std::string, std::vector<Function *>> ShapeBuckets;
  std::vector<std::string> ShapeOrder;
  for (Function *F : Candidates) {
    const std::string ShapeKey = getFunctionSignatureShapeKey(*F);
    std::map<std::string, std::vector<Function *>>::iterator It = ShapeBuckets.find(ShapeKey);
    if (It == ShapeBuckets.end()) {
      ShapeOrder.push_back(ShapeKey);
    }
    ShapeBuckets[ShapeKey].push_back(F);
  }

  for (const std::string &ShapeKey : ShapeOrder) {
    const std::vector<Function *> &Bucket = ShapeBuckets[ShapeKey];
    for (unsigned Start = 0; Start < Bucket.size(); Start += MaxFunctionsPerDispatcher) {
      const unsigned End = std::min(Start + MaxFunctionsPerDispatcher, static_cast<unsigned>(Bucket.size()));
      std::vector<Function *> Group(Bucket.begin() + Start, Bucket.begin() + End);
      DispatcherGroups.push_back(std::move(Group));
      DispatcherGroupShapes.push_back(ShapeKey);
    }
  }

  unsigned DispatcherCount = 0;
  unsigned TotalDispatchCaseCount = 0;
  SlotABIMetrics TotalSlotMetrics;
  for (unsigned GroupIndex = 0; GroupIndex < DispatcherGroups.size(); ++GroupIndex, ++DispatcherCount) {
    const std::vector<Function *> &GroupStorage = DispatcherGroups[GroupIndex];
    ArrayRef<Function *> Group(GroupStorage.data(), GroupStorage.size());
    unsigned GroupMaxArgs = 0;
    for (Function *GroupedFunction : Group) {
      GroupMaxArgs = std::max(GroupMaxArgs, static_cast<unsigned>(GroupedFunction->arg_size()));
    }

    logLine(Log) << "MergeFunction: dispatcher_group_begin"
                 << " group=" << DispatcherCount << " size=" << Group.size() << " max_functions=" << MaxFunctionsPerDispatcher << " group_max_args=" << GroupMaxArgs
                 << " group_shape=\"" << DispatcherGroupShapes[GroupIndex] << "\"";

    logLine(Log) << "MergeFunction: build_dispatcher_begin"
                 << " group=" << DispatcherCount;

    SlotABIMetrics GroupSlotMetrics;
    Function *Merged = buildMergedDispatcher(M, Group, GroupMaxArgs, DispatcherCount, &GroupSlotMetrics, &Log);

    logLine(Log) << "MergeFunction: build_dispatcher_end"
                 << " group=" << DispatcherCount << " merged_func=" << Merged->getName();

    logLine(Log) << "MergeFunction: promote_alloca_begin merged_func=" << Merged->getName();
    promoteEntryAllocas(*Merged);
    logLine(Log) << "MergeFunction: promote_alloca_end merged_func=" << Merged->getName();

    if (Cfg.CanonicalizeDispatcher) {
      logLine(Log) << "MergeFunction: canonicalize_begin merged_func=" << Merged->getName();
      canonicalizeMergedDispatcher(*Merged, &Log);
      logLine(Log) << "MergeFunction: canonicalize_end merged_func=" << Merged->getName();
    }

    unsigned GroupDispatchCaseCount = 0;
    if (Cfg.FlattenDispatcher) {
      logLine(Log) << "MergeFunction: flatten_begin merged_func=" << Merged->getName();

      GroupDispatchCaseCount = flattenDispatcherToInstructionCases(*Merged, &Log);

      logLine(Log) << "MergeFunction: flatten_end"
                   << " merged_func=" << Merged->getName() << " dispatcher_cases=" << GroupDispatchCaseCount;

      if (Cfg.CanonicalizeDispatcher) {
        logLine(Log) << "MergeFunction: post_flatten_canonicalize_skipped"
                     << " merged_func=" << Merged->getName() << " reason=stability";
      }
    }
    TotalDispatchCaseCount += GroupDispatchCaseCount;

    logLine(Log) << "MergeFunction: wrapper_rewrite_begin"
                 << " group=" << DispatcherCount << " count=" << Group.size();

    for (unsigned LocalIndex = 0; LocalIndex < Group.size(); ++LocalIndex) {
      Function *Target = Group[LocalIndex];
      rewriteFunctionAsWrapper(*Target, *Merged, LocalIndex, GroupMaxArgs, &GroupSlotMetrics);

      logLine(Log) << "MergeFunction: wrapper_rewrite_done"
                   << " group=" << DispatcherCount << " index=" << LocalIndex << " selector=" << LocalIndex << " func=" << Target->getName();
    }

    logLine(Log) << "MergeFunction: dispatcher_group_end"
                 << " group=" << DispatcherCount << " size=" << Group.size() << " dispatcher_cases=" << GroupDispatchCaseCount;
    logLine(Log) << "MergeFunction: slot_abi_group_metrics"
                 << " group=" << DispatcherCount << " wrapper_funcs=" << GroupSlotMetrics.WrapperFunctionsRewritten << " wrapper_arg_slots=" << GroupSlotMetrics.WrapperArgSlots
                 << " wrapper_ret_slots=" << GroupSlotMetrics.WrapperRetSlots << " wrapper_padding_slots=" << GroupSlotMetrics.WrapperPaddingSlots
                 << " internal_calls=" << GroupSlotMetrics.InternalCallsRewritten << " internal_arg_slots=" << GroupSlotMetrics.InternalCallArgSlots
                 << " internal_ret_slots=" << GroupSlotMetrics.InternalCallRetSlots << " internal_padding_slots=" << GroupSlotMetrics.InternalCallPaddingSlots;
    TotalSlotMetrics.merge(GroupSlotMetrics);
  }

  logLine(Log) << "MergeFunction: dispatchers=" << DispatcherCount << " config_path=" << ConfigState.Path << " config_loaded=" << (ConfigState.LoadedFromDisk ? "1" : "0") << " functions_rewritten=" << Candidates.size() << " whitelist_count=" << Whitelist.size() << " blacklist_count=" << Blacklist.size() << " merge_all=" << (MergeAll ? "1" : "0") << " use_annotations=" << (UseAnnotations ? "1" : "0") << " split_before_merge=" << (Cfg.SplitBeforeMerge ? "on" : "off") << " max_functions=" << Cfg.MaxFunctions << " max_functions_effective=" << MaxFunctionsPerDispatcher << " split_count=" << SplitCounter << " deep_canonicalize=" << (Cfg.CanonicalizeDispatcher ? "on" : "off") << " instcombine_policy=fixed_off" << " flatten_dispatcher=" << (Cfg.FlattenDispatcher ? "on" : "off") << " shape_dedup_all=" << (Cfg.ShapeDedupAll ? "on" : "off") << " dispatcher_cases=" << TotalDispatchCaseCount;
  logLine(Log) << "MergeFunction: slot_abi_total_metrics"
               << " wrapper_funcs=" << TotalSlotMetrics.WrapperFunctionsRewritten << " wrapper_arg_slots=" << TotalSlotMetrics.WrapperArgSlots
               << " wrapper_ret_slots=" << TotalSlotMetrics.WrapperRetSlots << " wrapper_padding_slots=" << TotalSlotMetrics.WrapperPaddingSlots
               << " internal_calls=" << TotalSlotMetrics.InternalCallsRewritten << " internal_arg_slots=" << TotalSlotMetrics.InternalCallArgSlots
               << " internal_ret_slots=" << TotalSlotMetrics.InternalCallRetSlots << " internal_padding_slots=" << TotalSlotMetrics.InternalCallPaddingSlots;

  return PreservedAnalyses::none();
}

} // namespace ollmerge
