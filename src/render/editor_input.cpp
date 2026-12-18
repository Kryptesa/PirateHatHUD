#include "render/editor_input.hpp"
#include <commctrl.h>
#include <windowsx.h>
#include <imgui.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>

namespace phi::render::editor_input {

detail::RawKeyRoute detail::route_raw_key(RawKeyOwner& owner, bool down) {
  if (down) {
    if (owner == RawKeyOwner::game) {
      return RawKeyRoute::suppress_repeat;
    }
    owner = RawKeyOwner::editor;
    return RawKeyRoute::capture;
  }
  const bool captured = owner == RawKeyOwner::editor;
  owner = RawKeyOwner::none;
  return captured ? RawKeyRoute::capture : RawKeyRoute::forward;
}

namespace {
using Kind = InputEvent::Kind;

struct Session {
  HWND window = nullptr;
  UINT_PTR id = 0;
  std::atomic<bool> attached = false;
  std::atomic<bool> active = true;
  RECT client{};
  RECT original_clip{};
  RECT editor_clip{};
  bool clipped = false;

  // The window thread produces edges. Motion alone never fills the queue.
  std::atomic<POINT> cursor{};
  std::array<InputEvent, 256> events{};
  std::atomic<unsigned> head = 0;
  std::atomic<unsigned> tail = 0;
  bool relative = false;
  bool raw_buttons = false;
  bool raw_keys = false;
  std::array<bool, 256> captured_keys{};
  std::array<detail::RawKeyOwner, 256> raw_key_owners{};
  unsigned captured_buttons = 0;
  unsigned captured_raw_buttons = 0;
  bool left_down = false;

  void push(Kind kind, int value = 0) {
    const unsigned index = head.load(std::memory_order_relaxed);
    if (index - tail.load(std::memory_order_acquire) == events.size()) {
      // Cancel rather than lose a release and leave a control held.
      active = false;
      return;
    }

    const auto point = cursor.load();
    events[index % events.size()] = {
      kind,
      static_cast<float>(point.x),
      static_cast<float>(point.y),
      kind == Kind::wheel ? static_cast<float>(value) / WHEEL_DELTA : 0.f,
      value,
      captured_keys[VK_CONTROL],
      captured_keys[VK_SHIFT]
    };
    head.store(index + 1, std::memory_order_release);
  }

  void button(bool down) {
    // Opening via a held Mouse1 must not click the control under the cursor.
    if (down != left_down) {
      left_down = down;
      push(down ? Kind::press : Kind::release);
    }
  }

  void move(LONG x, LONG y) {
    cursor.store({std::clamp(x, 0L, client.right - 1), std::clamp(y, 0L, client.bottom - 1)});
  }

  // Forward releases for buttons that the game saw go down before capture.
  bool capture_button(unsigned mask, bool down, bool raw) {
    auto& buttons = raw ? captured_raw_buttons : captured_buttons;
    if (down) {
      buttons |= mask;
    } else if (buttons & mask) {
      buttons &= ~mask;
    } else {
      return false;
    }
    return true;
  }

  void raw_mouse(const RAWMOUSE& mouse) {
    if (!(mouse.usFlags & MOUSE_MOVE_ABSOLUTE) && (mouse.lLastX || mouse.lLastY)) {
      // A software cursor keeps moving even when the game repeatedly warps the OS cursor.
      relative = true;
      const auto position = cursor.load();
      move(position.x + mouse.lLastX, position.y + mouse.lLastY);
    }
    if (!raw_buttons) {
      return;
    }
    if (mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN) {
      button(true);
    }
    if (mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP) {
      button(false);
    }
    if (mouse.usButtonFlags & RI_MOUSE_WHEEL) {
      push(Kind::wheel, static_cast<SHORT>(mouse.usButtonData));
    }
  }
};

// A late callback acquires its own reference. No DLL detach destructor frees live state.
auto& current() {
  static auto* slot = new std::atomic<std::shared_ptr<Session>>;
  return *slot;
}

UINT bridge_message() {
  static const UINT message = RegisterWindowMessageW(L"PirateHatHUD.Editor.Input");
  return message;
}

ImGuiKey key_for(WPARAM key) {
  switch (key) {
  case VK_BACK:
    return ImGuiKey_Backspace;
  case VK_RETURN:
    return ImGuiKey_Enter;
  case VK_DELETE:
    return ImGuiKey_Delete;
  case VK_LEFT:
    return ImGuiKey_LeftArrow;
  case VK_RIGHT:
    return ImGuiKey_RightArrow;
  case VK_HOME:
    return ImGuiKey_Home;
  case VK_END:
    return ImGuiKey_End;
  case VK_TAB:
    return ImGuiKey_Tab;
  case VK_CONTROL:
    return ImGuiMod_Ctrl;
  case VK_SHIFT:
    return ImGuiMod_Shift;
  case 'A':
    return ImGuiKey_A;
  default:
    return ImGuiKey_None;
  }
}

bool raw_only(HWND window, USHORT usage) {
  std::array<RAWINPUTDEVICE, 32> devices{};
  UINT count = static_cast<UINT>(devices.size());
  if (GetRegisteredRawInputDevices(devices.data(), &count, sizeof(RAWINPUTDEVICE)) == UINT(-1)) {
    return false;
  }
  for (UINT i = 0; i < count; ++i) {
    const auto& device = devices[i];
    if (
      device.usUsagePage == 1 &&
      device.usUsage == usage &&
      (!device.hwndTarget || device.hwndTarget == window)
    ) {
      return (device.dwFlags & RIDEV_NOLEGACY) == RIDEV_NOLEGACY;
    }
  }
  return false;
}

bool keyboard(Session& session, WPARAM key, bool down, bool repeat) {
  if (key >= session.captured_keys.size()) {
    return false;
  }
  auto& captured = session.captured_keys[key];
  if (!captured && !down) {
    // The game saw this press before opening the editor. Let it see the release too.
    return false;
  }
  if (!captured && repeat) {
    return true;
  }
  captured = down;
  if (const auto mapped = key_for(key); mapped != ImGuiKey_None) {
    session.push(down ? Kind::key_down : Kind::key_up, mapped);
  }
  if (session.raw_keys && down) {
    if (key >= '0' && key <= '9') {
      session.push(Kind::character, static_cast<int>(key));
    } else if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) {
      session.push(Kind::character, static_cast<int>(key - VK_NUMPAD0) + '0');
    } else if (key == VK_SUBTRACT || key == VK_OEM_MINUS) {
      session.push(Kind::character, '-');
    } else if (key == VK_DECIMAL || key == VK_OEM_PERIOD || key == VK_OEM_COMMA) {
      session.push(Kind::character, '.');
    }
  }
  return true;
}

bool close_request(UINT message, WPARAM wparam, LPARAM lparam) {
  return message == WM_CLOSE ||
    (message == WM_SYSCOMMAND && (wparam & 0xfff0) == SC_CLOSE) ||
    (message == WM_SYSKEYDOWN && wparam == VK_F4 && (HIWORD(lparam) & KF_ALTDOWN));
}

LRESULT CALLBACK subclass(
  HWND window,
  UINT message,
  WPARAM wparam,
  LPARAM lparam,
  UINT_PTR id,
  DWORD_PTR previous_cursor
) {
  const auto session = current().load();
  const bool matching = session && session->id == id && session->window == window;
  // The game can open its exit prompt synchronously without losing focus.
  const auto release_and_forward = [&]() -> LRESULT {
    if (matching) {
      session->active = false;
      session->attached = false;
    }
    RemoveWindowSubclass(window, subclass, id);
    if ((!session || matching) && GetForegroundWindow() == window && !GetCursor()) {
      SetCursor(reinterpret_cast<HCURSOR>(previous_cursor));
    }
    if (message == bridge_message() && wparam == id) {
      return 0;
    }
    return DefSubclassProc(window, message, wparam, lparam);
  };
  if (
    !matching ||
    !session->active ||
    close_request(message, wparam, lparam) ||
    message == WM_KILLFOCUS ||
    message == WM_NCDESTROY ||
    (message == WM_SIZE &&
      (LOWORD(lparam) != session->client.right || HIWORD(lparam) != session->client.bottom)) ||
    (message == WM_ACTIVATEAPP && !wparam) ||
    (message == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE)
  ) {
    return release_and_forward();
  }

  if (message == bridge_message() && wparam == id) {
    return 0;
  }
  switch (message) {
  case WM_SETCURSOR:
    if (LOWORD(lparam) == HTCLIENT) {
      SetCursor(nullptr);
      return TRUE;
    }
    break;
  case WM_INPUT: {
    if (GET_RAWINPUT_CODE_WPARAM(wparam) != RIM_INPUT) {
      break;
    }
    RAWINPUT raw{};
    UINT bytes = sizeof(raw);
    const auto handle = reinterpret_cast<HRAWINPUT>(lparam);
    if (GetRawInputData(handle, RID_INPUT, &raw, &bytes, sizeof(RAWINPUTHEADER)) == UINT(-1)) {
      break;
    }
    if (raw.header.dwType == RIM_TYPEMOUSE) {
      const auto& mouse = raw.data.mouse;
      session->raw_mouse(mouse);
      for (unsigned bit = RI_MOUSE_LEFT_BUTTON_DOWN; bit <= RI_MOUSE_BUTTON_5_DOWN; bit <<= 2) {
        if (mouse.usButtonFlags & bit) {
          session->capture_button(bit, true, true);
        }
        if ((mouse.usButtonFlags & (bit << 1)) && !session->capture_button(bit, false, true)) {
          return DefSubclassProc(window, message, wparam, lparam);
        }
      }
    } else if (raw.header.dwType == RIM_TYPEKEYBOARD) {
      const auto& key = raw.data.keyboard;
      if (key.Message == WM_SYSKEYDOWN && key.VKey == VK_F4 && !(key.Flags & RI_KEY_BREAK)) {
        return release_and_forward();
      }
      if (key.Message == WM_SYSKEYDOWN || key.Message == WM_SYSKEYUP) {
        break;
      }
      const bool down = !(key.Flags & RI_KEY_BREAK);
      if (key.VKey >= session->raw_key_owners.size()) {
        break;
      }
      const auto route = detail::route_raw_key(session->raw_key_owners[key.VKey], down);
      if (route == detail::RawKeyRoute::forward) {
        break;
      }
      if (
        route == detail::RawKeyRoute::capture &&
        session->raw_keys &&
        !keyboard(*session, key.VKey, down, false)
      ) {
        break;
      }
    } else {
      break;
    }
    // Windows requires default processing for foreground raw input cleanup.
    return DefWindowProcW(window, message, wparam, lparam);
  }
  case WM_MOUSEMOVE:
    if (!session->relative) {
      session->move(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
    }
    return 0;
  case WM_LBUTTONDOWN:
  case WM_LBUTTONDBLCLK:
  case WM_LBUTTONUP:
    if (!session->capture_button(MK_LBUTTON, message != WM_LBUTTONUP, false)) {
      break;
    }
    if (!session->raw_buttons) {
      if (!session->relative) {
        session->move(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
      }
      session->button(message != WM_LBUTTONUP);
    }
    return 0;
  case WM_RBUTTONDOWN:
  case WM_RBUTTONDBLCLK:
  case WM_RBUTTONUP:
    if (session->capture_button(MK_RBUTTON, message != WM_RBUTTONUP, false)) {
      return 0;
    }
    break;
  case WM_MBUTTONDOWN:
  case WM_MBUTTONDBLCLK:
  case WM_MBUTTONUP:
    if (session->capture_button(MK_MBUTTON, message != WM_MBUTTONUP, false)) {
      return 0;
    }
    break;
  case WM_XBUTTONDOWN:
  case WM_XBUTTONDBLCLK:
  case WM_XBUTTONUP:
    if (
      session->capture_button(
        GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? MK_XBUTTON1 : MK_XBUTTON2,
        message != WM_XBUTTONUP,
        false
      )
    ) {
      return TRUE;
    }
    break;
  case WM_MOUSEWHEEL:
    if (!session->raw_buttons) {
      session->push(Kind::wheel, GET_WHEEL_DELTA_WPARAM(wparam));
    }
    return 0;
  case WM_KEYDOWN:
  case WM_KEYUP:
    if (keyboard(*session, wparam, message == WM_KEYDOWN, (HIWORD(lparam) & KF_REPEAT) != 0)) {
      return 0;
    }
    break;
  case WM_CHAR:
    if ((wparam >= '0' && wparam <= '9') || wparam == '-' || wparam == '.' || wparam == ',') {
      session->push(Kind::character, static_cast<int>(wparam));
    }
    return 0;
  default:
    if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
      return 0;
    }
  }
  // Keep the subclass chain intact for system shortcuts, painting and other mods.
  return DefSubclassProc(window, message, wparam, lparam);
}

LRESULT CALLBACK install(int code, WPARAM wparam, LPARAM lparam) {
  if (code == HC_ACTION) {
    const auto& request = *reinterpret_cast<const CWPSTRUCT*>(lparam);
    if (request.message == bridge_message()) {
      const auto session = current().load();
      if (
        session &&
        session->active &&
        request.hwnd == session->window &&
        request.wParam == session->id
      ) {
        const auto cursor = reinterpret_cast<DWORD_PTR>(GetCursor());
        if (SetWindowSubclass(request.hwnd, subclass, session->id, cursor)) {
          // RAWKEYBOARD has no repeat bit. Snapshot held keys once at the
          // capture boundary so their repeats cannot claim the game's release.
          for (int key = VK_BACK; key < 256; ++key) {
            if (GetAsyncKeyState(key) & 0x8000) {
              session->raw_key_owners[key] = detail::RawKeyOwner::game;
            }
          }
          session->attached = true;
          if (session->active && GetForegroundWindow() == request.hwnd) {
            SetCursor(nullptr);
          }
        }
      }
    }
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

bool notify(const Session& session) {
  DWORD_PTR result = 0;
  return SendMessageTimeoutW(
           session.window,
           bridge_message(),
           session.id,
           0,
           SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT,
           150,
           &result
         ) != 0;
}
} // namespace

bool detail::attach(HWND window) {
  DWORD process = 0;
  const DWORD thread = GetWindowThreadProcessId(window, &process);
  if (!thread || process != GetCurrentProcessId() || !bridge_message() || current().load()) {
    return false;
  }

  static UINT_PTR next_id = 0;
  auto session = std::make_shared<Session>();
  session->id = ++next_id;
  session->window = window;
  if (!GetClientRect(window, &session->client) || IsRectEmpty(&session->client)) {
    return false;
  }
  POINT position{};
  if (
    !GetCursorPos(&position) ||
    !ScreenToClient(window, &position) ||
    !PtInRect(&session->client, position)
  ) {
    position = {session->client.right / 2, session->client.bottom / 2};
  }
  session->move(position.x, position.y);
  session->raw_buttons = raw_only(window, 2);
  session->raw_keys = raw_only(window, 6);
  current().store(session);

  // The temporary hook runs only on the game's UI thread, never system-wide.
  const auto hook = SetWindowsHookExW(WH_CALLWNDPROC, install, nullptr, thread);
  const bool sent = hook && notify(*session);
  if (hook) {
    UnhookWindowsHookEx(hook);
  }
  if (!sent || !session->attached || !session->active) {
    stop();
    return false;
  }

  return true;
}

bool start(HWND window) {
  if (!window || GetForegroundWindow() != window || !detail::attach(window)) {
    return false;
  }
  if (!focused()) {
    stop();
    return false;
  }
  const auto session = current().load();
  POINT origin{};
  if (GetClipCursor(&session->original_clip) && ClientToScreen(window, &origin)) {
    session->editor_clip = session->client;
    OffsetRect(&session->editor_clip, origin.x, origin.y);
    session->clipped = ClipCursor(&session->editor_clip) != FALSE;
  }
  return true;
}

void stop() noexcept {
  const auto session = current().exchange(nullptr);
  if (!session) {
    return;
  }
  session->active = false;
  RECT clip{};
  if (session->clipped && GetClipCursor(&clip) && EqualRect(&clip, &session->editor_clip)) {
    ClipCursor(GetForegroundWindow() == session->window ? &session->original_clip : nullptr);
  }
  // A timed-out UI thread will detach on its first subsequent message.
  if (session->attached) {
    notify(*session);
  }
}

bool focused() noexcept {
  const auto session = current().load();
  return session &&
    session->attached &&
    session->active &&
    GetForegroundWindow() == session->window;
}

void feed(HWND window, InputEvents* events) {
  if (events) {
    events->clear();
  }
  static UINT_PTR previous = 0;
  const auto session = current().load();
  const bool enabled = session && session->window == window && session->attached && session->active;
  const UINT_PTR id = enabled ? session->id : 0;
  auto& io = ImGui::GetIO();
  if (previous != id) {
    io.ClearEventsQueue();
    io.ClearInputMouse();
    io.ClearInputKeys();
    previous = id;
  }
  io.MouseDrawCursor = enabled;
  if (!enabled) {
    return;
  }

  const auto scale_x = io.DisplaySize.x / session->client.right;
  const auto scale_y = io.DisplaySize.y / session->client.bottom;
  auto index = session->tail.load(std::memory_order_relaxed);
  const auto end = session->head.load(std::memory_order_acquire);
  const auto latest = session->cursor.load();
  while (index != end) {
    auto event = session->events[index++ % session->events.size()];
    event.x *= scale_x;
    event.y *= scale_y;
    if (events) {
      events->push_back(event);
      continue;
    }

    switch (event.kind) {
    case Kind::press:
    case Kind::release:
    case Kind::wheel:
      io.AddMousePosEvent(event.x, event.y);
      if (event.kind == Kind::wheel) {
        io.AddMouseWheelEvent(0, event.wheel);
      } else {
        io.AddMouseButtonEvent(0, event.kind == Kind::press);
      }
      break;
    case Kind::key_down:
    case Kind::key_up:
      io.AddKeyEvent(static_cast<ImGuiKey>(event.value), event.kind == Kind::key_down);
      break;
    case Kind::character:
      io.AddInputCharacter(event.value);
      break;
    }
  }
  session->tail.store(index, std::memory_order_release);
  io.AddMousePosEvent(latest.x * scale_x, latest.y * scale_y);
}
} // namespace phi::render::editor_input
