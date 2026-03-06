# Technical Design

This file describes exactly how the plugin works.

Focus is on real call path in source code.

## 1. Plugin entry path

Main entry function:

- `llvmGetPassPluginInfo`
- file `src/OLLMERGEPlugin.cpp`

Registration path:

1. `llvmGetPassPluginInfo` calls `registerOLLMERGEPasses`
2. `registerOLLMERGEPasses` wires two callbacks into `PassBuilder`
3. callback creates pass object by name `merge` through `PassFactory`
4. callback inserts `ObfuscationPassWrapper` into `ModulePassManager`

Related files:

- `src/OLLMERGEPlugin.cpp`
- `src/Core/PassFactory.cpp`
- `include/OLLMERGE/Core/ObfuscationPassWrapper.h`
- `include/OLLMERGE/Core/PassRegistry.h`

Graph of registration flow:

```mermaid
flowchart TD
  A[clang or opt loads libOLLMERGE.so] --> B[llvmGetPassPluginInfo]
  B --> C[registerOLLMERGEPasses]
  C --> D[registerPipelineEarlySimplificationEPCallback]
  C --> E[registerPipelineParsingCallback merge]
  D --> F[addMergePass]
  E --> F
  F --> G[PassFactory createPass merge]
  G --> H[ObfuscationPassWrapper]
  H --> I[ModulePassManager addPass]
```

## 2. Config load path

Load API:

- `getPluginOptionsState`
- file `src/passes/MergeFunction/MergeFunctionOptions.cpp`

Internal load path:

1. `getPluginOptionsState` holds static state
2. static state is created by `loadPluginOptions`
3. `loadPluginOptions` resolves config path by `getConfigPathNextToSharedObject`
4. YAML is mapped into `PluginOptions` and `MergeOptions`
5. on read or parse error plugin keeps defaults and writes warning message into state

Config path behavior:

- default path is next to plugin shared object
- Linux runtime file is typically `build/linux/config.yaml`
- Android runtime file is typically `build/android/config.yaml`

Important detail:

- config state is static per process
- each clang process reads config once

## 3. Main pass execution

Main function:

- `MergeFunction::run`
- file `src/passes/MergeFunction/MergeFunction.cpp`

High level steps:

1. read config state
2. parse whitelist and blacklist
3. collect annotations from module
4. scan module functions and build candidate list
5. optional split before merge
6. bucket candidates by signature shape, then shard each bucket by `max_functions`
7. build one dispatcher per shard
8. optional canonicalize merged dispatcher
9. optional flatten merged dispatcher
10. rewrite source functions into wrappers
11. emit summary log line

Main call chain graph:

```mermaid
flowchart TD
  A[MergeFunction run] --> B[getPluginOptionsState]
  A --> C[collectAnnotations]
  A --> D[scan each function]
  D --> D1[isUnsupportedFunction]
  D --> D2[shouldProcessFunction]
  D --> D3[hasSupportedSignature]
  A --> E[optional explodeToOneInstructionBlocks]
  A --> F[for each group buildMergedDispatcher]
  F --> F1[rewriteInternalCallsToDispatcher]
  A --> G[promoteEntryAllocas]
  A --> H[optional canonicalizeMergedDispatcher]
  A --> I[optional flattenDispatcherToInstructionCases]
  I --> I1[rewriteBlockToDispatcher]
  I --> I2[rewriteGroupedUncondBlockToDispatcher]
  I --> I3[rewriteGroupedInstructionBlockToDispatcher]
  A --> J[rewriteFunctionAsWrapper]
```

## 4. Candidate selection details

Selection utilities live in:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`

Key functions:

- `isUnsupportedFunction`
- `shouldProcessFunction`
- `hasSupportedSignature`
- `collectAnnotations`

Selection precedence in code:

1. reject when function name is in blacklist
2. when whitelist is not empty, accept only whitelist names
3. else accept annotation token `mergefunction` if enabled
4. else accept by `all_functions`

Extra safety filters:

1. vararg uses fixed simple-safety mode
2. only vararg subset is allowed: no vararg runtime intrinsics and no extra variadic callsite arguments
3. reject EH related instructions and EH pads
4. reject token return
5. reject musttail call
6. indirect/function-pointer escapes are supported via wrapper fallback policy
7. reject unsupported signature type

Signature support model:

- sized first class argument and return types
- includes integer, pointer, floating, vector, array, struct by value
- excludes token, metadata, label, x86_amx and non-sized types
- void return

## 5. Pre merge split stage

Function:

- `explodeToOneInstructionBlocks`
- file `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Behavior:

1. iterate blocks repeatedly
2. find second payload instruction by `findSecondSplitCandidate`
3. split block at that instruction
4. continue until no progress

Goal:

- increase block granularity before merge

## 6. Dispatcher build stage

Function:

- `buildMergedDispatcher`
- file `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Dispatcher ABI:

1. argument 0 is selector `i32`
2. argument 1 is return slot pointer `i8*` (can be null for void callers)
3. next arguments are argument slot pointers `i8*`
4. return type is `void`

Core structure:

1. create blocks `entry`, `invalid`, `ret`
2. `entry` has switch on selector
3. each selected source function maps to one switch case
4. function body is cloned into merged function
5. returns are normalized into one `ret` block and non-void returns store into return slot
6. invalid selector path calls trap intrinsic
7. dispatcher symbol name is `__ollmerge_merged_<group-index>`

Return normalization helper:

- `remapAndFixReturns`
- file `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

## 7. Internal call rewrite

Function:

- `rewriteInternalCallsToDispatcher`
- file `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Behavior:

1. build map from original function pointer to selector index
2. scan call instructions inside merged function
3. when callee is inside same merge group, replace direct call with recursive dispatcher call
4. materialize argument slots, call dispatcher recursively, then load return from return slot
5. when possible, reuse already-loaded slot pointers to reduce temporary allocas/stores

This avoids wrapper to wrapper hop inside merged body.

## 8. Wrapper rewrite stage

Function:

- `rewriteFunctionAsWrapper`
- file `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Behavior:

1. delete original function body
2. build tiny wrapper body
3. wrapper stores args into stack slots and passes slot pointers into dispatcher ABI
4. wrapper calls merged dispatcher with selector id
5. wrapper loads return from return slot and returns

## 9. Slot based ABI model

Functions:

- `createEntryAlloca`
- `storeValueToI8Slot`
- `loadValueFromI8Slot`
- file `src/passes/MergeFunction/MergeFunctionUtils.cpp`

Mapping:

1. wrappers and rewritten internal calls allocate per-argument typed slots
2. arguments are stored into slots and passed as `i8*`
3. dispatcher case loads typed values from each slot before executing cloned body
4. non-void return values are stored into return slot
5. caller wrapper/internal call loads typed return value from return slot

## 10. Flatten stage

Entry function:

- `flattenDispatcherToInstructionCases`
- file `src/passes/MergeFunction/MergeFunctionFlatten.cpp`

Major steps:

1. hoist static allocas to entry
2. demote all PHI nodes
3. demote cross block register values
4. split blocks toward single payload
5. assign state id for each case block
6. build dispatch switch on state slot
7. rewrite case terminators into state store plus jump to dispatch
8. remove dead duplicate blocks
9. run final split pass for dispatch targets
10. emit `flatten_dedup_stats`

Default dispatch behavior:

- default case calls trap intrinsic and ends unreachable

State machine shape:

```text
dispatch:
  load state
  switch state -> case blocks

case block:
  payload
  state = next
  br dispatch
```

## 11. Dedup path in flatten

Dedup helpers:

- `isSafePayloadForShapeDedup`
- `buildBlockShapeKey`
- `buildUncondBlockDedupKey`
- `canRewriteGroupedInstructionBlock`
- `rewriteGroupedInstructionBlockToDispatcher`
- `rewriteGroupedUncondBlockToDispatcher`

Files:

- `src/passes/MergeFunction/MergeFunctionFlattenDedup.cpp`
- `src/passes/MergeFunction/MergeFunctionFlattenRewrite.cpp`

Dedup flow:

1. build representative groups by structural keys
2. run safety checks for payload and operand portability
3. if safe, retarget dispatch cases to grouped route blocks
4. grouped route selects local state and then writes next global state

Safety first rules include:

1. do not merge unsupported instruction kinds
2. do not merge when payload value escapes block in unsafe way
3. keep exact operands for critical positions
4. keep type exact per operand index

If safety fails, plugin keeps original non grouped rewrite.

## 12. Canonicalization stage

Function:

- `canonicalizeMergedDispatcher`
- file `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Current behavior:

1. run EarlyCSE pass
2. InstCombine is fixed to `skipped` for stability

## 13. Log checkpoints

Primary logs come from:

- `src/Core/Log.cpp`
- output file default `OLLMERGE.log`

Key records in one compile:

1. plugin registration records
2. candidate selection records
3. split counters
4. dispatcher group lifecycle
5. flatten and dedup counters
6. final summary line with all important config values

Most useful lines:

- `MergeFunction: candidate_scan_done`
- `MergeFunction: skip_metrics_summary`
- `MergeFunction: skip_metrics_detail ...`
- `MergeFunction: skipped reason=...`
- `MergeFunction: internal_call_rewrite_done`
- `MergeFunction: slot_abi_group_metrics ...`
- `MergeFunction: slot_abi_total_metrics ...`
- `MergeFunction: flatten_dedup_stats ...`
- `MergeFunction: dispatchers=...`

## 14. Source map by responsibility

Plugin bootstrap:

- `src/OLLMERGEPlugin.cpp`

Config:

- `src/passes/MergeFunction/MergeFunctionOptions.cpp`

Selection and ABI pack:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`

Dispatcher build and wrappers:

- `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Flatten orchestration:

- `src/passes/MergeFunction/MergeFunctionFlatten.cpp`

Flatten utility and state helpers:

- `src/passes/MergeFunction/MergeFunctionFlattenUtils.cpp`

Dedup safety and keys:

- `src/passes/MergeFunction/MergeFunctionFlattenDedup.cpp`

Dedup rewrite machinery:

- `src/passes/MergeFunction/MergeFunctionFlattenRewrite.cpp`

## 15. Binary level integration

Recommended compile flags for obfuscated path:

- `-O0`
- `-fpass-plugin=.../libOLLMERGE.so`
- `-fbasic-block-sections=all`
- `-ffunction-sections -fdata-sections`

Recommended link flags:

- `-fuse-ld=lld`
- `-Wl,--gc-sections`
- `-Wl,--shuffle-sections=.text*=0`

LLD relocation fixup keeps jumps and calls correct after section reorder.

## 16. Debug workflow

1. check active config in `build/linux/config.yaml`
2. run case through `scripts/test.sh`
3. inspect case plugin log `test/linux/out/<case>/<case>.ollmerge.log`
4. inspect `flatten_dedup_stats` counters
5. inspect generated IR `test/linux/out/<case>/<case>.obf.ll`
