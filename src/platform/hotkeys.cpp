#include "platform/hotkeys.hpp"
#include "platform/logger.hpp"
#include <windows.h>
#include <cstdio>

namespace phi {
namespace {
struct BindingRegistration {
  HotkeyBinding binding;
  ATOM id = 0;
  bool registered = false;
  bool reserved = false;

  void release() {
    if (registered) {
      UnregisterHotKey(nullptr, id);
      registered = false;
    }
    if (id) {
      GlobalDeleteAtom(id);
      id = 0;
    }
  }

  void update(HotkeyBinding next, bool editor_open, const wchar_t* name);
};

struct Registration {
  BindingRegistration toggle_key;
  BindingRegistration unload_key;
  bool active = false;
  detail::ToggleGesture toggle;
  HotkeyPress unload;
};

Registration& registration() {
  static thread_local Registration state;
  return state;
}

bool uses_polling(HotkeyBinding binding) {
  return binding.key == VK_F12 ||
    hotkey_key_modifier(binding.key) != 0 ||
    binding.key == VK_LBUTTON ||
    binding.key == VK_RBUTTON ||
    binding.key == VK_MBUTTON ||
    binding.key == VK_XBUTTON1 ||
    binding.key == VK_XBUTTON2;
}

void BindingRegistration::update(HotkeyBinding next, bool editor_open, const wchar_t* name) {
  // RegisterHotKey can take the keystroke away from the editor window.
  // Resume only after release so a closing keystroke cannot become a hotkey.
  const bool reserve = (editor_open && detail::editor_uses_binding(next)) ||
    (reserved && (GetAsyncKeyState(next.key) & 0x8000));
  if (binding == next && reserved == reserve) {
    return;
  }
  release();
  binding = next;
  reserved = reserve;
  if (reserved || !binding.key || uses_polling(binding)) {
    return;
  }
  id = GlobalAddAtomW(name);
  registered = id && RegisterHotKey(nullptr, id, MOD_NOREPEAT | binding.modifiers, binding.key);
  if (!registered) {
    log(LogLevel::warn, "Windows hotkey registration failed; using key-state polling");
  }
}

unsigned held_modifiers() {
  const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
  unsigned modifiers = 0;
  if (down(VK_MENU)) {
    modifiers |= kHotkeyAlt;
  }
  if (down(VK_CONTROL)) {
    modifiers |= kHotkeyCtrl;
  }
  if (down(VK_SHIFT)) {
    modifiers |= kHotkeyShift;
  }
  if (down(VK_LWIN) || down(VK_RWIN)) {
    modifiers |= kHotkeyWin;
  }
  return modifiers;
}

void drain_messages(Registration& state, HotkeyActions* actions) {
  MSG message{};
  while (PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
    if (actions) {
      if (state.toggle_key.registered && message.wParam == state.toggle_key.id) {
        actions->toggle = true;
        // MSG.time and GetTickCount use the same wrapping millisecond counter.
        char line[96]{};
        std::snprintf(
          line,
          sizeof(line),
          "Toggle WM_HOTKEY dequeued: queue_ms=%lu",
          GetTickCount() - message.time
        );
        log(LogLevel::debug, line);
      }
      actions->unload |= state.unload_key.registered && message.wParam == state.unload_key.id;
    }
  }
}
} // namespace

void stop_hotkeys() noexcept {
  auto& state = registration();
  state.toggle_key.release();
  state.unload_key.release();
  drain_messages(state, nullptr);
  state = {};
}

bool game_is_foreground() {
  const auto window = GetForegroundWindow();
  DWORD process_id = 0;

  return window &&
    GetWindowThreadProcessId(window, &process_id) &&
    process_id == GetCurrentProcessId();
}

HotkeyActions
poll_hotkeys(HotkeyBinding toggle, HotkeyBinding unload, bool editor_available, bool editor_open) {
  auto& state = registration();
  if (!game_is_foreground()) {
    if (state.active) {
      stop_hotkeys();
    }
    return state.toggle.focus_lost(editor_open);
  }

  if (state.active && (state.toggle_key.binding != toggle || state.unload_key.binding != unload)) {
    stop_hotkeys();
  }
  state.active = true;
  state.toggle_key.update(toggle, editor_open, L"PirateHatHUD.Toggle");
  state.unload_key.update(unload, editor_open, L"PirateHatHUD.Stop");

  HotkeyActions actions;
  drain_messages(state, &actions);
  const bool poll_toggle = toggle.key != 0 && (editor_available || !state.toggle_key.registered);
  const bool poll_unload = unload.key != 0 && !state.unload_key.registered;
  const auto modifiers = poll_toggle || poll_unload ? held_modifiers() : 0;
  if (poll_unload) {
    actions.unload = state.unload.sample(unload, GetAsyncKeyState(unload.key), modifiers) &&
      !state.unload_key.reserved;
  }
  detail::ToggleInput input;
  input.binding = state.toggle_key.reserved && !editor_open ? HotkeyBinding{} : toggle;
  input.unload = unload;
  input.registered = state.toggle_key.registered;
  input.editor_available = editor_available;
  input.editor_open = editor_open;
  input.escape_down = (editor_open || editor_available) && (GetAsyncKeyState(VK_ESCAPE) & 0x8000);
  if (poll_toggle) {
    input.key_state = GetAsyncKeyState(toggle.key);
    input.modifiers = modifiers;
  }
  auto result = state.toggle.sample(actions, input, detail::ToggleGesture::Clock::now());
  result.foreground = true;
  return result;
}
} // namespace phi
