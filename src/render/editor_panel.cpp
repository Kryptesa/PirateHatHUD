#include "render/editor_panel.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <string_view>

namespace phi::render {
namespace {
constexpr int kWidth = 382;
constexpr int kHeader = 66;
constexpr int kFooter = 72;
constexpr int kLeft = 26;
constexpr int kRight = 350;
constexpr int kTrack = kRight - kLeft;
constexpr int kSummary = 702;
constexpr int kExpanded = 807;
constexpr int kDiagnostics = 651;
constexpr int kScrollX = 363;
constexpr auto kPaper = RGB(240, 234, 217);
constexpr auto kGold = RGB(231, 192, 124);
constexpr auto kDim = RGB(181, 179, 164);
constexpr auto kBorder = RGB(107, 93, 66);
constexpr auto kDark = RGB(13, 18, 20);
constexpr auto kBody = RGB(21, 27, 30);
constexpr auto kMuted = RGB(126, 127, 120);

constexpr LogLevel kModes[] = {LogLevel::off, LogLevel::info, LogLevel::debug};
constexpr const wchar_t* kNames[] = {L"TRACE", L"DEBUG", L"INFO", L"WARN", L"ERROR", L"OFF"};

const wchar_t* label(const wchar_t* english, const wchar_t* russian) {
  static const bool ru = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN;
  return ru ? russian : english;
}

struct Canvas {
  HDC dc;
  HFONT normal, title, small;
  Canvas(HDC target, int width, int height, int logical_height)
    : dc(target) {
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, kWidth, logical_height, nullptr);
    SetViewportExtEx(dc, width, height, nullptr);
    SetBkMode(dc, TRANSPARENT);
    normal = font(17, L"Segoe UI");
    title = font(21, L"Georgia");
    small = font(15, L"Segoe UI");
  }
  ~Canvas() {
    DeleteObject(normal);
    DeleteObject(title);
    DeleteObject(small);
  }
  static HFONT font(int size, const wchar_t* family) {
    return CreateFontW(
      -size,
      0,
      0,
      0,
      FW_NORMAL,
      FALSE,
      FALSE,
      FALSE,
      DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,
      CLIP_DEFAULT_PRECIS,
      CLEARTYPE_QUALITY,
      DEFAULT_PITCH,
      family
    );
  }
  void box(int x, int y, int w, int h, COLORREF color) {
    RECT rect{x, y, x + w, y + h};
    SetDCBrushColor(dc, color);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  }
  void text(
    int x,
    int y,
    int w,
    int h,
    std::wstring_view value,
    COLORREF color,
    UINT align = DT_LEFT,
    HFONT font_handle = nullptr
  ) {
    RECT rect{x, y, x + w, y + h};
    auto old = SelectObject(dc, font_handle ? font_handle : normal);
    SetTextColor(dc, color);
    DrawTextW(
      dc,
      value.data(),
      static_cast<int>(value.size()),
      &rect,
      align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS
    );
    SelectObject(dc, old);
  }
  void button(
    int x,
    int y,
    int w,
    int h,
    std::wstring_view value,
    bool selected = false,
    bool enabled = true
  ) {
    box(x, y, w, h, selected ? kGold : kBorder);
    box(x + 1, y + 1, w - 2, h - 2, selected ? RGB(211, 172, 106) : kDark);
    text(x, y, w, h, value, !enabled ? kMuted : (selected ? kDark : kGold), DT_CENTER);
  }
  void diamond(int x, int y, int r, COLORREF color) {
    for (int i = -r; i <= r; ++i) {
      const int half = r - std::abs(i);
      box(x - half, y + i, half * 2 + 1, 1, color);
    }
  }
  void section(int y, const wchar_t* name) {
    box(kLeft, y, kTrack, 1, kBorder);
    diamond(32, y + 23, 5, kGold);
    diamond(32, y + 23, 2, kBody);
    text(48, y + 6, 200, 34, name, kGold, DT_LEFT, title);
  }
};

int handle_size(int height, int overflow) {
  return std::max(24, height * height / (height + overflow));
}
} // namespace

SIZE EditorPanel::layout(int game_width, int game_height) {
  scale_ = std::min(
    {1.5f,
      std::max(1.0f, game_height / 1200.0f),
      std::max(0.5f, (game_width - 12.0f) / kWidth),
      std::max(0.5f, game_height / 350.0f)}
  );
  height_ =
    std::clamp(static_cast<int>(game_height * .8f / scale_), 220, kHeader + kSummary + kFooter);
  scroll_ = std::clamp(scroll_, 0, max_scroll());
  return {std::lround(scale_ * kWidth), std::lround(scale_ * height_)};
}

int EditorPanel::max_scroll() const {
  return std::max(0, (diagnostics_ ? kExpanded : kSummary) + kHeader + kFooter - height_);
}

bool EditorPanel::title_bar(int x, int y) const {
  return y < kHeader * scale_ && x < 326 * scale_;
}

void EditorPanel::paint(HDC target) {
  const auto width = std::lround(kWidth * scale_);
  const auto height = std::lround(height_ * scale_);
  auto buffer = CreateCompatibleDC(target);
  auto bitmap = CreateCompatibleBitmap(target, width, height);
  if (!buffer || !bitmap) {
    DeleteDC(buffer);
    DeleteObject(bitmap);
    return;
  }
  const auto old = SelectObject(buffer, bitmap);
  {
    Canvas c(buffer, width, height, height_);
    c.box(0, 0, kWidth, height_, kGold);
    c.box(1, 1, kWidth - 2, height_ - 2, kDark);
    c.box(5, 5, kWidth - 10, height_ - 10, kBorder);
    c.box(6, 6, kWidth - 12, height_ - 12, kBody);
    c.diamond(42, 34, 17, kGold);
    c.diamond(42, 34, 15, kBody);
    c.box(33, 30, 19, 10, kGold);
    c.box(34, 31, 17, 8, kDark);
    c.box(35, 27, 15, 2, kGold);
    c.box(41, 32, 3, 4, kGold);
    c.text(73, 5, 243, 57, L"Pirate Hat HUD", kPaper, DT_LEFT, c.title);
    c.text(326, 7, 44, 50, L"×", kPaper, DT_CENTER, c.title);

    const int bottom = height_ - kFooter;
    const int visible = bottom - kHeader;
    c.box(kLeft, kHeader - 1, kTrack, 1, kBorder);
    c.diamond(kWidth / 2, kHeader - 1, 4, kGold);
    const int state = SaveDC(buffer);
    IntersectClipRect(buffer, 10, kHeader, kScrollX, bottom);
    OffsetWindowOrgEx(buffer, 0, scroll_ - kHeader, nullptr);
    const auto numeric =
      [&](Field field, int x, int y, int w, std::wstring value, bool enabled = true) {
        if (editing_ == field) {
          value = input_ + L"|";
        }
        c.box(x, y, w, 31, field == editing_ ? kGold : kBorder);
        c.box(x + 1, y + 1, w - 2, 29, kDark);
        c.text(x + 3, y, w - 6, 31, value, enabled ? kGold : kMuted, DT_CENTER);
      };
    c.section(0, label(L"Indicator", L"Индикатор"));
    c.text(
      165,
      6,
      185,
      34,
      label(L"Drag the icon to move", L"Перетащите значок"),
      kDim,
      DT_RIGHT,
      c.small
    );
    const auto coordinate = [&](Field field, int x, const wchar_t* axis, int value) {
      c.text(x, 52, 22, 31, axis, kGold);
      c.button(x + 21, 52, 29, 31, L"−");
      numeric(field, x + 49, 52, 80, std::to_wstring(value));
      c.button(x + 128, 52, 29, 31, L"+");
    };
    coordinate(Field::x, kLeft, L"X", values.preview.x);
    coordinate(Field::y, 193, L"Y", values.preview.y);

    for (const auto& row : rows()) {
      const auto [field, y, name, unit, min, max, value, available] = row;
      const auto color = available ? kGold : kMuted;
      c.text(kLeft, y, 205, 31, name, available ? kPaper : kMuted);
      wchar_t number[40]{};
      std::swprintf(number, std::size(number), L"%.6g %ls", value, unit);
      numeric(field, 244, y, 106, number, available);
      const int knob = kLeft +
        static_cast<int>(std::lround(kTrack * std::clamp((value - min) / (max - min), 0., 1.)));
      c.box(kLeft, y + 45, kTrack, 4, RGB(81, 80, 68));
      c.box(kLeft, y + 45, knob - kLeft, 4, color);
      c.diamond(knob, y + 47, 9, kDark);
      c.diamond(knob, y + 47, 7, color);
    }
    c.text(kLeft, 223, 220, 35, label(L"Preview", L"Предпросмотр"), kPaper);
    c.button(
      274,
      225,
      76,
      31,
      values.preview.visible ? label(L"On", L"Вкл") : label(L"Off", L"Выкл"),
      values.preview.visible
    );
    c.section(272, label(L"Sound", L"Звук"));
    c.button(
      kLeft,
      453,
      kTrack,
      37,
      values.sound_available
        ? label(L"Test sound", L"Проверить звук")
        : label(L"Sound unavailable", L"Звук недоступен"),
      false,
      values.sound_available
    );
    c.section(506, label(L"Radius", L"Радиус"));
    c.text(
      kLeft,
      608,
      kTrack,
      34,
      values.radius_available
        ? label(L"Applied independently of the HUD", L"Не зависит от видимости HUD")
        : label(
            L"Enable [treasure] in the INI and restart",
            L"Включите [treasure] в INI и перезапустите игру"
          ),
      kDim,
      DT_LEFT,
      c.small
    );
    c.section(kDiagnostics, label(L"Diagnostics", L"Диагностика"));
    c.text(
      211,
      kDiagnostics + 6,
      115,
      34,
      kNames[static_cast<int>(values.level)],
      kDim,
      DT_RIGHT,
      c.small
    );
    c.text(327, kDiagnostics + 6, 23, 34, diagnostics_ ? L"−" : L"+", kGold, DT_RIGHT, c.title);
    if (diagnostics_) {
      const wchar_t* modes[] =
        {label(L"Off", L"Выкл"), label(L"Normal", L"Обычный"), label(L"Detailed", L"Подробный")};
      for (int i = 0; i < 3; i++) {
        c.button(kLeft + i * 110, 698, 104, 35, modes[i], values.level == kModes[i]);
      }
      c.button(kLeft, 749, 158, 36, label(L"Copy log", L"Скопировать лог"));
      c.button(192, 749, 158, 36, label(L"Open folder", L"Открыть папку"));
    }
    RestoreDC(buffer, state);
    const int overflow = max_scroll();
    if (overflow) {
      const int size = handle_size(visible, overflow);
      c.box(kScrollX, kHeader, 3, visible, kBorder);
      c.box(kScrollX - 1, kHeader + scroll_ * (visible - size) / overflow, 5, size, kGold);
    }
    c.box(kLeft, bottom, kTrack, 1, kBorder);
    c.text(15, bottom + 1, 350, 21, message_, kGold, DT_CENTER, c.small);
    c.text(17, bottom + 23, 102, 34, label(L"Reset", L"Сбросить"), kDim, DT_CENTER);
    c.text(123, bottom + 23, 104, 34, label(L"Cancel", L"Отмена"), kPaper, DT_CENTER);
    c.button(235, bottom + 21, 115, 38, label(L"Apply", L"Применить"), true);
  }
  SetMapMode(buffer, MM_TEXT);
  BitBlt(target, 0, 0, width, height, buffer, 0, 0, SRCCOPY);
  SelectObject(buffer, old);
  DeleteObject(bitmap);
  DeleteDC(buffer);
}

std::array<EditorPanel::Row, 5> EditorPanel::rows() const {
  const auto ms = label(L"ms", L"мс");
  return {{
    {Field::scale,
      100,
      label(L"Scale", L"Масштаб"),
      L"%",
      25,
      400,
      std::round(values.preview.scale * 100.),
      true},
    {Field::delay,
      162,
      label(L"Return delay", L"Задержка"),
      ms,
      0,
      60000,
      static_cast<double>(values.delay_ms),
      true},
    {Field::volume,
      316,
      label(L"Volume", L"Громкость"),
      L"%",
      0,
      100,
      static_cast<double>(values.volume),
      values.sound_available},
    {Field::cooldown,
      382,
      label(L"Cooldown", L"Интервал"),
      ms,
      0,
      60000,
      static_cast<double>(values.cooldown_ms),
      values.sound_available},
    {Field::radius,
      550,
      label(L"Detection range", L"Дальность"),
      label(L"m", L"м"),
      1,
      1000,
      values.radius,
      values.radius_available},
  }};
}

void EditorPanel::set(Field field, double value) {
  const int integer = static_cast<int>(
    std::round(std::clamp(value, static_cast<double>(INT_MIN), static_cast<double>(INT_MAX)))
  );
  switch (field) {
  case Field::x:
    values.preview.x = integer;
    break;
  case Field::y:
    values.preview.y = integer;
    break;
  case Field::scale:
    values.preview.scale = std::clamp(integer, 25, 400) / 100.0f;
    break;
  case Field::delay:
    values.delay_ms = std::clamp(integer, 0, 60000);
    break;
  case Field::volume:
    values.volume = std::clamp(integer, 0, 100);
    break;
  case Field::cooldown:
    values.cooldown_ms = std::clamp(integer, 0, 60000);
    break;
  case Field::radius:
    values.radius = static_cast<float>(std::clamp(value, 1., 1000.));
    break;
  default:
    break;
  }
}

void EditorPanel::commit_input() {
  if (editing_ != Field::none && !input_.empty()) {
    wchar_t* end = nullptr;
    const auto number = std::wcstod(input_.c_str(), &end);
    if (!*end && std::isfinite(number)) {
      set(editing_, number);
    }
  }
  editing_ = Field::none;
  input_.clear();
}

void EditorPanel::character(wchar_t key) {
  if (editing_ == Field::none) {
    return;
  }
  if (key == L'\r' || key == L'\t') {
    commit_input();
  } else if (key == L'\b') {
    if (!input_.empty()) {
      input_.pop_back();
    }
  } else if (input_.size() < 11) {
    if (key >= L'0' && key <= L'9') {
      input_ += key;
    } else if (key == L'-' && input_.empty() && (editing_ == Field::x || editing_ == Field::y)) {
      input_ += key;
    } else if (
      (key == L'.' || key == L',') && editing_ == Field::radius && !input_.contains(L'.')
    ) {
      input_ += L'.';
    }
  }
}

void EditorPanel::press(int x, int y) {
  message_.clear();
  commit_input();
  dragging_ = Field::none;
  if (x < 0 || y < 0) {
    return;
  }
  x = static_cast<int>(x / scale_);
  y = static_cast<int>(y / scale_);
  if (y < kHeader) {
    if (x >= 326) {
      action = EditorAction::cancel;
    }
    return;
  }
  const int bottom = height_ - kFooter;
  if (y >= bottom) {
    if (y < bottom + 18 || y > bottom + 62) {
      return;
    }
    if (x < 120) {
      const EditorValues defaults;
      values.preview = defaults.preview;
      values.preview.visible = true;
      values.delay_ms = defaults.delay_ms;
      if (values.sound_available) {
        values.volume = defaults.volume;
        values.cooldown_ms = defaults.cooldown_ms;
      }
      if (values.radius_available) {
        values.radius = defaults.radius;
      }
      values.level = defaults.level;
    } else if (x < 230) {
      action = EditorAction::cancel;
    } else {
      action = EditorAction::apply;
    }
    return;
  }
  if (x >= kScrollX - 5 && max_scroll()) {
    dragging_ = Field::scroll;
    const auto visible = bottom - kHeader;
    const auto size = handle_size(visible, max_scroll());
    drag_offset_ = y - kHeader - scroll_ * (visible - size) / max_scroll();
    if (drag_offset_ < 0 || drag_offset_ >= size) {
      drag_offset_ = size / 2;
    }
    drag(static_cast<int>(x * scale_), static_cast<int>(y * scale_));
    return;
  }
  y += scroll_ - kHeader;
  if (x < kLeft - 8 || x > kRight + 8) {
    return;
  }
  if (y >= 51 && y <= 84) {
    const bool horizontal = x < 190;
    const Field field = horizontal ? Field::x : Field::y;
    const int offset = x - (horizontal ? kLeft : 193);
    const double current = horizontal ? values.preview.x : values.preview.y;
    if (offset >= 49 && offset < 128) {
      editing_ = field;
    } else if (offset >= 21 && offset <= 157) {
      set(field, current + (offset < 49 ? -1 : 1));
    }
    return;
  }
  for (const auto& row : rows()) {
    if (!row.available) {
      continue;
    }
    if (y >= row.y && y < row.y + 32 && x >= 244) {
      editing_ = row.field;
      return;
    }
    if (y >= row.y + 34 && y <= row.y + 60) {
      dragging_ = row.field;
      drag(static_cast<int>(x * scale_), 0);
      return;
    }
  }
  if (y >= 225 && y <= 258) {
    values.preview.visible = !values.preview.visible;
  } else if (y >= 453 && y <= 490 && values.sound_available) {
    action = EditorAction::test_sound;
  } else if (y >= kDiagnostics && y < 698) {
    diagnostics_ = !diagnostics_;
    scroll_ = max_scroll();
  } else if (diagnostics_ && y >= 698 && y <= 733) {
    values.level = kModes[std::clamp((x - kLeft) / 110, 0, 2)];
  } else if (diagnostics_ && y >= 749 && y <= 785) {
    action = x < 189 ? EditorAction::copy_log : EditorAction::open_folder;
  }
}

void EditorPanel::drag(int x, int y) {
  if (dragging_ == Field::scroll) {
    const int visible = height_ - kHeader - kFooter;
    const int travel = visible - handle_size(visible, max_scroll());
    if (travel > 0) {
      const auto offset =
        std::clamp(static_cast<int>(y / scale_) - kHeader - drag_offset_, 0, travel);
      scroll_ = offset * max_scroll() / travel;
    }
    return;
  }
  for (const auto& row : rows()) {
    if (row.field == dragging_) {
      const double fraction =
        std::clamp((x / static_cast<double>(scale_) - kLeft) / kTrack, 0., 1.);
      auto number = row.min + fraction * (row.max - row.min);
      if (row.field == Field::delay || row.field == Field::cooldown) {
        number = std::round(number / 100) * 100;
      }
      if (row.field == Field::radius) {
        number = std::round(number);
      }
      set(row.field, number);
      break;
    }
  }
}

void EditorPanel::release() {
  dragging_ = Field::none;
}

void EditorPanel::wheel(int delta) {
  commit_input();
  scroll_ = std::clamp(scroll_ - delta * 60 / WHEEL_DELTA, 0, max_scroll());
}

void EditorPanel::feedback(EditorMessage message) {
  switch (message) {
  case EditorMessage::save_failed:
    message_ = label(
      L"INI changed or unavailable. Edits kept.",
      L"INI изменён или недоступен. Черновик сохранён."
    );
    break;
  case EditorMessage::logging_failed:
    message_ = label(L"INI saved. Logging unavailable.", L"INI сохранён. Лог недоступен.");
    break;
  case EditorMessage::copied:
    message_ = label(L"Log copied", L"Лог скопирован");
    break;
  case EditorMessage::copy_failed:
    message_ = label(L"Cannot copy the current log", L"Не удалось скопировать лог");
    break;
  case EditorMessage::folder_failed:
    message_ = label(L"Cannot open the log folder", L"Не удалось открыть папку");
    break;
  case EditorMessage::muted:
    message_ = label(L"Sound muted or unavailable", L"Звук выключен или недоступен");
    break;
  }
}
} // namespace phi::render
