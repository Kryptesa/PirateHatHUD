# Pirate Hat HUD editor preview

Run the interactive editor from the repository root in PowerShell.

```powershell
./preview/Run.ps1
```

The first build needs Windows x64, Visual Studio 2022 with Desktop development
with C++, the Windows SDK, bundled CMake 3.28+ and Ninja, and network access.
The separate CMake project downloads pinned, SHA-256 checked sources for
[RmlUi 6.3](https://github.com/mikke89/RmlUi/tree/6.3) and
[FreeType 2.14.1](https://github.com/freetype/freetype/tree/VER-2-14-1).
The preview uses the RmlUi Win32/DX11 backend, Segoe UI, Georgia and Consolas.
The ASI embeds the panel and Gilded + Glass styles at build time. It links the
same RmlUi Core and FreeType versions and draws with its own DX12 adapter.
Live reload, the scene picker and alternate layouts are preview-only.

- Use `./preview/Run.ps1 -NoBuild` or open `build/preview/PirateHatPreview.exe` after the first build.
- Use `./preview/Run.ps1 -BuildOnly` to build and run the headless interaction test.
  The test edits copies of the design files under `build/preview/fixture/`.
- Close the window before rebuilding native code. Keep this branch checked out
  while previewing since the executable reads the source files in this checkout.

## Apply feedback demo

Select an option in **Apply feedback** to play the sequence and automatically
return to the panel. **Replay** repeats it without saving the draft.
**B · Button** is selected by default. Apply slides up as Applied enters from
below and a check draws in two strokes. The panel starts fading after 680 ms.
This option shares its button markup and animation with the in-game editor.
**A · Toast** shows a glass notice with an animated check at the footer.
**C · Banner** places a message
above the scene. **D · Check** draws a check where the button was.

Press **Apply** to save the settings in memory and leave the panel closed
after the selected confirmation. **Open editor** brings it back. Cancel and
the close button skip the confirmation. The comparison controls and styles
in [feedback.rcss](feedback.rcss) are exclusive to the preview.

## Live design

The preview starts with **Gilded** and **Glass** enabled and **Compact** off.
Use the second toolbar to mix these three options. Live reload keeps your selection.
Gilded adds serif headings, decorative corners and gold gradients. Glass blurs
the scene behind the editor. Compact keeps the original text size and fits
the collapsed editor in 672 dp. Click again to disable an option. Original
clears the combination and resets panel placement without changing settings.

The third toolbar contains the earlier designs. Selecting one clears all three
options. Selecting an option while viewing another design restores the original
layout and applies that option.

- **Original** uses the baseline dark and gold editor.
- **Atlas** uses parchment tones, Georgia and a compass that responds to header hover.
- **Lagoon** combines backdrop blur with an animated radar and three compact tabs.
- **Relay** uses segmented sliders and switches to one column at 1152 dp or less.

Edit [looks.rcss](looks.rcss) for design options and [theme.rcss](theme.rcss)
for the base layout, colors, typography and transitions.
Try changing `--gold`, `--gutter` or `--gap` on `body`. Edit [editor.rml](editor.rml)
for labels and structure. Save any of these files to reload after two stable reads,
usually within a quarter of a second. Preserve the control IDs, input types
and the panel width rule so the controller can bind the new document.

The preview keeps the current scene, coordinates, settings, panel position,
Diagnostics state, scroll position and active text edit across reloads.
A missing required element or panel width keeps the previous design on screen.
Other syntax errors can result in partially applied styles. Check
`build/preview/preview.log` for parser warnings.

## Backgrounds

Studio works on a fresh checkout. To enable Daylight and Cavern, supply local
16:9 screenshots before launching. Either parameter is optional.

```powershell
./preview/Run.ps1 -Day 'C:\Screens\day.jpg' -Cavern 'C:\Screens\cave.jpg'
```

The launcher converts source images and the repository icon to TGA for the
DX11 backend. Backgrounds remain local in the ignored `build/preview/` directory
for subsequent runs. Resize the window to check scrolling and fixed actions.

## Interaction and scope

Drag the header or chest, adjust sliders, or commit a text field with Enter
or by leaving the field. Negative Y positions anchor the chest to the bottom.
Test sound plays the repository WAV at the selected volume. Diagnostics shows
a simulated log level and actions for the preview's own log and folder.

Apply stores a snapshot until exit. Cancel and the close button restore it.
Use Open editor to return. Reset loads the preview defaults. The range uses
whole meters. Timers, detection and log level changes are UI examples only.
The preview runs independently of the ASI, game input, live configuration
and DX12 renderer. Check HDR, frame timing and in-game input separately.
