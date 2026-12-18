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
These checks do not prove which command identifies the hat.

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

### Next experiment

1. Run the unchanged probe on another real EXE and save results before
   adjusting any signatures. Compare each value to an independent control.
2. Check whether a read-only traversal of the named hat chart can corroborate
   the command using its key, owner, unique finder, treasure kinds and event
   fields. The existing resolver already expects the command, so its successful
   lookup alone would be circular evidence. Exercise related finders and
   unknown commands with radius override disabled. Keep code shared only
   through the existing game module boundaries.
3. Compare proposed decisions against the known profile without publishing
   events or writing radius changes from the experiment. Require independent
   evidence for the manager index and ownership rules. Keep the existing
   two-sample and compare/exchange protections. If evidence is insufficient,
   keep the affected feature on verified profiles.

The probe is an offline research tool. It adds no hooks or polling to the mod.
