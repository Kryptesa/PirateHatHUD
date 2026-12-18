#include "render/editor_panel.hpp"
#include "render/icon_draw_data.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <climits>
#include <numbers>

namespace phi::render {
namespace {
constexpr float kWidth = 382;
constexpr float kHeader = 66;
constexpr float kFooter = 72;
constexpr float kSummary = 702;
constexpr float kExpanded = 807;
constexpr float kLeft = 29;
constexpr float kRight = kWidth - kLeft;
constexpr float kTrack = kRight - kLeft;
constexpr float kFieldWidth = 106;
constexpr float kFieldX = kRight - kFieldWidth;
constexpr float kFieldHeight = 31;
constexpr float kText = 17;
constexpr float kSmall = 15;
constexpr float kHeading = 20;

constexpr auto kPaper = IM_COL32(240, 234, 217, 255);
constexpr auto kGold = IM_COL32(231, 192, 124, 255);
constexpr auto kBright = IM_COL32(255, 218, 147, 255);
constexpr auto kDim = IM_COL32(200, 197, 181, 255);
constexpr auto kBorder = IM_COL32(132, 112, 80, 255);
constexpr auto kDark = IM_COL32(13, 18, 20, 255);
constexpr auto kBody = IM_COL32(21, 27, 30, 255);
constexpr auto kHover = IM_COL32(49, 45, 37, 255);
constexpr auto kMuted = IM_COL32(132, 133, 127, 255);
constexpr float kIconPadding = 8.f;

void draw_icon_frame(const IconRect& icon, bool hovered, bool dragging) {
  const ImVec2 min{icon.left - kIconPadding, icon.top - kIconPadding};
  const ImVec2 max{icon.right + kIconPadding, icon.bottom + kIconPadding};
  auto* draw = ImGui::GetBackgroundDrawList();
  const auto shadow = IM_COL32(8, 10, 12, 210);
  if (hovered || dragging) {
    const float width = dragging ? 3.f : 2.f;
    draw->AddRect(min, max, shadow, 2.f, width + 2);
    draw->AddRect(min, max, dragging ? kBright : kGold, 2.f, width);
    return;
  }

  // Quiet corner marks keep the preview readable on both light and dark scenery.
  for (const float x : {min.x, max.x}) {
    for (const float y : {min.y, max.y}) {
      const ImVec2 corner[] =
        {{x + (x == min.x ? 8.f : -8.f), y}, {x, y}, {x, y + (y == min.y ? 8.f : -8.f)}};
      draw->AddPolyline(corner, 3, shadow, 4.f, ImDrawFlags_None);
      draw->AddPolyline(corner, 3, kGold, 2.f, ImDrawFlags_None);
    }
  }
}

float panel_scale(ImVec2 display) {
  // A finite set of sizes bounds the font atlas even during continuous resize.
  if (display.x < kWidth + 12 || display.y < 540) {
    return .75f;
  }
  for (const float scale : {2.f, 1.5f, 1.25f}) {
    if (display.y >= scale * 1080 && display.x >= scale * kWidth + 12) {
      return scale;
    }
  }
  return 1;
}

struct Canvas {
  ImVec2 origin;
  float scale;
  ImDrawList* draw = ImGui::GetWindowDrawList();

  ImVec2 point(float x, float y) const {
    return {std::round(origin.x + scale * x), std::round(origin.y + scale * y)};
  }

  ImVec2 size(float x, float y, float w, float h) const {
    const auto a = point(x, y);
    const auto b = point(x + w, y + h);
    return {b.x - a.x, b.y - a.y};
  }

  // Snap the outer edges first. Scaling a logical one-unit inset independently
  // produces alternating one- and two-pixel borders at 125% and 150%.
  void outline(float x, float y, float w, float h, ImU32 color, bool sides = true) const {
    const auto a = point(x, y);
    const auto b = point(x + w, y + h);
    draw->AddRectFilled(a, {b.x, a.y + 1}, color);
    draw->AddRectFilled({a.x, b.y - 1}, b, color);
    if (sides) {
      draw->AddRectFilled({a.x, a.y + 1}, {a.x + 1, b.y - 1}, color);
      draw->AddRectFilled({b.x - 1, a.y + 1}, {b.x, b.y - 1}, color);
    }
  }

  void divider(float y) const {
    const auto start = point(kLeft, y);
    draw->AddRectFilled(start, {point(kRight, y).x, start.y + 1}, kBorder);
  }

  void box(float x, float y, float w, float h, ImU32 color) const {
    draw->AddRectFilled(point(x, y), point(x + w, y + h), color);
  }

  void diamond(float x, float y, float radius, ImU32 color) const {
    draw->AddQuadFilled(
      point(x, y - radius),
      point(x + radius, y),
      point(x, y + radius),
      point(x - radius, y),
      color
    );
  }

  void text(
    float x,
    float center_y,
    const char* value,
    ImU32 color,
    float font_size = kText,
    float align = 0
  ) const {
    ImGui::PushFont(nullptr, std::round(font_size * scale));
    const auto extent = ImGui::CalcTextSize(value);
    auto p = point(x, center_y);
    p.x -= std::round(extent.x * align);
    p.y -= std::round(extent.y / 2);
    draw->AddText(p, color, value);
    ImGui::PopFont();
  }

  bool hit(const char* id, float x, float y, float w, float h) const {
    ImGui::SetCursorScreenPos(point(x, y));
    return ImGui::InvisibleButton(id, size(x, y, w, h));
  }

  ImU32 button_face(float x, float y, float w, float h, bool selected = false) const {
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
    const auto gold = hot ? kBright : kGold;
    box(x, y, w, h, selected ? gold : (hot ? kHover : kDark));
    outline(x, y, w, h, selected || hot ? gold : kBorder);
    return selected ? kDark : gold;
  }

  void plus_minus(float x, float y, bool plus, ImU32 color) const {
    const auto p = point(x, y);
    const float arm = std::round(5 * scale);
    draw->AddRectFilled({p.x - arm, p.y - 1}, {p.x + arm, p.y + 1}, color);
    if (plus) {
      draw->AddRectFilled({p.x - 1, p.y - arm}, {p.x + 1, p.y + arm}, color);
    }
  }

  bool button(
    const char* caption,
    float x,
    float y,
    float w,
    float h,
    bool selected = false,
    bool enabled = true
  ) const {
    ImGui::BeginDisabled(!enabled);
    const bool clicked = hit(caption, x, y, w, h);
    const auto color = button_face(x, y, w, h, selected);
    text(x + w / 2, y + h / 2, caption, enabled ? color : kMuted, kText, .5f);
    ImGui::EndDisabled();
    return clicked;
  }

  void heading(float center, const char* title) const {
    diamond(kLeft + 6, center, 6, kGold);
    diamond(kLeft + 6, center, 3, kBody);
    text(kLeft + 22, center, title, kGold, kHeading);
  }

  template <typename T>
  bool number(
    float x,
    float y,
    float w,
    T& value,
    double min,
    double max,
    const char* unit = nullptr
  ) const {
    char buffer[32]{};
    std::to_chars(buffer, buffer + sizeof(buffer) - 1, value);
    box(x, y, w, kFieldHeight, kDark);
    const auto bounds = size(x, y, w, kFieldHeight);
    const auto start = point(x, y);
    const float padding = std::floor((bounds.y - ImGui::GetFontSize()) / 2);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {std::round(8 * scale), padding});
    ImGui::SetCursorScreenPos(start);
    ImGui::SetNextItemWidth(bounds.x - (unit ? std::round(29 * scale) : 0));
    const bool changed = ImGui::InputText(
      "##number",
      buffer,
      sizeof(buffer),
      ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsDecimal
    );
    const bool active = ImGui::IsItemActive() || ImGui::IsItemHovered();
    ImGui::PopStyleVar();
    // The adjacent step buttons supply the two vertical dividers for X and Y.
    outline(x, y, w, kFieldHeight, active ? kGold : kBorder, unit != nullptr);
    if (unit) {
      text(x + w - 8, y + kFieldHeight / 2, unit, kDim, kSmall, 1);
    }
    if (!changed) {
      return false;
    }

    auto* end = std::find(buffer, buffer + sizeof(buffer), '\0');
    std::replace(buffer, end, ',', '.');
    double parsed = 0;
    const auto result = std::from_chars(buffer, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(parsed)) {
      return false;
    }
    value = static_cast<T>(std::clamp(parsed, min, max));
    return true;
  }

  void coordinate(const char* axis, float x, int& value) const {
    ImGui::PushID(axis);
    constexpr float center = 52 + kFieldHeight / 2;
    const auto step = [&](float left, bool plus) {
      const bool clicked = hit(plus ? "+" : "-", left, 52, 28, kFieldHeight);
      const auto color = button_face(left, 52, 28, kFieldHeight);
      plus_minus(left + 14, center, plus, color);
      return clicked;
    };
    text(x, center, axis, kGold);
    if (step(x + 21, false) && value > INT_MIN) {
      --value;
    }
    number(x + 49, 52, 80, value, INT_MIN, INT_MAX);
    if (step(x + 129, true) && value < INT_MAX) {
      ++value;
    }
    ImGui::PopID();
  }

  template <typename T>
  bool slider(
    float y,
    const char* name,
    const char* unit,
    T& value,
    int min,
    int max,
    int step = 1,
    bool enabled = true
  ) const {
    ImGui::PushID(name);
    ImGui::BeginDisabled(!enabled);
    text(kLeft, y + kFieldHeight / 2, name, enabled ? kPaper : kMuted);
    bool changed = number(kFieldX, y, kFieldWidth, value, min, max, unit);
    constexpr float start = kLeft + 8;
    constexpr float length = kTrack - 16;
    hit("##slider", kLeft, y + 34, kTrack, 26);
    if (ImGui::IsItemActive()) {
      const float left = point(start, y).x;
      const float width = point(start + length, y).x - left;
      const auto dx = ImGui::GetIO().MousePos.x - left;
      const double fraction = std::clamp(dx / width, 0.f, 1.f);
      value = static_cast<T>(min + std::round(fraction * (max - min) / step) * step);
      changed = true;
    }
    const auto color = enabled ? (ImGui::IsItemHovered() ? kBright : kGold) : kMuted;
    const auto fraction = std::clamp((static_cast<float>(value) - min) / (max - min), 0.f, 1.f);
    // The line spans the full row. Only the diamond's travel is inset.
    box(kLeft, y + 45, kTrack, 4, IM_COL32(81, 80, 68, 255));
    box(kLeft, y + 45, kTrack * fraction, 4, color);
    const float center = start + length * fraction;
    diamond(center, y + 47, 10, kDark);
    diamond(center, y + 47, 8, color);
    ImGui::EndDisabled();
    ImGui::PopID();
    return changed;
  }
};

void reset(EditorValues& values) {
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
}

void settings(const Canvas& c, EditorValues& values, EditorAction& action) {
  auto& hud = values.preview;
  c.heading(23, "Indicator");
  c.text(kRight, 23, "Drag the icon to move", kDim, kSmall, 1);
  c.coordinate("X", kLeft, hud.x);
  c.coordinate("Y", kRight - 157, hud.y);
  int percent = static_cast<int>(std::round(hud.scale * 100));
  if (c.slider(100, "Scale", "%", percent, 25, 400)) {
    hud.scale = percent / 100.f;
  }
  c.slider(162, "Return delay", "ms", values.delay_ms, 0, 60000, 100);
  c.text(kLeft, 225 + kFieldHeight / 2, "Preview", kPaper);
  const char* preview = hud.visible ? "On" : "Off";
  ImGui::PushID("preview");
  if (c.button(preview, kFieldX, 225, kFieldWidth, kFieldHeight, hud.visible)) {
    hud.visible = !hud.visible;
  }
  ImGui::PopID();

  c.divider(272);
  c.heading(272 + 23, "Sound");
  const bool sound = values.sound_available;
  c.slider(316, "Volume", "%", values.volume, 0, 100, 1, sound);
  c.slider(382, "Cooldown", "ms", values.cooldown_ms, 0, 60000, 100, sound);
  const auto test = sound ? "Test sound" : "Sound unavailable";
  if (c.button(test, kLeft, 453, kTrack, 37, false, sound)) {
    action = EditorAction::test_sound;
  }

  c.divider(506);
  c.heading(506 + 23, "Radius");
  c.slider(550, "Detection range", "m", values.radius, 1, 1000, 1, values.radius_available);
  const auto hint = values.radius_available
    ? "Applied independently of the HUD"
    : "Enable [treasure] in the INI and restart";
  c.text(kLeft, 625, hint, kDim, kSmall);
}

const char* mode_label(LogLevel level) {
  switch (level) {
  case LogLevel::off:
    return "Off";
  case LogLevel::info:
    return "Normal";
  case LogLevel::debug:
    return "Detailed";
  case LogLevel::trace:
    return "Trace";
  case LogLevel::warn:
    return "Warnings";
  case LogLevel::error:
    return "Errors";
  }
  return "";
}

bool diagnostics_row(const Canvas& c, LogLevel level, float reveal) {
  constexpr float padding = 10;
  constexpr float row_height = kFieldHeight + 2 * padding;
  constexpr float row_top = kSummary - row_height;
  constexpr float center = row_top + row_height / 2;
  const bool clicked = c.hit("##diagnostics", kLeft, row_top, kTrack, row_height);
  const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
  // Keep the one-pixel divider outside the row, just like the footer divider.
  c.divider(row_top - 1 / c.scale);
  if (hot) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    c.box(kLeft, row_top, kTrack, row_height, kHover);
  }

  const auto color = hot ? kBright : kGold;
  const auto p = c.point(kLeft + 8, center);
  const float angle = reveal * std::numbers::pi_v<float> / 2;
  const float dx = std::cos(angle) * c.scale;
  const float dy = std::sin(angle) * c.scale;
  const auto rotate = [&](float x, float y) {
    return ImVec2{p.x + x * dx - y * dy, p.y + x * dy + y * dx};
  };
  const ImVec2 points[] = {rotate(-3, -6), rotate(3, 0), rotate(-3, 6)};
  c.draw->AddPolyline(points, 3, color, 2.2f * c.scale, ImDrawFlags_None);
  c.text(kLeft + 22, center, "Diagnostics", color, kHeading);
  c.text(kRight - 8, center, mode_label(level), kDim, kText, 1);
  return clicked;
}

void diagnostics_controls(const Canvas& c, EditorValues& values, EditorAction& action) {
  const auto mode = [&](float x, LogLevel level) {
    if (c.button(mode_label(level), x, kSummary, 104, 35, values.level == level)) {
      values.level = level;
    }
  };
  mode(kLeft, LogLevel::off);
  mode(kLeft + 110, LogLevel::info);
  mode(kRight - 104, LogLevel::debug);
  if (c.button("Copy log", kLeft, 749, 158, 36)) {
    action = EditorAction::copy_log;
  }
  if (c.button("Open folder", kRight - 158, 749, 158, 36)) {
    action = EditorAction::open_folder;
  }
}

const char* feedback_text(EditorMessage message) {
  switch (message) {
  case EditorMessage::save_failed:
    return "INI changed or unavailable. Edits kept.";
  case EditorMessage::logging_failed:
    return "INI saved. Logging unavailable.";
  case EditorMessage::copied:
    return "Log copied";
  case EditorMessage::copy_failed:
    return "Cannot copy the current log";
  case EditorMessage::folder_failed:
    return "Cannot open the log folder";
  case EditorMessage::muted:
    return "Sound muted or unavailable";
  }
  return "";
}

void header(const Canvas& c, float height, ImVec2& position, EditorAction& action) {
  c.box(0, 0, kWidth, height, kDark);
  c.outline(1, 1, kWidth - 2, height - 2, kGold);
  c.box(5, 5, kWidth - 10, height - 10, kBody);
  c.outline(5, 5, kWidth - 10, height - 10, kBorder);
  c.diamond(42, 34, 19, kGold);
  c.diamond(42, 34, 17, kBody);
  c.box(32, 31, 20, 10, kGold);
  c.box(33, 32, 18, 8, kDark);
  c.box(34, 27, 16, 3, kGold);
  c.box(40, 32, 4, 4, kGold);
  c.text(73, 33, "Pirate Hat HUD", kPaper, 22);
  c.divider(kHeader - 1);
  c.diamond(kWidth / 2, kHeader - 1, 4, kGold);

  c.hit("##title", 6, 6, 320, 58);
  if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
  }
  if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
    const auto delta = ImGui::GetIO().MouseDelta;
    position.x += delta.x;
    position.y += delta.y;
  }
  if (c.hit("##close", 326, 7, 44, 50)) {
    action = EditorAction::cancel;
  }
  const auto cross = ImGui::IsItemHovered() ? kBright : kPaper;
  c.draw->AddLine(c.point(342, 27), c.point(354, 39), cross, 1.5f * c.scale);
  c.draw->AddLine(c.point(342, 39), c.point(354, 27), cross, 1.5f * c.scale);
}

void footer(
  const Canvas& c,
  float y,
  EditorValues& values,
  std::optional<EditorMessage> message,
  EditorAction& action
) {
  c.divider(y);
  if (message) {
    c.text(kWidth / 2, y + 11, feedback_text(*message), kGold, kSmall, .5f);
  }
  if (c.button("Reset", kLeft, y + 21, 104, 38)) {
    reset(values);
  }
  if (c.button("Cancel", kLeft + 110, y + 21, 104, 38)) {
    action = EditorAction::cancel;
  }
  if (c.button("Apply", kRight - 104, y + 21, 104, 38, true)) {
    action = EditorAction::apply;
  }
}
} // namespace

bool EditorPanel::drag_icon(ImVec2 panel_size, ImVec2 mouse, bool pressed, bool down) {
  auto& hud = values.preview;
  if (!hud.visible || !ImGui::IsMousePosValid(&mouse)) {
    dragging_icon_ = false;
    return false;
  }
  const auto icon = icon_rect(hud, display_.y);
  const bool over_panel = mouse.x >= position_.x &&
    mouse.x < position_.x + panel_size.x &&
    mouse.y >= position_.y &&
    mouse.y < position_.y + panel_size.y;
  const bool over_icon = !over_panel &&
    mouse.x >= icon.left - kIconPadding &&
    mouse.x <= icon.right + kIconPadding &&
    mouse.y >= icon.top - kIconPadding &&
    mouse.y <= icon.bottom + kIconPadding;

  if (over_icon && pressed) {
    dragging_icon_ = true;
    icon_offset_ = {mouse.x - hud.x, mouse.y - hud.y};
  }
  if (over_icon || dragging_icon_) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
  }
  if (!dragging_icon_) {
    return over_icon;
  }
  // A release can carry the last movement since the previous frame.
  dragging_icon_ = down;
  const auto side = std::ceil(icon.right - icon.left);
  const float max_x = std::max(0.f, display_.x - side);
  const float max_y = std::max(1.f, display_.y - side);
  const float y = std::round(mouse.y - icon_offset_.y);
  hud.x = static_cast<int>(std::clamp(std::round(mouse.x - icon_offset_.x), 0.f, max_x));
  hud.y = static_cast<int>(hud.y < 0 ? std::clamp(y, -max_y, -1.f) : std::clamp(y, 0.f, max_y));
  return !over_panel;
}

float EditorPanel::animate_diagnostics(
  float collapsed,
  float expanded,
  float viewport,
  bool resized
) {
  const auto& io = ImGui::GetIO();
  if (resized) {
    transition_ = 1.f;
    scroll_from_.reset();
    ImGui::SetNextWindowScroll({0, 0});
  }
  if (io.MouseWheel != 0 || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    scroll_from_.reset();
  }

  transition_ = std::min(1.f, transition_ + io.DeltaTime / .15f);
  const float t = transition_ * transition_ * (3 - 2 * transition_);
  const float reveal = std::lerp(reveal_from_, diagnostics_ ? 1.f : 0.f, t);
  // Shrink the scroll range gradually as well, or ImGui clamps it in one frame on close.
  ImGui::SetNextWindowContentSize({0, std::round(std::lerp(collapsed, expanded, reveal))});
  if (scroll_from_) {
    const float limit = (diagnostics_ ? expanded : collapsed) - viewport;
    const float target = diagnostics_ ? limit : std::min(*scroll_from_, limit);
    ImGui::SetNextWindowScroll({0, std::round(std::lerp(*scroll_from_, target, t))});
    if (transition_ == 1.f) {
      scroll_from_.reset();
    }
  }
  return reveal;
}

EditorAction EditorPanel::draw() {
  const auto display = ImGui::GetIO().DisplaySize;
  const auto scale = panel_scale(display);
  const float height = std::min(kHeader + kSummary + kFooter, std::floor(.8f * display.y / scale));
  if (height < kHeader + kFooter + 40 || display.x < kWidth * scale) {
    return EditorAction::cancel;
  }
  const ImVec2 size{std::round(scale * kWidth), std::round(scale * height)};
  if (!opened_frame_) {
    opened_frame_ = ImGui::GetFrameCount();
  }
  const bool resized = display.x != display_.x || display.y != display_.y;
  if (resized) {
    display_ = display;
    position_ = {display.x - size.x - 24, (display.y - size.y) / 2};
    dragging_icon_ = false;
  }
  position_.x = std::clamp(position_.x, 0.f, display.x - size.x);
  position_.y = std::clamp(position_.y, 0.f, display.y - size.y);
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    message_.reset();
  }
  const bool icon_hovered =
    drag_icon(size, ImGui::GetIO().MousePos, ImGui::IsMouseClicked(0), ImGui::IsMouseDown(0));

  ImGui::PushFont(nullptr, std::round(kText * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8 * scale);
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0);
  ImGui::PushStyleColor(ImGuiCol_Text, kGold);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, kDark);
  ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, kBorder);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, kDark);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, kBorder);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, kGold);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, kBright);
  ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputText, false);

  EditorAction action = EditorAction::none;
  constexpr auto flags = ImGuiWindowFlags_NoDecoration |
    ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings |
    ImGuiWindowFlags_NoBackground;
  ImGui::SetNextWindowPos(position_);
  ImGui::SetNextWindowSize(size);
  if (ImGui::Begin("##PirateHatHUD", nullptr, flags)) {
    const Canvas panel{ImGui::GetWindowPos(), scale};
    header(panel, height, position_, action);
    const float bottom = height - kFooter;
    ImGui::SetCursorScreenPos(panel.point(10, kHeader));
    // Measure both heights from the same snapped edge to avoid a spurious scrollbar.
    const float collapsed = panel.size(10, kHeader, kWidth - 20, kSummary).y;
    const float expanded = panel.size(10, kHeader, kWidth - 20, kExpanded).y;
    const auto body_size = panel.size(10, kHeader, kWidth - 20, bottom - kHeader);
    const float reveal = animate_diagnostics(collapsed, expanded, body_size.y, resized);
    if (ImGui::BeginChild("settings", body_size, 0, ImGuiWindowFlags_NoBackground)) {
      const ImVec2 origin{panel.origin.x, ImGui::GetCursorScreenPos().y};
      // InputText can hold an unsubmitted edit across a close and immediate reopen.
      ImGui::PushID(opened_frame_);
      const Canvas body{origin, scale};
      settings(body, values, action);
      if (diagnostics_row(body, values.level, reveal)) {
        diagnostics_ = !diagnostics_;
        transition_ = 0.f;
        reveal_from_ = reveal;
        scroll_from_ = ImGui::GetScrollY();
      }
      if (reveal > 0) {
        ImGui::BeginDisabled(!diagnostics_);
        diagnostics_controls(body, values, action);
        ImGui::EndDisabled();
      }
      ImGui::PopID();
    }
    ImGui::EndChild();
    footer(panel, bottom, values, message_, action);
  }
  ImGui::End();
  if (values.preview.visible) {
    draw_icon_frame(icon_rect(values.preview, display_.y), icon_hovered, dragging_icon_);
  }
  ImGui::PopItemFlag();
  ImGui::PopStyleColor(7);
  ImGui::PopStyleVar(3);
  ImGui::PopFont();
  return action;
}

void EditorPanel::preview_at(ImVec2 origin, ImVec2 size, const editor_input::InputEvents& events) {
  display_ = ImGui::GetIO().DisplaySize;
  position_ = origin;
  for (const auto& event : events) {
    using Edge = editor_input::InputEvent::Kind;
    if (event.kind == Edge::press || event.kind == Edge::release) {
      const bool pressed = event.kind == Edge::press;
      drag_icon(size, {event.x, event.y}, pressed, pressed);
    }
  }
  const bool hovered = drag_icon(size, ImGui::GetIO().MousePos, false, dragging_icon_);
  if (values.preview.visible) {
    const auto icon = icon_rect(values.preview, display_.y);
    constexpr float pad = kIconPadding + 4.f; // Include the antialiased outer stroke.
    draw_outside_panel(
      {icon.left - pad, icon.top - pad, icon.right + pad, icon.bottom + pad},
      {origin.x, origin.y, origin.x + size.x, origin.y + size.y},
      [&] { draw_icon_frame(icon, hovered, dragging_icon_); }
    );
  }
}

void EditorPanel::reset_values() {
  reset(values);
}

const char* EditorPanel::level_label() const {
  return mode_label(values.level);
}

const char* EditorPanel::take_message_text() {
  const auto* text = message_ ? feedback_text(*message_) : nullptr;
  message_.reset();
  return text;
}

void EditorPanel::feedback(EditorMessage message) {
  message_ = message;
}
} // namespace phi::render
