#include "render/editor_panel.hpp"
#include "render/icon_rect.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <climits>

namespace phi::render {
namespace {
constexpr float kWidth = 382;
constexpr float kHeader = 66;
constexpr float kFooter = 72;
constexpr float kSummary = 702;
constexpr float kExpanded = 807;
constexpr float kLeft = 26;
constexpr float kRight = 350;
constexpr float kTrack = kRight - kLeft;

constexpr auto kPaper = IM_COL32(240, 234, 217, 255);
constexpr auto kGold = IM_COL32(231, 192, 124, 255);
constexpr auto kBright = IM_COL32(255, 218, 147, 255);
constexpr auto kDim = IM_COL32(181, 179, 164, 255);
constexpr auto kBorder = IM_COL32(107, 93, 66, 255);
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
    return {origin.x + scale * x, origin.y + scale * y};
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
    float size = 16,
    float align = 0
  ) const {
    ImGui::PushFont(nullptr, size * scale);
    const auto extent = ImGui::CalcTextSize(value);
    const auto p = point(x, center_y);
    draw->AddText({p.x - extent.x * align, p.y - extent.y / 2}, color, value);
    ImGui::PopFont();
  }

  bool hit(const char* id, float x, float y, float w, float h) const {
    ImGui::SetCursorScreenPos(point(x, y));
    return ImGui::InvisibleButton(id, {w * scale, h * scale});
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
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
    const auto gold = hot ? kBright : kGold;
    box(x, y, w, h, selected || hot ? gold : kBorder);
    box(x + 1, y + 1, w - 2, h - 2, selected ? gold : (hot ? kHover : kDark));
    text(x + w / 2, y + h / 2, caption, enabled ? (selected ? kDark : gold) : kMuted, 16, .5f);
    ImGui::EndDisabled();
    return clicked;
  }

  bool link(const char* caption, float x, float y, float w, ImU32 color) const {
    const bool clicked = hit(caption, x, y, w, 38);
    text(x + w / 2, y + 19, caption, ImGui::IsItemHovered() ? kBright : color, 16, .5f);
    return clicked;
  }

  void section(float y, const char* title) const {
    if (y > 0) {
      box(kLeft, y, kTrack, 1, kBorder);
    }
    diamond(32, y + 23, 6, kGold);
    diamond(32, y + 23, 3, kBody);
    text(48, y + 23, title, kGold, 20);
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
    box(x, y, w, 31, kDark);
    ImGui::SetCursorScreenPos(point(x, y));
    ImGui::SetNextItemWidth((unit ? w - 29 : w) * scale);
    const bool changed = ImGui::InputText(
      "##number",
      buffer,
      sizeof(buffer),
      ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsDecimal
    );
    const bool active = ImGui::IsItemActive() || ImGui::IsItemHovered();
    draw->AddRect(point(x, y), point(x + w, y + 31), active ? kGold : kBorder);
    if (unit) {
      text(x + w - 8, y + 15, unit, kDim, 14, 1);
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
    text(x, 67, axis, kGold);
    if (button("-", x + 21, 52, 29, 31) && value > INT_MIN) {
      --value;
    }
    number(x + 49, 52, 80, value, INT_MIN, INT_MAX);
    if (button("+", x + 128, 52, 29, 31) && value < INT_MAX) {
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
    text(kLeft, y + 15, name, enabled ? kPaper : kMuted);
    bool changed = number(244, y, 106, value, min, max, unit);
    hit("##slider", kLeft - 8, y + 34, kTrack + 16, 26);
    if (ImGui::IsItemActive()) {
      const auto dx = ImGui::GetIO().MousePos.x - point(kLeft, 0).x;
      const double fraction = std::clamp(dx / (scale * kTrack), 0.f, 1.f);
      value = static_cast<T>(min + std::round(fraction * (max - min) / step) * step);
      changed = true;
    }
    const auto color = enabled ? (ImGui::IsItemHovered() ? kBright : kGold) : kMuted;
    const auto fraction = (static_cast<float>(value) - min) / (max - min);
    const float filled = kTrack * std::clamp(fraction, 0.f, 1.f);
    box(kLeft, y + 45, kTrack, 4, IM_COL32(81, 80, 68, 255));
    box(kLeft, y + 45, filled, 4, color);
    diamond(kLeft + filled, y + 47, 10, kDark);
    diamond(kLeft + filled, y + 47, 8, color);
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

void settings(const Canvas& c, EditorValues& values, bool& diagnostics, EditorAction& action) {
  auto& hud = values.preview;
  c.section(0, "Indicator");
  c.text(kRight, 23, "Drag the icon to move", kDim, 14, 1);
  c.coordinate("X", kLeft, hud.x);
  c.coordinate("Y", 193, hud.y);
  int percent = static_cast<int>(std::round(hud.scale * 100));
  if (c.slider(100, "Scale", "%", percent, 25, 400)) {
    hud.scale = percent / 100.f;
  }
  c.slider(162, "Return delay", "ms", values.delay_ms, 0, 60000, 100);
  c.text(kLeft, 240, "Preview", kPaper);
  const char* preview = hud.visible ? "On" : "Off";
  ImGui::PushID("preview");
  if (c.button(preview, 274, 225, 76, 31, hud.visible)) {
    hud.visible = !hud.visible;
  }
  ImGui::PopID();

  c.section(272, "Sound");
  const bool sound = values.sound_available;
  c.slider(316, "Volume", "%", values.volume, 0, 100, 1, sound);
  c.slider(382, "Cooldown", "ms", values.cooldown_ms, 0, 60000, 100, sound);
  const auto test = sound ? "Test sound" : "Sound unavailable";
  if (c.button(test, kLeft, 453, kTrack, 37, false, sound)) {
    action = EditorAction::test_sound;
  }

  c.section(506, "Radius");
  c.slider(550, "Detection range", "m", values.radius, 1, 1000, 1, values.radius_available);
  const auto hint = values.radius_available
    ? "Applied independently of the HUD"
    : "Enable [treasure] in the INI and restart";
  c.text(kLeft, 625, hint, kDim, 14);

  constexpr const char* names[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "OFF"};
  if (c.hit("##diagnostics", kLeft, 651, kTrack, 46)) {
    diagnostics = !diagnostics;
    ImGui::SetScrollY((diagnostics ? kExpanded : kSummary) * c.scale);
  }
  if (ImGui::IsItemHovered()) {
    c.box(kLeft - 7, 652, kTrack + 14, 45, kHover);
  }
  c.section(651, "Diagnostics");
  c.text(326, 674, names[static_cast<int>(values.level)], kDim, 14, 1);
  c.text(kRight, 674, diagnostics ? "-" : "+", kGold, 20, 1);
  if (!diagnostics) {
    return;
  }
  const auto mode = [&](float x, const char* name, LogLevel level) {
    if (c.button(name, x, 698, 104, 35, values.level == level)) {
      values.level = level;
    }
  };
  mode(kLeft, "Off", LogLevel::off);
  mode(136, "Normal", LogLevel::info);
  mode(246, "Detailed", LogLevel::debug);
  if (c.button("Copy log", kLeft, 749, 158, 36)) {
    action = EditorAction::copy_log;
  }
  if (c.button("Open folder", 192, 749, 158, 36)) {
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
  c.box(1, 1, kWidth - 2, height - 2, kGold);
  c.box(2, 2, kWidth - 4, height - 4, kDark);
  c.box(5, 5, kWidth - 10, height - 10, kBorder);
  c.box(6, 6, kWidth - 12, height - 12, kBody);
  c.diamond(42, 34, 19, kGold);
  c.diamond(42, 34, 17, kBody);
  c.box(32, 31, 20, 10, kGold);
  c.box(33, 32, 18, 8, kDark);
  c.box(34, 27, 16, 3, kGold);
  c.box(40, 32, 4, 4, kGold);
  c.text(73, 33, "Pirate Hat HUD", kPaper, 20);
  c.box(kLeft, kHeader - 1, kTrack, 1, kBorder);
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
  c.box(kLeft, y, kTrack, 1, kBorder);
  if (message) {
    c.text(kWidth / 2, y + 11, feedback_text(*message), kGold, 14, .5f);
  }
  if (c.link("Reset", 17, y + 21, 102, kDim)) {
    reset(values);
  }
  if (c.link("Cancel", 123, y + 21, 104, kPaper)) {
    action = EditorAction::cancel;
  }
  if (c.button("Apply", 235, y + 21, 115, 38, true)) {
    action = EditorAction::apply;
  }
}
} // namespace

bool EditorPanel::drag_icon(ImVec2 panel_size) {
  auto& hud = values.preview;
  const auto mouse = ImGui::GetIO().MousePos;
  if (!hud.visible || !ImGui::IsMousePosValid()) {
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

  if (over_icon && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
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
  dragging_icon_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
  const auto side = std::ceil(icon.right - icon.left);
  const float max_x = std::max(0.f, display_.x - side);
  const float max_y = std::max(1.f, display_.y - side);
  const float y = std::round(mouse.y - icon_offset_.y);
  hud.x = static_cast<int>(std::clamp(std::round(mouse.x - icon_offset_.x), 0.f, max_x));
  hud.y = static_cast<int>(hud.y < 0 ? std::clamp(y, -max_y, -1.f) : std::clamp(y, 0.f, max_y));
  return !over_panel;
}

EditorAction EditorPanel::draw() {
  const auto display = ImGui::GetIO().DisplaySize;
  const auto scale = panel_scale(display);
  const float height = std::min(kHeader + kSummary + kFooter, std::floor(.8f * display.y / scale));
  if (height < kHeader + kFooter + 40 || display.x < kWidth * scale) {
    return EditorAction::cancel;
  }
  const ImVec2 size{scale * kWidth, scale * height};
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
  const bool icon_hovered = drag_icon(size);

  ImGui::PushFont(nullptr, 16 * scale);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8 * scale, 7 * scale});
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
    ImGui::SetNextWindowContentSize({0, (diagnostics_ ? kExpanded : kSummary) * scale});
    if (resized) {
      ImGui::SetNextWindowScroll({0, 0});
    }
    const ImVec2 body_size{(kWidth - 20) * scale, (bottom - kHeader) * scale};
    if (ImGui::BeginChild("settings", body_size, 0, ImGuiWindowFlags_NoBackground)) {
      const ImVec2 origin{panel.origin.x, ImGui::GetCursorScreenPos().y};
      // InputText can hold an unsubmitted edit across a close and immediate reopen.
      ImGui::PushID(opened_frame_);
      settings({origin, scale}, values, diagnostics_, action);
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
  ImGui::PopStyleVar(4);
  ImGui::PopFont();
  return action;
}

void EditorPanel::feedback(EditorMessage message) {
  message_ = message;
}
} // namespace phi::render
