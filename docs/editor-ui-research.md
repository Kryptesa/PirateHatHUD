# PirateHatHUD settings editor UI options

Reviewed 2026-12-18 against `codex/settings-editor` at `40524b6`. The two
ImGui checks below used the local MSVC toolchain. Other findings come from
source and documentation review. No candidate was linked into the game.

## Decision

Keep the current renderer for 1.3.0. The best experiment for custom game
styling is **RmlUi**. For an existing set of polished widgets, compare
**ImKit** and **ImFluent** visually first. Both require integration work
with our pinned Dear ImGui. **NoesisGUI** is worth a look for a larger,
designer-authored game menu with an SDK budget.

| What we want | First thing to try | What it would change |
| --- | --- | --- |
| Consistent spacing while keeping the current look | A vertical stack of measured rows in the existing panel | Only the layout code |
| Familiar modern controls | [ImFluent gallery](https://github.com/lukaasm/ImFluent#imfluent) or [ImKit themes](https://github.com/AokiMotohide/imgui-modern-kit#see-it-move) | Widgets and possibly the pinned ImGui build |
| Editable styles and responsive layouts | [RmlUi game menu and controls](https://github.com/mikke89/RmlUi#gallery) | Markup, styling, events and a graphics adapter |
| Designer-authored states and transitions | [NoesisGUI samples](https://www.noesisengine.com/developers/samples.php) | XAML assets and a native SDK |
| Animated treasure indicator | [Rive game UI](https://rive.app/game-ui) | Asset pipeline and a vector renderer |

### Constraints from the editor branch

Inspect the files with `git show 40524b6:<path>`. The release branch has a
different renderer.

- `CMakeLists.txt` pins Dear ImGui v1.92.9b with
  `IMGUI_DISABLE_OBSOLETE_FUNCTIONS`. The ASI owns the ImGui context.
- `src/render/editor_panel.cpp` uses manually positioned rows and custom
  draw-list geometry. A new palette alone would leave the slider diamonds,
  numeric fields and section spacing as they are.
- `src/render/editor_input.cpp` captures input on the game's existing window.
  `src/render/editor.cpp` exchanges drafts and actions with the app. Preserve
  those ownership rules and the ability to cancel an edit.
- `src/render/dx12_renderer.cpp`, `include/render/icon_draw_data.hpp` and
  `docs/architecture.md` describe the render constraints. The current path
  converts editor colors for HDR10 and scRGB, tracks resources by GPU fence
  and rejects foreign texture handles and callbacks. An offscreen UI texture
  needs an explicit composition path. A thumbnail gallery would also need
  managed descriptors and resource lifetimes.

## ImGui extensions

### ImKit

The [MIT-licensed C++20 kit](https://github.com/AokiMotohide/imgui-modern-kit)
has themed controls, transitions and per-component overrides. Compare its
[theme animation](https://github.com/AokiMotohide/imgui-modern-kit/blob/v4.2.0/docs/images/v4-themes.gif)
and [studio](https://github.com/AokiMotohide/imgui-modern-kit/blob/v4.2.0/docs/images/v4-studio.gif).
The host can keep its own renderer. Applying the kit would mean replacing or
restyling our hand-drawn controls.

**Local check.** MSVC `/Zs` rejected all six sampled translation units from
[v4.2.0](https://github.com/AokiMotohide/imgui-modern-kit/releases/tag/v4.2.0)
at the same [version check](https://github.com/AokiMotohide/imgui-modern-kit/blob/v4.2.0/include/imkit/version.h).
Widgets, components, range slider, theme and two internal helpers require
the pinned 1.93.0 WIP docking revision. Even the older
[v2.2.0 header](https://github.com/AokiMotohide/imgui-modern-kit/blob/v2.2.0/include/imkit/version.h)
expects docking in its standard 1.92.9b configuration. Our headers provide
version number 19291 without `IMGUI_HAS_DOCK`. Keep that guard intact.

### ImFluent

[ImFluent](https://github.com/lukaasm/ImFluent) is an MIT-licensed static
library with Fluent 2 styling. Its [API](https://github.com/lukaasm/ImFluent/blob/d1faa09e980ef795276263267baa23c7d6aeb3d4/src/imfluent.h)
includes an expander, number box, toggle and [slider](https://github.com/lukaasm/ImFluent/blob/main/screenshots/slider_dark.png).
These map closely to Diagnostics, X/Y, Preview and Volume. Skip the optional
desktop wallpaper backdrop in a game overlay.

**Local check.** MSVC reported 16 errors in the
[core implementation](https://github.com/lukaasm/ImFluent/blob/d1faa09e980ef795276263267baa23c7d6aeb3d4/src/imfluent.cpp)
and its headers with our ImGui define. Examples include legacy `PushFont`
and `AddRect` calls. An isolated retry allowing obsolete APIs still produced
four errors at lines 1281 and 1286. The referenced item flags are conditional
on `IMGUI_ENABLE_TEST_ENGINE` in
[our ImGui version](https://github.com/ocornut/imgui/blob/v1.92.9b/imgui_internal.h).
This is a compatibility finding for that revision. Avoid changing the mod's
global build flags just to make the sample compile.

Both checks used `cl /Zs /std:c++latest /EHsc /utf-8 /MT /O2 /DNDEBUG`
with the project's Dear ImGui headers, `WIN32_LEAN_AND_MEAN`, `NOMINMAX`
and `IMGUI_DISABLE_OBSOLETE_FUNCTIONS` unless noted. They checked syntax
and types only. They did not measure performance or package size.

### Smaller alternatives

- [Yoga](https://www.yogalayout.dev/docs/about-yoga) computes Flexbox
  rectangles. It is [MIT-licensed C++20](https://github.com/react/yoga).
  We could feed those positions to our current drawing code. Input,
  appearance and animation would stay with us. A simple vertical layout
  should suffice while the editor is one column.
- [ImRAD](https://github.com/tpecholt/imrad) provides visual layout editing
  and generates ImGui C++. The author explicitly excludes generated code
  and `imrad.h` from the tool's GPL terms. Useful for mockups, with a
  custom widget still needed for the diamond sliders.

## RmlUi

**Best experiment for the current art direction.** The
[MIT-licensed library](https://github.com/mikke89/RmlUi) supports Flexbox,
media queries, transitions and markup with CSS-like styling. Its
[6.3 samples](https://github.com/mikke89/RmlUi/blob/6.3/readme.md#gallery)
show both game menus and forms. We would own the theme. The standard
[integration](https://mikke89.github.io/RmlUiDoc/pages/cpp_manual/integrating.html)
uses FreeType. A release could embed RML and styles in resources and
[load the document from memory](https://github.com/mikke89/RmlUi/blob/6.3/Include/RmlUi/Core/Context.h).

For development, a file-change notification could trigger
[`ReloadStyleSheet()`](https://github.com/mikke89/RmlUi/blob/6.3/Include/RmlUi/Core/ElementDocument.h#L57-L60)
on the UI thread. This covers external stylesheets and style blocks. Changes
to the document structure require a separate reload and state restoration.

The [6.3 DX12 sample](https://github.com/mikke89/RmlUi/blob/6.3/Backends/RmlUi_Renderer_DX12.cpp#L4286-L4355)
creates its own command queue and swap chain. Our ASI would need a small
[render interface](https://mikke89.github.io/RmlUiDoc/pages/cpp_manual/interfaces/render.html)
for the existing frame, including scissoring, texture uploads and premultiplied
alpha. Validate colors against our SDR and HDR paths before adding effects.

## NoesisGUI

**Best fit for a custom game menu if a paid SDK is acceptable.** Compare the
[Start Menu, Gallery and Menu3D samples](https://www.noesisengine.com/developers/samples.php).
XAML visual states can give the same button distinct hover, pressed and disabled
appearances. The samples show how to design a theme. We would still author ours.

The [C++ integration guide](https://www.noesisengine.com/docs/Gui.Core.SDKGuide.html)
describes forwarding input, rendering offscreen passes, binding the target and
restoring graphics state. The [D3D12 backend](https://www.noesisengine.com/docs/Gui.Core.Changelog.html)
accepts a command list and completed fence value. This fits the renderer's existing
frame tracking. Budget for native SDK libraries, XAML and font assets.
[Indie pricing](https://www.noesisengine.com/licensing.php) starts at €195 per
qualifying project. Confirm that the ASI is the licensed project and that its
packaging meets the [embedded object code terms](https://www.noesisengine.com/legal/eula.php).

## Ultralight

**Choose for a web design workflow.** See the [HTML/CSS HUD example](https://ultralig.ht/)
and [SDK demos](https://ultralig.ht/docs/2.0/trying-the-samples). The
[2.0 SDK](https://ultralig.ht/download) was in beta at review time. Its
[game integration guide](https://ultralig.ht/docs/2.0/integrating-into-a-game-engine)
describes integrating an offscreen view. A [D3D12 reference driver](https://ultralig.ht/docs/2.0/gpu-renderer-overview)
is available to adapt. Composite the view texture using its
UV bounds and premultiplied alpha, or upload changed CPU pixels for a static panel.

The main risk is unloading the mod while the game keeps running. Ultralight
[expects one renderer for the program lifetime](https://ultralig.ht/docs/2.0/creating-the-renderer).
Also account for [runtime DLLs, ICU data and web assets](https://ultralig.ht/docs/2.0/shipping-your-app).
The [Free SDK](https://ultralig.ht/pricing) has funding and turnover limits and
caps UI rendering at 60 FPS. Verify [distribution rights](https://ultralig.ht/terms)
for the mod before bundling the runtime.

## Slint

**Best for ready-made desktop controls.** Try the [Fluent gallery](https://slint.dev/demo-gallery-fluent)
and [Cosmic gallery](https://docs.slint.dev/latest/demos/gallery/?style=cosmic).
[Material and Cupertino](https://docs.slint.dev/latest/docs/slint/reference/std-widgets/style/)
are also available. The [C++ platform API](https://github.com/slint-ui/slint/blob/master/api/cpp/include/slint-platform.h)
supports a custom window adapter. One feasible route is to forward input, render
the panel into CPU memory and upload changed regions to a D3D12 texture. The
RGB8 and RGB565 buffer overloads lack per-pixel alpha, complicating transparent
corners and shadows. I found no equivalent native D3D12 command-list example.

[Prebuilt C++ packages](https://docs.slint.dev/latest/docs/cpp/cmake/) avoid
installing Rust. Source builds require Rust and Cargo. Check whether the ASI
qualifies as a desktop application under the [royalty-free license](https://slint.dev/agreements/slint-royalty-free-license.pdf).
It requires attribution via the specified widget or a visible public webpage badge.

## Qt Quick

**Strong rendering support, substantial deployment work for one panel.** Compare
the [FluentWinUI3 and Material examples](https://doc.qt.io/qt-6/qtquickcontrols-styles.html).
With [QQuickRenderControl](https://doc.qt.io/qt-6/qquickrendercontrol.html),
the QML scene needs no second on-screen window. Qt can adopt the
[D3D12 device](https://doc.qt.io/qt-6/qquickgraphicsdevice.html) and render to
[a D3D12 texture since Qt 6.6](https://doc.qt.io/qt-6/qquickrendertarget.html).
We would still need to coordinate Qt events, GPU submissions and fences with
the host. Factor in [Qt DLLs, plugins and QML modules](https://doc.qt.io/qt-6/windows-deployment.html).
[Quick Controls](https://doc.qt.io/qt-6/qtquickcontrols-index.html) offers
LGPLv3, GPLv2 or commercial licensing. Check every shipped module and its
[redistribution obligations](https://doc.qt.io/qt-6/licensing.html).

## Coherent Gameface

The [HTML and JavaScript workflow](https://coherent-labs.com/products/coherent-gameface/)
is attractive for a team building many screens. Its
[DX12 sample](https://docs.coherent-labs.com/cpp-gameface/integration/renderingbackends/dx12backend/)
records into a supplied command list and requires notification of completed
fences. That is a promising fit for the rendering model. The
[Windows setup](https://docs.coherent-labs.com/cpp-gameface/integration/setup_guide_native/)
lists multiple runtime DLLs including V8. The vendor
[licenses per project](https://coherent-labs.com/frequently-asked-questions/).
Check redistribution terms for an independent mod before evaluating the SDK.

## Rive

The [MIT C++ runtime](https://github.com/rive-app/rive-runtime) loads
`.riv` assets, advances state machines and supports D3D12. Its
[interactive HUD examples](https://rive.app/game-ui) make it interesting
for an animated indicator. It would add an asset workflow and a rendering
dependency for a panel primarily made of numeric inputs. The
[authoring plans](https://rive.app/pricing) distinguish free exports with
a splash screen from paid options. Check the actual export route before shipping.

## A small evaluation before any migration

1. Reproduce the X/Y stepper, Volume slider and Diagnostics disclosure in
   an isolated RmlUi sample. Keep the existing theme, keyboard editing and
   150 ms motion. Add one row and verify that lower sections move automatically.
2. Change spacing and colors in an external style sheet while the sample
   runs. Preserve pending edits, scroll position and keyboard focus.
3. If the workflow is useful, test a host-owned D3D12 frame on WARP at 720p,
   1440p and 4K. Check HDR10 and scRGB on hardware. Include resize,
   cancellation, input release and shutdown while GPU work is pending.
4. Compare frame times with the editor closed and open, stalls on first
   open, package size, additional DLLs and the work to add another control.
   Keep the current version until the experiment demonstrates a clear benefit.
