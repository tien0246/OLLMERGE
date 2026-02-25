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
#include "llvm/ADT/DenseMap.h"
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
  Log << "MergeFunction: begin"
      << " pid=" << getpid() << " module=" << M.getName() << " config_path=" << ConfigState.Path << "\n";
  Log.flush();

  if (!Cfg.Enabled) {
    Log << "MergeFunction: disabled config_path=" << ConfigState.Path << "\n";
    Log.flush();
    return PreservedAnalyses::all();
  }

  if (!ConfigState.Error.empty()) {
    Log << "MergeFunction: config_warning path=" << ConfigState.Path << " message=\"" << ConfigState.Error << "\"\n";
    Log.flush();
  }

  FunctionAnnotationMap AnnMap = collectAnnotations(M);
  const DataLayout &DL = M.getDataLayout();

  SmallVector<Function *, 32> Candidates;
  DenseMap<Function *, GlobalValue::LinkageTypes> OriginalLinkage;
  unsigned MaxArgs = 0;
  for (Function &F : M) {
    if (isUnsupportedFunction(F)) {
      continue;
    }
    if (!shouldProcessFunction(F, Whitelist, Blacklist, MergeAll, UseAnnotations, AnnMap)) {
      continue;
    }
    if (!hasSupportedSignature(F, DL)) {
      continue;
    }

    Candidates.push_back(&F);
    OriginalLinkage[&F] = F.getLinkage();
    MaxArgs = std::max(MaxArgs, static_cast<unsigned>(F.arg_size()));

    Log << "MergeFunction: candidate_selected"
        << " func=" << F.getName() << " blocks=" << F.size() << " insts=" << countInstructions(F) << "\n";
    Log.flush();
  }

  Log << "MergeFunction: candidate_scan_done"
      << " candidates=" << Candidates.size() << " max_args=" << MaxArgs << "\n";
  Log.flush();

  if (Candidates.size() < MinFunctions) {
    Log << "MergeFunction: skipped reason=insufficient_candidates"
        << " candidate_count=" << Candidates.size() << " min_functions=" << MinFunctions << " config_path=" << ConfigState.Path << "\n";
    Log.flush();
    return PreservedAnalyses::all();
  }

  std::size_t SplitCounter = 0;
  if (Cfg.SplitBeforeMerge) {
    for (Function *F : Candidates) {
      Log << "MergeFunction: split_begin"
          << " func=" << F->getName() << " blocks_before=" << F->size() << " insts_before=" << countInstructions(*F) << "\n";
      Log.flush();

      explodeToOneInstructionBlocks(*F, SplitCounter, &Log);

      Log << "MergeFunction: split_end"
          << " func=" << F->getName() << " blocks_after=" << F->size() << " insts_after=" << countInstructions(*F) << " total_splits=" << SplitCounter << "\n";
      Log.flush();
    }
  }

  const unsigned CandidateCount = static_cast<unsigned>(Candidates.size());
  const unsigned MaxFunctionsPerDispatcher = Cfg.MaxFunctions == 0 ? CandidateCount : std::max(1U, Cfg.MaxFunctions);

  unsigned DispatcherCount = 0;
  unsigned TotalDispatchCaseCount = 0;
  for (unsigned GroupStart = 0; GroupStart < CandidateCount; GroupStart += MaxFunctionsPerDispatcher, ++DispatcherCount) {
    const unsigned GroupEnd = std::min(GroupStart + MaxFunctionsPerDispatcher, CandidateCount);
    ArrayRef<Function *> Group(&Candidates[GroupStart], GroupEnd - GroupStart);

    Log << "MergeFunction: dispatcher_group_begin"
        << " group=" << DispatcherCount << " start=" << GroupStart << " size=" << Group.size() << " max_functions=" << MaxFunctionsPerDispatcher << "\n";
    Log.flush();

    Log << "MergeFunction: build_dispatcher_begin"
        << " group=" << DispatcherCount << "\n";
    Log.flush();

    Function *Merged = buildMergedDispatcher(M, Group, MaxArgs, &Log);

    Log << "MergeFunction: build_dispatcher_end"
        << " group=" << DispatcherCount << " merged_func=" << Merged->getName() << "\n";
    Log.flush();

    Log << "MergeFunction: promote_alloca_begin merged_func=" << Merged->getName() << "\n";
    Log.flush();
    promoteEntryAllocas(*Merged);
    Log << "MergeFunction: promote_alloca_end merged_func=" << Merged->getName() << "\n";
    Log.flush();

    if (Cfg.CanonicalizeDispatcher) {
      Log << "MergeFunction: canonicalize_begin merged_func=" << Merged->getName() << "\n";
      Log.flush();
      canonicalizeMergedDispatcher(*Merged, &Log);
      Log << "MergeFunction: canonicalize_end merged_func=" << Merged->getName() << "\n";
      Log.flush();
    }

    unsigned GroupDispatchCaseCount = 0;
    if (Cfg.FlattenDispatcher) {
      Log << "MergeFunction: flatten_begin merged_func=" << Merged->getName() << "\n";
      Log.flush();

      GroupDispatchCaseCount = flattenDispatcherToInstructionCases(*Merged, &Log);

      Log << "MergeFunction: flatten_end"
          << " merged_func=" << Merged->getName() << " dispatcher_cases=" << GroupDispatchCaseCount << "\n";
      Log.flush();

      if (Cfg.CanonicalizeDispatcher) {
        Log << "MergeFunction: post_flatten_canonicalize_skipped"
            << " merged_func=" << Merged->getName() << " reason=stability\n";
        Log.flush();
      }
    }
    TotalDispatchCaseCount += GroupDispatchCaseCount;

    Log << "MergeFunction: wrapper_rewrite_begin"
        << " group=" << DispatcherCount << " count=" << Group.size() << "\n";
    Log.flush();

    for (unsigned LocalIndex = 0; LocalIndex < Group.size(); ++LocalIndex) {
      Function *Target = Group[LocalIndex];
      rewriteFunctionAsWrapper(*Target, *Merged, LocalIndex, MaxArgs);

      DenseMap<Function *, GlobalValue::LinkageTypes>::iterator LinkIt = OriginalLinkage.find(Target);
      if (LinkIt != OriginalLinkage.end()) {
        Target->setLinkage(LinkIt->second);
      }

      Log << "MergeFunction: wrapper_rewrite_done"
          << " group=" << DispatcherCount << " index=" << (GroupStart + LocalIndex) << " selector=" << LocalIndex << " func=" << Target->getName() << "\n";
      Log.flush();
    }

    Log << "MergeFunction: dispatcher_group_end"
        << " group=" << DispatcherCount << " size=" << Group.size() << " dispatcher_cases=" << GroupDispatchCaseCount << "\n";
    Log.flush();
  }

  Log << "MergeFunction: dispatchers=" << DispatcherCount << " config_path=" << ConfigState.Path << " config_loaded=" << (ConfigState.LoadedFromDisk ? "1" : "0") << " functions_rewritten=" << Candidates.size() << " whitelist_count=" << Whitelist.size() << " blacklist_count=" << Blacklist.size() << " merge_all=" << (MergeAll ? "1" : "0") << " use_annotations=" << (UseAnnotations ? "1" : "0") << " split_before_merge=" << (Cfg.SplitBeforeMerge ? "on" : "off") << " max_functions=" << Cfg.MaxFunctions << " max_functions_effective=" << MaxFunctionsPerDispatcher << " split_count=" << SplitCounter << " deep_canonicalize=" << (Cfg.CanonicalizeDispatcher ? "on" : "off") << " flatten_dispatcher=" << (Cfg.FlattenDispatcher ? "on" : "off") << " shape_dedup_all=" << (Cfg.ShapeDedupAll ? "on" : "off") << " dispatcher_cases=" << TotalDispatchCaseCount << "\n";
  Log.flush();

  return PreservedAnalyses::none();
}

} // namespace ollmerge