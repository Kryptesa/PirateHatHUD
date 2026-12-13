#include "render/editor.hpp"
#include "render/editor_panel.hpp"
#include "render/icon_rect.hpp"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace phi::render {
namespace {
constexpr wchar_t kEditorClass[] = L"PirateHatHUD.Editor";

bool client_bounds(HWND game, RECT& bounds) {
  RECT client{};
  POINT origin{};
  if (
    !IsWindowVisible(game) ||
    IsIconic(game) ||
    !GetClientRect(game, &client) ||
    !ClientToScreen(game, &origin)
  ) {
    return false;
  }

  OffsetRect(&client, origin.x, origin.y);
  bounds = client;

  return !IsRectEmpty(&bounds);
}
} // namespace

struct Editor::Window {
  enum class Drag { none, icon, title, control };
  HWND game = nullptr;
  HWND shield = nullptr;
  HWND controls = nullptr;
  HINSTANCE instance = nullptr;
  ATOM window_class = 0;
  RECT bounds{};
  SIZE size{};
  EditorPanel panel;
  Drag drag = Drag::none;
  POINT start{};
  POINT icon{};
  bool cancelled = false;
  HCURSOR previous_cursor = nullptr;
  RECT clip{};
  bool unclipped = false;
  int cursor_steps = 0;

  bool owns(HWND window) const {
    return window && (window == shield || window == controls);
  }

  ~Window() {
    const bool focused = owns(GetForegroundWindow());
    if (owns(GetCapture())) {
      ReleaseCapture();
    }

    while (cursor_steps > 0) {
      ShowCursor(FALSE);
      --cursor_steps;
    }

    if (focused && IsWindow(game)) {
      SetCursor(previous_cursor);
      if (unclipped) {
        ClipCursor(&clip);
      }
      SetForegroundWindow(game);
    }

    if (controls) {
      DestroyWindow(controls);
    }
    if (shield) {
      DestroyWindow(shield);
    }
    if (window_class) {
      UnregisterClassW(kEditorClass, instance);
    }
  }

  bool create(const EditorValues& initial) {
    game = GetForegroundWindow();
    DWORD process = 0;
    if (
      !game ||
      !GetWindowThreadProcessId(game, &process) ||
      process != GetCurrentProcessId() ||
      !client_bounds(game, bounds)
    ) {
      return false;
    }

    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    panel.values = initial;
    size = panel.layout(width, height);
    if (size.cx <= 0 || size.cy <= 0 || size.cx > width || size.cy > height) {
      return false;
    }

    if (!GetModuleHandleExW(
          GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
          kEditorClass,
          &instance
        )) {
      return false;
    }

    WNDCLASSW type{};
    type.hInstance = instance;
    type.lpfnWndProc = procedure;
    type.lpszClassName = kEditorClass;
    type.hCursor = LoadCursor(nullptr, IDC_ARROW);
    window_class = RegisterClassW(&type);
    if (!window_class) {
      return false;
    }

    shield = CreateWindowExW(
      WS_EX_TOOLWINDOW | WS_EX_LAYERED,
      kEditorClass,
      L"PirateHatHUD Preview",
      WS_POPUP,
      bounds.left,
      bounds.top,
      width,
      height,
      game,
      nullptr,
      instance,
      this
    );
    // Alpha zero would let clicks pass through to the game.
    if (!shield || !SetLayeredWindowAttributes(shield, 0, 1, LWA_ALPHA)) {
      return false;
    }

    controls = CreateWindowExW(
      WS_EX_TOOLWINDOW,
      kEditorClass,
      L"PirateHatHUD",
      WS_POPUP,
      std::max(bounds.left, bounds.right - size.cx - 24),
      bounds.top + (height - size.cy) / 2,
      size.cx,
      size.cy,
      shield,
      nullptr,
      instance,
      this
    );
    if (!controls || GetForegroundWindow() != game) {
      return false;
    }

    previous_cursor = GetCursor();
    const bool clipped = GetClipCursor(&clip) &&
      !EqualRect(&clip, &bounds) &&
      clip.left >= bounds.left &&
      clip.top >= bounds.top &&
      clip.right <= bounds.right &&
      clip.bottom <= bounds.bottom;
    ShowWindow(shield, SW_SHOWNOACTIVATE);
    ShowWindow(controls, SW_SHOWNOACTIVATE);
    if (GetForegroundWindow() != game || !SetForegroundWindow(controls)) {
      return false;
    }

    if (clipped) {
      unclipped = ClipCursor(nullptr) != FALSE;
    }
    do {
      ++cursor_steps;
    } while (ShowCursor(TRUE) < 0 && cursor_steps < 32);
    SetCursor(type.hCursor);

    return owns(GetForegroundWindow());
  }

  bool hit_icon(int x, int y) const {
    const auto& hud = panel.values.preview;
    if (!hud.visible) {
      return false;
    }

    const auto rect = icon_rect(hud, static_cast<float>(bounds.bottom - bounds.top));
    constexpr float margin = 8.0f;
    const float px = static_cast<float>(x);
    const float py = static_cast<float>(y);
    return px >= rect.left - margin &&
      px <= rect.right + margin &&
      py >= rect.top - margin &&
      py <= rect.bottom + margin;
  }

  void press(HWND window, int x, int y) {
    if (drag != Drag::none) {
      return;
    }

    start = {x, y};
    if (window == shield) {
      panel.release();
      panel.press(-1, -1);
      if (!hit_icon(x, y)) {
        return;
      }
      icon = {panel.values.preview.x, panel.values.preview.y};
      drag = Drag::icon;
    } else if (panel.title_bar(x, y)) {
      drag = Drag::title;
    } else {
      panel.press(x, y);
      drag = Drag::control;
    }

    SetCapture(window);
    if (GetCapture() != window) {
      release();
    }
  }

  void move(int x, int y) {
    if (drag == Drag::title) {
      POINT cursor{x, y};
      if (ClientToScreen(controls, &cursor)) {
        const auto left = std::clamp(cursor.x - start.x, bounds.left, bounds.right - size.cx);
        const auto top = std::clamp(cursor.y - start.y, bounds.top, bounds.bottom - size.cy);
        SetWindowPos(
          controls,
          nullptr,
          left,
          top,
          0,
          0,
          SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE
        );
      }
    } else if (drag == Drag::icon) {
      auto& hud = panel.values.preview;
      const auto rect = icon_rect(hud, 0);
      const auto side = static_cast<LONG>(std::ceil(rect.right - rect.left));
      const auto max_x = std::max(0L, bounds.right - bounds.left - side);
      const auto max_y = std::max(1L, bounds.bottom - bounds.top - side);
      hud.x = std::clamp(icon.x + x - start.x, 0L, max_x);
      const auto y_value = icon.y + y - start.y;
      hud.y = icon.y < 0 ? std::clamp(y_value, -max_y, -1L) : std::clamp(y_value, 0L, max_y);
    } else if (drag == Drag::control) {
      panel.drag(x, y);
    }
  }

  void release() {
    if (std::exchange(drag, Drag::none) == Drag::control) {
      panel.release();
    }
    if (owns(GetCapture())) {
      ReleaseCapture();
    }
  }

  void paint(HWND window) {
    PAINTSTRUCT paint{};
    const auto target = BeginPaint(window, &paint);
    if (target) {
      try {
        if (window == controls) {
          panel.paint(target);
        } else {
          FillRect(target, &paint.rcPaint, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        }
      } catch (...) {
        cancelled = true;
      }
    }
    EndPaint(window, &paint);
  }

  LRESULT handle(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    const int x = GET_X_LPARAM(lparam);
    const int y = GET_Y_LPARAM(lparam);
    switch (message) {
    case WM_PAINT:
      paint(window);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_CLOSE:
      cancelled = true;
      return 0;
    case WM_ACTIVATE:
      if (LOWORD(wparam) == WA_INACTIVE && !owns(reinterpret_cast<HWND>(lparam))) {
        cancelled = true;
      }
      break;
    case WM_KEYDOWN:
      if (wparam == VK_ESCAPE && !(HIWORD(lparam) & KF_REPEAT)) {
        cancelled = true;
        return 0;
      }
      break;
    case WM_CHAR:
      panel.character(static_cast<wchar_t>(wparam));
      InvalidateRect(controls, nullptr, FALSE);
      return 0;
    case WM_MOUSEWHEEL:
      panel.wheel(GET_WHEEL_DELTA_WPARAM(wparam));
      InvalidateRect(controls, nullptr, FALSE);
      return 0;
    case WM_LBUTTONDOWN:
      press(window, x, y);
      InvalidateRect(controls, nullptr, FALSE);
      return 0;
    case WM_MOUSEMOVE:
      if (drag != Drag::none && GetCapture() == window) {
        move(x, y);
        InvalidateRect(controls, nullptr, FALSE);
      }
      return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
      release();
      InvalidateRect(controls, nullptr, FALSE);
      return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
  }

  static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
      self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
      SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self && message == WM_NCDESTROY) {
      SetWindowLongPtrW(window, GWLP_USERDATA, 0);
      self->cancelled = true;
      if (self->controls == window) {
        self->controls = nullptr;
      }
      if (self->shield == window) {
        self->shield = nullptr;
      }
    } else if (self && self->controls && self->shield) {
      try {
        return self->handle(window, message, wparam, lparam);
      } catch (...) {
        self->cancelled = true;
        return 0;
      }
    }
    return DefWindowProcW(window, message, wparam, lparam);
  }

  EditorAction poll() {
    RECT current{};
    if (
      !shield ||
      !controls ||
      !owns(GetForegroundWindow()) ||
      !client_bounds(game, current) ||
      !EqualRect(&bounds, &current)
    ) {
      return EditorAction::cancel;
    }

    // HWND filters leave the owner's thread-wide WM_HOTKEY registrations alone.
    for (HWND window : {controls, shield}) {
      MSG message{};
      // Bound the pump so continuous input cannot starve the rest of the owner loop.
      int remaining = 128;
      while (!cancelled &&
        panel.action == EditorAction::none &&
        remaining-- > 0 &&
        PeekMessageW(&message, window, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
          PostQuitMessage(static_cast<int>(message.wParam));
          cancelled = true;
          break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
    }
    return cancelled ? EditorAction::cancel : std::exchange(panel.action, EditorAction::none);
  }
};

Editor::Editor() = default;
Editor::~Editor() = default;

bool Editor::show(const EditorValues& initial) {
  if (active()) {
    return false;
  }
  try {
    auto window = std::make_unique<Window>();
    if (window->create(initial)) {
      window_ = std::move(window);
      return true;
    }
  } catch (...) {
    return false;
  }
  return false;
}

void Editor::close() noexcept {
  window_.reset();
}

bool Editor::active() const noexcept {
  return window_ != nullptr;
}

EditorAction Editor::poll() {
  return active() ? window_->poll() : EditorAction::none;
}

const EditorValues& Editor::values() const {
  static const EditorValues defaults{};
  return active() ? window_->panel.values : defaults;
}

void Editor::feedback(EditorMessage message) {
  if (active() && window_->controls) {
    window_->panel.feedback(message);
    InvalidateRect(window_->controls, nullptr, FALSE);
  }
}
} // namespace phi::render
