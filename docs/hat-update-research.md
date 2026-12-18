# Pirate King Hat compatibility across game updates

## First experiment, 2026-12-18

The test used Steam EXE 1.0.0.4090, build 27471360, and the Release observer
library from P3b. The only real executable available for this comparison was
4090. The proposed patterns were derived on this same build. A second EXE
is needed to measure whether they survive an update.

### Control with an unknown timestamp

An offline harness copied the PE headers and executable sections into local
non-executable memory. It called the production scanners twice, changing only
`TimeDateStamp` to zero in the second copy. No game files or live memory changed.

| Observation | Original 4090 | Masked 4090 |
| --- | --- | --- |
| Treasure instruction pairs | 1 | 1 |
| Selected descriptor slot and command | RBP+0x200, BF | RBP+0x1F0, C0 |
| Radius chart roots selected | Yes | No |
| Legacy pool selected | No | No |

The masked run reproduces two independent failures. The detector loses the
correct filter even though it finds the hook sites. The radius resolver skips
the chart profile and the older pool signature does not recover the location.
A selected profile alone cannot establish that the live chart is ready.

### Detector

A replay used the saved 2.06.00 hat and related finder samples. For each of
the six fixtures the harness placed the pointer at the expected stack offset
and set the command to the corresponding known value. Only the 3840 payloads
used the original command and layout as captured. All frames were synthetic.

| Fixture | Expected slot | Command | Recognized with timestamp zero |
| --- | --- | --- | --- |
| 3576 | 0x200 | C0 | No |
| 3663 | 0x1F0 | C0 | Yes |
| 3840 | 0x200 | C1 | No |
| 3850 | 0x200 | C1 | No |
| 3999 | 0x200 | BF | No |
| 4090 | 0x200 | BF | No |

All six controls accepted the hat and rejected the related finder. Trying both
slots and all three known commands also found the hat in isolated frames.
That strategy failed when the real slot held a related finder with drop
condition 2 and the alternate slot retained an old hat pointer. Exactly one
candidate passed, and it was stale. The
[regression](../tests/game/treasure_memory_tests.cpp) keeps this case.

The [offline probe](../tools/game-research/probe-hat.py) instead finds the
unique instruction pair and looks up its enclosing function in the PE exception
directory. On 4090 the prologue saves R8 at entry RSP+0x18 and sets RBP to
entry RSP-0x1E8. Their difference gives 0x200. The probe requires matching
reloads before and after the pair. It recognizes one specific prologue shape.
The slot alone cannot identify the command used by the finder.

### Radius

The probe matches six independent instruction contexts, resolves their signed
relative displacements and checks section permissions and alignment. For a
vtable the first entry must point into executable code. Every site must be
unique. The probe does not use a build fingerprint or expected addresses.

| Reference | Candidate RVA | Matches [4090 profile](../src/game/range/scan.cpp) |
| --- | --- | --- |
| Game data slot | 0x70AA948 | Yes |
| Gimmick info slot | 0x70AB198 | Yes |
| Manager vtable | 0x5DBB708 | Yes |
| Resource loader vtable | 0x5D10408 | Yes |
| Chart vtable | 0x5F0C2C8 | Yes |
| Finder vtable | 0x5F4E150 | Yes |

## Finder command experiment on 4090

The command identifies the shared finder type. Other finders can use the same
command. The observer still needs the hat's condition, category, equipment
requirement, enter and exit events and drop condition. The radius resolver
also checks the named chart, ownership, finder identity and treasure kinds.

### Two checks without the game version

1. Starting at the unique finder vtable installation, the probe identifies the
   enclosing constructor via the PE exception directory. On 4090 the constructor
   at RVA `0x266FF30` puts a byte in a local variable and passes its address to
   the base initializer at `0x2676380`. The probe checks the matching local
   offsets, the direct call target and the initializer's register saves and
   byte copy to the descriptor field at `+0x4C`. The immediate byte is `0xBF`.
2. The factory at `0x2670490` dispatches on an unsigned byte. The probe resolves
   its RVAs from the dispatch instructions. It groups cases by address and
   preserves each original table index. A unique case must call the same
   constructor. Its index on 4090 is `0xBF`. A disagreement returns no command.

Neither check uses the EXE fingerprint, a list of known commands, the two
chart roots or the radius setting. Both checks depend on correctly locating
the finder constructor. These are narrow instruction patterns, not a proof
of data flow across arbitrary compiler changes.

A separate one-time comparison followed direct calls in all 215 factory
cases. In 211 cases the constructor passed a recognizable byte argument to
the same base initializer. All 211 values matched their table indices. The
other four cases were inconclusive. The old commands `0xC0` and `0xC1` still
exist on this build and select other constructors. Trying a list of past
commands would weaken the filter.

### Controls

A private copy-on-write mapping of the installed file allowed changes to
the test input without changing the game on disk. Both timestamp and image
size were zeroed in this mapping. The unmodified command was recovered as
`0xBF`. The following changes were tested separately for `0xC0`, `0xC1`
and `0x42`.

| Change | Result for each replacement |
| --- | --- |
| Change only the constructor byte | Rejected |
| Swap only the two dispatch entries | Rejected |
| Change the byte and swap the matching entries | Recovered the new value |

Synthetic PE tests cover a missing chart lookup, duplicate sites, aliasing,
mismatched commands and an incorrect destination field. C++ replays pass
the hypothetical `0x42` to the existing detector and chart reader. The old
profile rejects it and the matching profile accepts it. The detector still
rejects the related finder and the chart lookup performs no writes.

### Remaining evidence

1. Run the unchanged probe on a second real EXE before adjusting patterns.
   All renumbering experiments so far used the 4090 code shape.
2. Compare the result with an independently identified live hat descriptor
   while the radius override is disabled. A successful lookup that already
   filters on the candidate command is circular evidence. Include equipment
   changes and unrelated finder events.
3. Compare proposed decisions against a trusted profile without publishing
   events or writing radius changes. Verify the manager index, treasure kinds
   and ownership rules separately. Keep the existing two-sample and
   compare/exchange protections. Keep unproven paths on verified profiles.

The probe is an offline research tool. It adds no hooks or polling to the mod.
