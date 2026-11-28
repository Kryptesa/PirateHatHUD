# PirateHatHUD Constitution

## Core Principles

### I. Enforce Module Boundaries

Changes MUST follow the dependency matrix in [docs/architecture.md](../../docs/architecture.md).
The DLL entry point starts the worker, and application composition wires modules and owns their
lifetimes. Game observers MUST remain independent of mod configuration and rendering. Feature
policy consumes observer state values and produces HUD state. Rendering consumes HUD state and
MUST remain independent of game observation and game memory. An intentional boundary change MUST
update the architecture documentation and enforcement together. A failing check alone cannot
justify weakening enforcement.

### II. Keep Observation and Presentation on Their Owning Threads

Game hook callbacks MUST only capture data. Observer polling, event publication, and subscription
management MUST run on the owner thread. Application composition MUST poll the relevant sources
and apply feature policy before publishing one coherent HUD snapshot. These rules keep game
callback execution independent of subscriber work and give the renderer a consistent state.

### III. Validate Game Compatibility and Protect Resource Lifetimes

Game-specific discovery MUST validate signatures, object identity, and memory reads where used.
Missing, ambiguous, or invalid observations MUST remain unknown and follow the documented
fallback for that state. Startup and stop paths MUST handle partial initialization. Once hook
activation has been attempted, exposed hook code MUST remain alive until process exit, and the
DLL and any resources that cannot safely be released MUST be retained as documented. Compatibility
claims MUST identify the game builds and scenarios covered by the available evidence.

### IV. Verify Changes at the Appropriate Boundary

Changes to project code, tests, build configuration, or architecture checker rules MUST run
`architecture-check` and CTest before completion. Reports MUST identify checks that could not
run and behavior that still needs in-game verification. Scanner test changes MUST cover missing,
unique, ambiguous, and malformed patterns as applicable. Overlay verification in game MUST cover
`force_show=1`, the toggle and unload hotkeys, and normal treasure detection. Record the game
version, graphics settings, and relevant logs for those checks.

### V. Keep Releases Reproducible

Feature and fix commits MUST precede the focused release commit. The mod version MUST agree
across `CMakeLists.txt`, `README.md`, `CHANGELOG.md`, and `release_notes.md`. Generated package
metadata MUST derive its version from CMake. The release commit MUST use the exact English
subject `Release X.Y.Z` and document changes, validation, and compatibility as defined in
[AGENTS.md](../../AGENTS.md). Create the annotated `vX.Y.Z` tag on that commit, build the draft
with the **Prepare release** workflow, and review its notes and installable ZIP before manual
publication. Preserve bundled notices and licenses when changing distribution.

## Platform and Project Constraints

- The supported target is a Windows x64 C++23 ASI mod for Crimson Desert with a DirectX 12 HUD.
  Use the Visual Studio 2022 C++ toolchain, a Windows SDK, and CMake 3.28 or later.
- Project headers MUST live under `include/` and implementations under `src/`, with matching
  module directories. Public observer headers stay directly under `include/game/`. Build
  artifacts and fetched dependencies belong under `build/`.
- Tests follow the production module boundaries and use the repository's CTest registration.
  C++ tests use standalone executables with `CHECK` assertions.
- Changes to configuration or installation MUST update the corresponding user documentation.

## Development and Review Workflow

- Consult the architecture before adding a module, moving files, or changing dependencies.
  Follow the coding and formatting conventions in AGENTS.md and use `cmake/Format.cmake` for
  C++ formatting.
- Use the documented build and validation commands. In a sandbox, prefer `./cmake/Build.ps1`.
  Discussion, planning, read-only investigation, and documentation-only changes are exempt from
  the automated checks unless the user requests them.
- Keep commits focused. Pull requests MUST explain behavior changes and validation, link relevant
  issues, and include screenshots for HUD changes.
- Follow the candidate testing, packaging, and publication steps in
  [docs/releases.md](../../docs/releases.md). Report actual results and outstanding game checks.

## Governance

This constitution governs Spec Kit specifications, plans, tasks, and reviews. AGENTS.md,
the architecture guide, and the release guide provide the operational details. Keep those
documents and any affected enforcement aligned when changing a requirement.

An amendment MUST document the reason, the affected principles and work, and any transition
needed for existing work. It takes effect when approved through repository review. Use a major
version for incompatible governance changes or removed principles, a minor version for new
principles or materially expanded requirements, and a patch version for wording or other
non-semantic corrections. Preserve the ratification date and update the amendment date.

Plans MUST check applicable principles before implementation. Pull request reviews MUST check
the change against those principles and inspect the reported validation. Resolve any violation
before accepting the change or amend the governing rule through the same review process.

**Version**: 1.0.0 | **Ratified**: 2026-11-28 | **Last Amended**: 2026-11-28
