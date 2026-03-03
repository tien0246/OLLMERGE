# Configuration Guide

Plugin reads config from a fixed path next to the plugin `.so`.

- Linux plugin path: `build/linux/config.yaml`
- Android plugin path: `build/android/config.yaml`

`scripts/test.sh` copies each Linux case config into `build/linux/config.yaml` before compile.
`scripts/test_android.sh` uses `build/android/config.yaml` from the Android plugin output.

## Full config format

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

## Field details with examples

### `merge.enabled`

Type: bool

Default: true

Meaning:

- true: pass runs normal flow
- false: pass exits with no transform

Example disable merge:

```yaml
merge:
  enabled: false
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.all_functions`

Type: bool

Default: true

Meaning:

- only used when whitelist is empty
- true: pick every eligible function
- false: do not auto pick all functions

Example annotation only mode:

```yaml
merge:
  enabled: true
  all_functions: false
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.use_annotations`

Type: bool

Default: true

Meaning:

- only used when whitelist is empty
- true: function with annotation token `mergefunction` can be selected
- false: annotation is ignored

Example ignore annotations:

```yaml
merge:
  enabled: true
  all_functions: false
  use_annotations: false
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.whitelist`

Type: list of string

Default: empty list

Meaning:

- when not empty, only names in this list are candidates
- whitelist has higher priority than all_functions and use_annotations
- blacklist still wins over whitelist

Example whitelist only:

```yaml
merge:
  enabled: true
  all_functions: false
  use_annotations: false
  whitelist:
    - add
    - sub
    - main
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.blacklist`

Type: list of string

Default: empty list

Meaning:

- function in blacklist is always rejected
- blacklist has top priority in selection

Example blacklist override:

```yaml
merge:
  enabled: true
  all_functions: false
  use_annotations: false
  whitelist:
    - add
    - sub
    - helper
  blacklist:
    - helper
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.min_functions`

Type: unsigned integer

Default: 2

Meaning:

- minimum selected candidate count to trigger merge
- if selected count is less than this value, merge is skipped

Example require at least four functions:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 4
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.max_functions`

Type: unsigned integer

Default: 0

Meaning:

- maximum functions per dispatcher
- value 0 means no limit
- value greater than zero will split candidates into multiple dispatcher groups

Example group by three:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 3
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.split_before_merge`

Type: bool

Default: true

Meaning:

- true: split selected function blocks before merge
- false: keep original block shape before merge

Example split off for debug:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: false
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.canonicalize_dispatcher`

Type: bool

Default: true

Meaning:

- true: run lightweight canonicalization on merged dispatcher
- false: skip that stage

Example canonicalize off:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: false
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.canonicalize_instcombine_max_insts`

Type: integer

Default: -1

Meaning:

- value `< 0`: skip InstCombine
- value `= 0`: run InstCombine with no instruction-count limit
- value `> 0`: run InstCombine only when dispatcher instruction count is less than or equal to this limit

Example set bounded InstCombine:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: 4000
  flatten_dispatcher: true
  shape_dedup_all: true
```

### `merge.flatten_dispatcher`

Type: bool

Default: true

Meaning:

- true: flatten merged dispatcher into state style switch cases
- false: keep dispatcher without flatten stage

Example flatten off:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: false
  shape_dedup_all: true
```

### `merge.shape_dedup_all`

Type: bool

Default in parser: false

Project default file currently sets true.

Meaning:

- true: enable strict grouped shape dedup in flatten stage
- false: disable grouped shape dedup

Example dedup off:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: false
```

## Selection flow as pseudo code

```text
for each function in module
  if function name is in blacklist
    reject
    continue

  if whitelist is not empty
    if function name is in whitelist
      pick
    else
      reject
    continue

  if use_annotations is true and function has mergefunction annotation
    pick
    continue

  if all_functions is true
    pick
  else
    reject
```

After selection, plugin still applies extra safety gates.

- unsupported function check
- signature support check
- min_functions threshold check

## Practical profiles

### Profile A full merge

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### Profile B whitelist only

```yaml
merge:
  enabled: true
  all_functions: false
  use_annotations: false
  whitelist:
    - add
    - sub
    - main
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### Profile C annotation only

```yaml
merge:
  enabled: true
  all_functions: false
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: true
```

### Profile D conservative

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: true
  shape_dedup_all: false
```

### Profile E debug readability

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: false
  canonicalize_dispatcher: false
  canonicalize_instcombine_max_insts: -1
  flatten_dispatcher: false
  shape_dedup_all: false
```

## Quick check list

1. confirm active file is `build/linux/config.yaml` or `build/android/config.yaml`
2. read plugin log line with `config_path` and `config_loaded`:
3. for test runs: `test/linux/out/<case>/<case>.ollmerge.log` or `test/android/out/<case>/<case>.ollmerge.log`
4. otherwise default file: `OLLMERGE.log`
5. read `candidate_scan_done`
6. read skip line when candidate count is not enough
7. read summary line `dispatchers=`
8. read `flatten_dedup_stats` when dedup behavior is under review
