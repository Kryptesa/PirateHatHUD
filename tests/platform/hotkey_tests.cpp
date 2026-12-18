#include "platform/hotkeys.hpp"
#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)
int main() {
  phi::HotkeyPress toggle;
  phi::HotkeyPress unload;
  constexpr phi::HotkeyBinding f9{0x78}, f10{0x79};
  constexpr auto held = static_cast<std::int16_t>(-32768);
  CHECK(!toggle.sample(f9, 0));
  CHECK(!toggle.sample(f9, 1));   // Stale low bit without a held key is ignored.
  CHECK(toggle.sample(f9, held)); // Works when another caller consumed the low bit.
  for (int i = 0; i < 100; ++i) {
    CHECK(!toggle.sample(f9, held)); // Holding never repeats.
  }

  CHECK(unload.sample(f10, held)); // Independent action state.
  CHECK(!unload.sample(f10, held));
  CHECK(!toggle.sample(f9, 0));
  CHECK(toggle.sample(f9, static_cast<std::int16_t>(-32767))); // Both bits set.
  CHECK(!toggle.sample(f9, held));
  CHECK(!toggle.sample(f9, 0));
  CHECK(toggle.sample(f9, held)); // Release and repress.
  CHECK(!unload.sample(f10, 0));
  CHECK(unload.sample(f10, held));
  CHECK(!toggle.sample({0x77}, 0)); // A new binding gets independent initial state.
  CHECK(toggle.sample({0x77}, held));

  CHECK(!toggle.sample({}, held)); // Disabled never triggers, even with a held state.
  CHECK(!toggle.sample({}, held, phi::kHotkeyCtrl));
  CHECK(toggle.sample(f9, held)); // Re-enabling resets the edge state.

  const phi::HotkeyBinding ctrl_k{'K', phi::kHotkeyCtrl};
  CHECK(!toggle.sample(ctrl_k, held)); // Pressing K without Ctrl consumes the key edge.
  CHECK(!toggle.sample(ctrl_k, held, phi::kHotkeyCtrl)); // Adding Ctrl cannot retrigger K.
  CHECK(!toggle.sample(ctrl_k, 0, phi::kHotkeyCtrl));
  CHECK(toggle.sample(ctrl_k, held, phi::kHotkeyCtrl));
  CHECK(!toggle.sample(ctrl_k, held, phi::kHotkeyCtrl));
  CHECK(!toggle.sample(ctrl_k, 0));
  CHECK(!toggle.sample(ctrl_k, held, phi::kHotkeyCtrl | phi::kHotkeyShift));
  CHECK(!toggle.sample(ctrl_k, 0));
  CHECK(!toggle.sample(ctrl_k, held, phi::kHotkeyAlt));
  CHECK(!toggle.sample({'K'}, held, phi::kHotkeyCtrl)); // Bare keys reject extra modifiers.
  CHECK(!toggle.sample({'K'}, 0));
  CHECK(toggle.sample({'K'}, held));
  CHECK(toggle.sample({0xA2}, held, phi::kHotkeyCtrl)); // Standalone left Ctrl.
  CHECK(!toggle.sample({0xA2}, held, phi::kHotkeyCtrl));
  CHECK(!toggle.sample({0xA2, phi::kHotkeyShift}, 0));
  CHECK(toggle.sample({0xA2, phi::kHotkeyShift}, held, phi::kHotkeyCtrl | phi::kHotkeyShift));
  CHECK(toggle.sample({0x05, phi::kHotkeyAlt}, held, phi::kHotkeyAlt)); // Mouse4.

  using namespace std::chrono_literals;
  using phi::HotkeyActions;
  using phi::detail::ToggleGesture;
  using phi::detail::ToggleInput;
  const auto t = ToggleGesture::Clock::time_point{};
  const auto quiet = [](HotkeyActions a) {
    return !a.toggle && !a.editor && !a.cancel && !a.unload;
  };
  for (const bool registered : {false, true}) {
    ToggleGesture gesture;
    ToggleInput input{.binding = f9, .registered = registered, .editor_available = true};
    const HotkeyActions press{.toggle = registered};
    input.key_state = held;
    CHECK(quiet(gesture.sample(press, input, t)));
    CHECK(quiet(gesture.sample(press, input, t + 400ms)));
    input.key_state = 0;
    const auto tap = gesture.sample({}, input, t + 499ms);
    CHECK(tap.toggle && !tap.editor);
    CHECK(quiet(gesture.sample({}, input, t + 1s)));

    input.key_state = held;
    CHECK(quiet(gesture.sample(press, input, t + 2s)));
    CHECK(quiet(gesture.sample(press, input, t + 2499ms)));
    const auto open = gesture.sample({}, input, t + 2500ms);
    CHECK(open.editor && !open.toggle);
    input.editor_open = true;
    CHECK(quiet(gesture.sample(press, input, t + 4s)));
    input.key_state = 0;
    CHECK(quiet(gesture.sample({}, input, t + 5s)));
    input.key_state = held;
    CHECK(quiet(gesture.sample(press, input, t + 6s)));
    CHECK(gesture.sample({}, input, t + 6500ms).editor);
    input.editor_open = false;
    input.key_state = 0;
    CHECK(quiet(gesture.sample({}, input, t + 8s)));

    // Neither a pending press nor a button held across a focus change can fire.
    input.key_state = held;
    CHECK(quiet(gesture.sample(press, input, t + 9s)));
    CHECK(quiet(gesture.focus_lost(false)));
    CHECK(quiet(gesture.sample(press, input, t + 11s)));
    CHECK(quiet(gesture.sample({}, input, t + 12s)));
    input.key_state = 0;
    CHECK(quiet(gesture.sample({}, input, t + 13s)));
    CHECK(gesture.focus_lost(true).cancel);
    CHECK(quiet(gesture.sample({}, input, t + 14s)));

    input.key_state = held;
    CHECK(quiet(gesture.sample(press, input, t + 15s)));
    const auto stop = gesture.sample({.unload = true}, input, t + 16s);
    CHECK(stop.unload && !stop.editor && !stop.toggle);
    input.key_state = 0;
    CHECK(quiet(gesture.sample({}, input, t + 17s)));

    // A long gap between polls is not evidence that the key was held.
    input.key_state = held;
    CHECK(quiet(gesture.sample(press, input, t + 17200ms)));
    input.key_state = 0;
    const auto delayed = gesture.sample({}, input, t + 17800ms);
    CHECK(delayed.toggle && !delayed.editor);

    // Sound-only sessions keep the original immediate press behavior.
    input.editor_available = false;
    input.key_state = held;
    CHECK(gesture.sample(press, input, t + 18s).toggle);
    CHECK(quiet(gesture.sample({}, input, t + 19s)));
    input.key_state = 0;
    CHECK(quiet(gesture.sample({}, input, t + 20s)));
  }

  for (const auto binding : {
         phi::HotkeyBinding{'1'},
         phi::HotkeyBinding{0x61},
         phi::HotkeyBinding{0xBD},
         phi::HotkeyBinding{0x0D},
         phi::HotkeyBinding{'A', phi::kHotkeyCtrl},
       }) {
    CHECK(phi::detail::editor_uses_binding(binding));
    for (const bool registered : {false, true}) {
      ToggleGesture typing;
      ToggleInput field{
        .binding = binding,
        .unload = binding,
        .key_state = held,
        .modifiers = binding.modifiers,
        .registered = registered,
        .editor_available = true,
        .editor_open = true
      };
      CHECK(quiet(typing.sample({.toggle = registered, .unload = true}, field, t)));
      CHECK(quiet(typing.sample({}, field, t + 600ms)));
      field.key_state = 0;
      CHECK(quiet(typing.sample({}, field, t + 700ms)));
      field.editor_open = false;
      field.key_state = held;
      CHECK(quiet(typing.sample({.toggle = registered}, field, t + 1s)));
      CHECK(typing.sample({}, field, t + 1500ms).editor);
    }
  }
  CHECK(!phi::detail::editor_uses_binding(ctrl_k));
  CHECK(!phi::detail::editor_uses_binding({'A'}));
  CHECK(!phi::detail::editor_uses_binding({'1', phi::kHotkeyAlt}));

  ToggleGesture quick;
  ToggleInput registered{.binding = ctrl_k, .registered = true, .editor_available = true};
  CHECK(quick.sample({.toggle = true}, registered, t).toggle); // Already released at dequeue.
  registered.key_state = held;
  registered.modifiers = phi::kHotkeyCtrl;
  CHECK(quiet(quick.sample({}, registered, t + 1s))); // Registered keys require WM_HOTKEY.
  CHECK(quiet(quick.sample({}, registered, t + 2s)));

  ToggleGesture mouse;
  ToggleInput side{.binding = {0x05, phi::kHotkeyAlt}, .key_state = held, .editor_available = true};
  CHECK(quiet(mouse.sample({}, side, t)));
  side.modifiers = phi::kHotkeyAlt;
  CHECK(quiet(mouse.sample({}, side, t + 1s))); // Adding Alt after Mouse4 cannot arm a hold.
  CHECK(quiet(mouse.sample({}, side, t + 2s)));
  side.key_state = 0;
  CHECK(quiet(mouse.sample({}, side, t + 3s)));
  side.key_state = held;
  CHECK(quiet(mouse.sample({}, side, t + 4s)));
  side.modifiers = 0;
  CHECK(mouse.sample({}, side, t + 4100ms).toggle); // Releasing Alt ends the chord.
  side.modifiers = phi::kHotkeyAlt;
  CHECK(quiet(mouse.sample({}, side, t + 5s)));
  side.key_state = 0;
  CHECK(quiet(mouse.sample({}, side, t + 6s)));
  side.key_state = held;
  CHECK(quiet(mouse.sample({}, side, t + 7s)));
  CHECK(mouse.sample({}, side, t + 8s).editor);

  ToggleGesture cancel;
  ToggleInput
    input{.binding = f9, .key_state = held, .editor_available = true, .editor_open = true};
  CHECK(quiet(cancel.sample({}, input, t)));
  input.escape_down = true;
  CHECK(cancel.sample({}, input, t + 50ms).cancel);
  CHECK(quiet(cancel.sample({}, input, t + 2s)));
  input.key_state = 0;
  CHECK(quiet(cancel.sample({}, input, t + 3s)));
  input.escape_down = false;
  CHECK(quiet(cancel.sample({}, input, t + 4s)));
  input.escape_down = true;
  CHECK(cancel.sample({}, input, t + 5s).cancel);
  input.editor_open = false;
  input.binding = {};
  input.key_state = held;
  CHECK(quiet(cancel.sample({.toggle = true}, input, t + 6s)));
  CHECK(quiet(cancel.sample({}, input, t + 7s)));

  // Clicking and dragging the editor cannot fire Mouse1 actions, even on a closing click.
  ToggleGesture drag;
  ToggleInput
    click{.binding = {0x01}, .key_state = held, .editor_available = true, .editor_open = true};
  CHECK(quiet(drag.sample({}, click, t)));
  CHECK(quiet(drag.sample({}, click, t + 2s)));
  click.editor_open = false;
  CHECK(quiet(drag.sample({}, click, t + 3s)));
  click.key_state = 0;
  CHECK(quiet(drag.sample({}, click, t + 4s)));
  click.key_state = held;
  CHECK(quiet(drag.sample({}, click, t + 5s)));
  CHECK(drag.sample({}, click, t + 6s).editor);
  click.binding = f9;
  click.unload = {0x01};
  click.key_state = 0;
  click.editor_open = true;
  CHECK(quiet(drag.sample({.unload = true}, click, t + 7s)));
  click.editor_open = false;
  CHECK(drag.sample({.unload = true}, click, t + 8s).unload);

  struct Case {
    std::wstring_view text;
    phi::HotkeyBinding expected;
  };
  for (const auto& test : {
         Case{L"", {}},
         Case{L" \t ", {}},
         Case{L"None", {}},
         Case{L"oFf", {}},
         Case{L"disabled", {}},
         Case{L"f1", {0x70}},
         Case{L"F8", {0x77}},
         Case{L"F9", f9},
         Case{L"F10", f10},
         Case{L"F12", {0x7B}},
         Case{L"F24", {0x87}},
         Case{L"k", {'K'}},
         Case{L"0", {'0'}},
         Case{L"9", {'9'}},
         Case{L"Numpad0", {0x60}},
         Case{L"Numpad9", {0x69}},
         Case{L"ADD", {0x6B}},
         Case{L"Esc", {0x1B}},
         Case{L"Return", {0x0D}},
         Case{L"PgUp", {0x21}},
         Case{L"PageDown", {0x22}},
         Case{L"Space", {0x20}},
         Case{L"Insert", {0x2D}},
         Case{L"Delete", {0x2E}},
         Case{L"Home", {0x24}},
         Case{L"End", {0x23}},
         Case{L"Left", {0x25}},
         Case{L"PrintScreen", {0x2C}},
         Case{L"CapsLock", {0x14}},
         Case{L"OEM_3", {0xC0}},
         Case{L"VK_OEM_PLUS", {0xBB}},
         Case{L"MEDIA_PLAY_PAUSE", {0xB3}},
         Case{L"VK_VOLUME_MUTE", {0xAD}},
         Case{L"Ctrl", {0x11}},
         Case{L"RCtrl", {0xA3}},
         Case{L"Alt", {0x12}},
         Case{L"LShift", {0xA0}},
         Case{L"RWin", {0x5C}},
         Case{L"Mouse1", {0x01}},
         Case{L"Mouse5", {0x06}},
         Case{L"VK_XBUTTON1", {0x05}},
         Case{L"  Ctrl + k  ", ctrl_k},
         Case{L"Alt+F4", {0x73, phi::kHotkeyAlt}},
         Case{L"Shift+Mouse4", {0x05, phi::kHotkeyShift}},
         Case{L"Win+Home", {0x24, phi::kHotkeyWin}},
         Case{L"Control+Alt+Shift+Win+VK_F24", {0x87, 0xF}},
         Case{L"0xBA", {0xBA}},
         Case{L"Ctrl+0xfe", {0xFE, phi::kHotkeyCtrl}},
       }) {
    const auto parsed = phi::parse_hotkey(test.text);
    CHECK(parsed && *parsed == test.expected);
  }
  for (const auto* text : {
         L"F0",
         L"F25",
         L"F-1",
         L"F:1",
         L"F1junk",
         L"Numpad10",
         L"Banana",
         L"Ctrl+",
         L"+K",
         L"Ctrl++K",
         L"K+Ctrl",
         L"Ctrl+Ctrl+K",
         L"Ctrl+Control+K",
         L"Ctrl+Ctrl",
         L"Shift+LShift",
         L"Alt+None",
         L"Ctrl+K+F9",
         L"0x",
         L"0x00",
         L"0xFF",
         L"0x100",
         L"0xFFFFFFFFFFFFFFFF",
         L"0x:G",
         L"0x1z",
         L"0x-1",
         L"++",
       }) {
    CHECK(!phi::parse_hotkey(text));
  }
}
