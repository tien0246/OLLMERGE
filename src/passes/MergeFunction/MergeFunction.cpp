#include "OLLMERGE/passes/MergeFunction/MergeFunction.h"

#include <unistd.h>

#include <algorithm>
#include <set>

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
  const unsigned MaxFunctions = Cfg.MaxFunctions;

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

  SlotABIMetrics TotalSlotMetrics;
  unsigned TotalDispatchCaseCount = 0;
  unsigned DispatchersBuilt = 0;
  const unsigned GroupLimit = MaxFunctions == 0 ? static_cast<unsigned>(Candidates.size()) : MaxFunctions;

  for (unsigned GroupStart = 0; GroupStart < Candidates.size(); GroupStart += GroupLimit) {
    const unsigned GroupSize = std::min(GroupLimit, static_cast<unsigned>(Candidates.size() - GroupStart));
    ArrayRef<Function *> Group(Candidates.data() + GroupStart, GroupSize);

    unsigned DispatcherMaxArgs = 0;
    for (Function *Candidate : Group) {
      DispatcherMaxArgs = std::max(DispatcherMaxArgs, static_cast<unsigned>(Candidate->arg_size()));
    }

    logLine(Log) << "MergeFunction: dispatcher_begin"
                 << " index=" << DispatchersBuilt << " size=" << Group.size() << " max_args=" << DispatcherMaxArgs;

    SlotABIMetrics DispatcherSlotMetrics;
    Function *Merged = buildMergedDispatcher(M, Group, DispatcherMaxArgs, DispatchersBuilt, &DispatcherSlotMetrics, &Log);

    logLine(Log) << "MergeFunction: promote_alloca_begin merged_func=" << Merged->getName();
    promoteEntryAllocas(*Merged);
    logLine(Log) << "MergeFunction: promote_alloca_end merged_func=" << Merged->getName();

    if (Cfg.CanonicalizeDispatcher) {
      logLine(Log) << "MergeFunction: canonicalize_begin merged_func=" << Merged->getName();
      canonicalizeMergedDispatcher(*Merged, &Log);
      logLine(Log) << "MergeFunction: canonicalize_end merged_func=" << Merged->getName();
    }

    unsigned DispatchCaseCount = 0;
    if (Cfg.FlattenDispatcher) {
      logLine(Log) << "MergeFunction: flatten_begin merged_func=" << Merged->getName();

      DispatchCaseCount = flattenDispatcherToInstructionCases(*Merged, &Log);

      logLine(Log) << "MergeFunction: flatten_end"
                   << " merged_func=" << Merged->getName() << " dispatcher_cases=" << DispatchCaseCount;

      if (Cfg.CanonicalizeDispatcher) {
        logLine(Log) << "MergeFunction: post_flatten_canonicalize_skipped"
                     << " merged_func=" << Merged->getName() << " reason=stability";
      }
    }

    logLine(Log) << "MergeFunction: wrapper_rewrite_begin"
                 << " index=" << DispatchersBuilt << " count=" << Group.size();

    for (unsigned LocalIndex = 0; LocalIndex < Group.size(); ++LocalIndex) {
      Function *Target = Group[LocalIndex];
      rewriteFunctionAsWrapper(*Target, *Merged, LocalIndex, DispatcherMaxArgs, &DispatcherSlotMetrics);

      logLine(Log) << "MergeFunction: wrapper_rewrite_done"
                   << " index=" << DispatchersBuilt << " selector=" << LocalIndex << " func=" << Target->getName();
    }

    logLine(Log) << "MergeFunction: dispatcher_end"
                 << " index=" << DispatchersBuilt << " size=" << Group.size() << " dispatcher_cases=" << DispatchCaseCount;
    logLine(Log) << "MergeFunction: slot_abi_metrics"
                 << " index=" << DispatchersBuilt << " wrapper_funcs=" << DispatcherSlotMetrics.WrapperFunctionsRewritten
                 << " wrapper_arg_slots=" << DispatcherSlotMetrics.WrapperArgSlots << " wrapper_ret_slots=" << DispatcherSlotMetrics.WrapperRetSlots
                 << " wrapper_padding_slots=" << DispatcherSlotMetrics.WrapperPaddingSlots << " internal_calls=" << DispatcherSlotMetrics.InternalCallsRewritten
                 << " internal_arg_slots=" << DispatcherSlotMetrics.InternalCallArgSlots << " internal_ret_slots=" << DispatcherSlotMetrics.InternalCallRetSlots
                 << " internal_padding_slots=" << DispatcherSlotMetrics.InternalCallPaddingSlots;

    TotalSlotMetrics.merge(DispatcherSlotMetrics);
    TotalDispatchCaseCount += DispatchCaseCount;
    ++DispatchersBuilt;
  }

  logLine(Log) << "MergeFunction: dispatchers=" << DispatchersBuilt
               << " config_path=" << ConfigState.Path << " config_loaded=" << (ConfigState.LoadedFromDisk ? "1" : "0") << " functions_rewritten=" << Candidates.size() << " whitelist_count=" << Whitelist.size() << " blacklist_count=" << Blacklist.size() << " merge_all=" << (MergeAll ? "1" : "0") << " use_annotations=" << (UseAnnotations ? "1" : "0") << " min_functions=" << MinFunctions << " max_functions=" << MaxFunctions << " split_before_merge=" << (Cfg.SplitBeforeMerge ? "on" : "off") << " split_count=" << SplitCounter << " deep_canonicalize=" << (Cfg.CanonicalizeDispatcher ? "on" : "off") << " instcombine_policy=fixed_off" << " flatten_dispatcher=" << (Cfg.FlattenDispatcher ? "on" : "off") << " shape_dedup_all=" << (Cfg.ShapeDedupAll ? "on" : "off") << " dispatcher_cases=" << TotalDispatchCaseCount;
  logLine(Log) << "MergeFunction: slot_abi_total_metrics"
               << " wrapper_funcs=" << TotalSlotMetrics.WrapperFunctionsRewritten << " wrapper_arg_slots=" << TotalSlotMetrics.WrapperArgSlots
               << " wrapper_ret_slots=" << TotalSlotMetrics.WrapperRetSlots << " wrapper_padding_slots=" << TotalSlotMetrics.WrapperPaddingSlots
               << " internal_calls=" << TotalSlotMetrics.InternalCallsRewritten << " internal_arg_slots=" << TotalSlotMetrics.InternalCallArgSlots
               << " internal_ret_slots=" << TotalSlotMetrics.InternalCallRetSlots << " internal_padding_slots=" << TotalSlotMetrics.InternalCallPaddingSlots;

  return PreservedAnalyses::none();
}

} // namespace ollmerge
