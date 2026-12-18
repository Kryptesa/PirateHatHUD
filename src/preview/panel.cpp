#include "preview/panel.hpp"
#include "platform/wave_pcm.hpp"
#include "render/icon_rect.hpp"
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi_Include_Windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <utility>

namespace phi::preview {
namespace {
using Input = Rml::ElementFormControlInput;
using Event = Rml::EventId;
namespace fs = std::filesystem;
constexpr std::array fields = {"x", "y", "scale", "delay", "volume", "cooldown", "radius"};
constexpr std::array modes = {"Off", "Normal", "Detailed"};
constexpr std::array scenes = {"day", "cavern", "studio"};
constexpr std::array looks = {"classic", "atlas", "lagoon", "relay"};
constexpr std::array accents = {"gilded", "glass", "compact"};
constexpr std::array confirmations = {"notice", "inline", "banner", "seal"};
constexpr std::array tabs = {"indicator-tab", "sound-tab", "radius-tab"};
constexpr char log_file[] = "build/preview/preview.log";

std::string texture(const std::string& id) {
  return "build/preview/" + id + ".tga";
}

auto stamps() {
  std::error_code ec;
  return std::array{
    fs::last_write_time("preview/editor.rml", ec),
    fs::last_write_time("preview/theme.rcss", ec),
    fs::last_write_time("preview/looks.rcss", ec),
    fs::last_write_time("preview/feedback.rcss", ec),
  };
}

void pixels(Rml::Element* element, const char* property, float value) {
  element->SetProperty(property, std::to_string(value) + "px");
}

std::string lower(std::string id) {
  id[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(id[0])));
  return id;
}

bool valid(Rml::ElementDocument* doc) {
  if (!doc || !doc->GetStyleSheet()) {
    return false;
  }
  for (auto id : {
         "scene",
         "marker",
         "panel",
         "scroll",
         "details",
         "diagnostics",
         "mode",
         "toast",
         "apply",
         "receipt",
         "check-short",
         "check-long",
         "replay",
         "reopen",
         "toggle",
         "day",
         "cavern",
         "studio",
         "off",
         "normal",
         "detailed",
         "distance",
         "tabs",
         "looks",
       }) {
    if (!doc->GetElementById(id)) {
      return false;
    }
  }
  for (auto id : confirmations) {
    if (!doc->GetElementById(id)) {
      return false;
    }
  }
  for (size_t i = 0; i < fields.size(); ++i) {
    const std::string key = fields[i];
    if (
      !dynamic_cast<Input*>(doc->GetElementById(key)) ||
      (i >= 2 && !dynamic_cast<Input*>(doc->GetElementById(key + "-bar")))
    ) {
      return false;
    }
  }
  return true;
}
} // namespace

bool load_fonts() {
  wchar_t dir[MAX_PATH]{};
  GetWindowsDirectoryW(dir, MAX_PATH);
  const auto font = fs::path(dir) / "Fonts";
  for (const auto& [file, name] : {
         std::pair{"georgia.ttf", "Georgia"},
         std::pair{"consola.ttf", "Mono"},
         std::pair{"seguibl.ttf", "Heavy"},
         std::pair{"seguisb.ttf", "Hud"},
       }) {
    if (
      !Rml::LoadFontFace((font / file).string(), name, Rml::Style::FontStyle::Normal) &&
      !Rml::LoadFontFace((font / "segoeui.ttf").string(), name, Rml::Style::FontStyle::Normal)
    ) {
      return false;
    }
  }
  return true;
}

Panel::Panel(Rml::Context& context)
  : context_(context) {
  if (fs::exists(texture("day"))) {
    scene_ = "day";
  } else if (fs::exists(texture("cavern"))) {
    scene_ = "cavern";
  }
}

Panel::~Panel() {
  if (!audio_.empty()) {
    PlaySoundW(nullptr, nullptr, 0);
  }
  if (document_) {
    syncing_ = true;
    document_->Close();
    context_.Update();
  }
}

Rml::Element* Panel::get(const std::string& id) const {
  return document_->GetElementById(id);
}

bool Panel::reload() {
  loaded_ = stamps();
  pending_.reset();
  // Build a candidate first. An editor can briefly expose incomplete markup on save.
  Rml::Factory::ClearStyleSheetCache();
  auto* candidate = context_.LoadDocument("preview/editor.rml");
  if (!valid(candidate) || !candidate->GetElementById("panel")->GetLocalProperty("width")) {
    if (candidate) {
      candidate->Close();
    }
    if (document_) {
      notify("Reload failed. Check the markup and styles.");
    } else {
      std::ofstream(log_file, std::ios::app) << "Missing editor elements or panel stylesheet.\n";
    }
    return false;
  }

  const bool updating = document_ != nullptr;
  const float offset = updating ? get("scroll")->GetScrollTop() : 0;
  auto* field = dynamic_cast<Input*>(context_.GetFocusElement());
  if (field && field->GetId().ends_with("-bar")) {
    field = nullptr;
  }
  const std::string focused = field ? field->GetId() : "";
  std::string draft, selected;
  int start = 0, end = 0;
  if (field) {
    draft = field->GetValue();
    field->GetSelection(&start, &end, &selected);
  }
  if (document_) {
    syncing_ = true;
    document_->Close();
  }
  document_ = candidate;
  confirmation_.reset();
  for (auto event :
    {Event::Click,
      Event::Change,
      Event::Blur,
      Event::Keydown,
      Event::Dragstart,
      Event::Drag,
      Event::Dragend}) {
    document_->AddEventListener(event, this, true);
  }
  document_->Show();
  style();
  scene(scene_);
  sync();
  context_.Update();
  layout();
  context_.Update();
  if (auto* input = dynamic_cast<Input*>(get(focused)); input && !focused.empty() && open_) {
    input->Focus();
    input->SetValue(draft);
    input->SetSelectionRange(start, end);
  }
  get("scroll")->SetScrollTop(offset);
  get("toast")->SetClass("hidden", true);
  if (updating) {
    notify("Design reloaded");
  }
  return true;
}

void Panel::tick() {
  const double now = Rml::GetSystemInterface()->GetElapsedTime();
  if (now >= next_check_) {
    next_check_ = now + .12;
    const auto files = stamps();
    if (files == loaded_) {
      pending_.reset();
    } else if (pending_ == files) {
      reload();
    } else {
      pending_ = files;
    }
  }
  if (hide_toast_ && now >= hide_toast_) {
    get("toast")->SetClass("hidden", true);
    hide_toast_ = 0;
  }
  if (confirmation_) {
    animate_confirmation(now);
  }
  if (resize_pending_ || dimensions_ != context_.GetDimensions()) {
    resize_pending_ = false;
    if (position_) {
      // Re-clamp a dragged panel using its new height after a density or tab change.
      context_.Update();
    }
    layout();
  }
  if (scroll_) {
    scroll_ = false;
    context_.Update();
    auto* body = get("scroll");
    body->ScrollTo(
      {0, body->GetScrollHeight() - body->GetClientHeight()},
      Rml::ScrollBehavior::Smooth
    );
  }
}

void Panel::notify(const std::string& message) {
  std::ofstream(log_file, std::ios::app) << message << '\n';
  get("toast")->SetInnerRML(message);
  get("toast")->SetClass("hidden", false);
  hide_toast_ = Rml::GetSystemInterface()->GetElapsedTime() + 1.6;
}

void Panel::end_confirmation() {
  if (!confirmation_) {
    return;
  }
  confirmation_.reset();
  get("panel")->RemoveProperty("filter");
  get("panel")->SetClass("hidden", !open_);
  get("receipt")->SetClass("hidden", true);
  auto* apply = get("apply");
  apply->SetClass("demo-press", false);
  apply->SetClass("confirmed", false);
}

void Panel::confirm(bool replay) {
  end_confirmation();
  replay_ = replay;
  open_ = true;
  sync();
  for (auto id : confirmations) {
    get("receipt")->SetClass(id, feedback_ == id);
    get(id)->SetClass("selected", feedback_ == id);
  }
  get("toast")->SetClass("hidden", true);
  confirmation_ = Rml::GetSystemInterface()->GetElapsedTime() + (replay ? .34 : 0.);
  context_.RequestNextUpdate(0);
}

void Panel::animate_confirmation(double now) {
  const double t = now - *confirmation_;
  auto* apply = get("apply");
  auto* panel = get("panel");
  auto* receipt = get("receipt");
  const bool button = feedback_ == "inline";
  const bool banner = feedback_ == "banner";
  const bool seal = feedback_ == "seal";
  const auto ease = [](double x) {
    x = std::clamp(x, 0., 1.);
    return x * x * (3 - 2 * x);
  };
  const auto fade = [](Rml::Element* element, double alpha) {
    element->SetProperty("filter", "opacity(" + std::to_string(alpha) + ")");
  };
  // Replay can start from a closed panel. Allow layout to resolve before
  // reading the button position, then retain it while the panel is hidden.
  if (open_) {
    anchor_ = {
      apply->GetAbsoluteLeft() + apply->GetOffsetWidth(),
      apply->GetAbsoluteTop() + apply->GetOffsetHeight() / 2
    };
  }
  apply->SetClass("demo-press", t >= -.11 && t < 0);
  context_.RequestNextUpdate(0);
  if (t < 0) {
    return;
  }
  if (button) {
    apply->SetClass("confirmed", true);
  }
  const double close = button ? .68 : 0.;
  if (t < close + .1) {
    if (t >= close) {
      fade(panel, 1 - ease((t - close) / .1));
    }
    return;
  }
  if (open_) {
    if (seal) {
      anchor_.x -= apply->GetOffsetWidth() / 2;
    }
    open_ = false;
    panel->SetClass("hidden", true);
    get("reopen")->SetClass("hidden", false);
  }
  const double elapsed = t - .1;
  const double hold = seal ? .8 : 1.65;
  const double end = button ? close + .1 : hold + .4;
  if (t >= end) {
    if (replay_ && t < end + .32) {
      receipt->SetClass("hidden", true);
      return;
    }
    open_ = replay_;
    end_confirmation();
    get("reopen")->SetClass("hidden", open_);
    return;
  }
  const auto size = context_.GetDimensions();
  const float dp = context_.GetDensityIndependentPixelRatio();
  const float width = dp * (banner ? 366.f : seal ? 66.f : 242.f);
  const float height = dp * (banner ? 88.f : seal ? 66.f : 58.f);
  const float x = banner ? (size.x - width) / 2 : anchor_.x - (seal ? width / 2 : width);
  const float y = banner ? size.y * .065f : anchor_.y - height / 2;
  const double enter = ease(elapsed / .15);
  const double exit = ease((elapsed - hold) / .3);
  pixels(receipt, "left", std::clamp(x, 0.f, std::max(0.f, size.x - width)));
  pixels(
    receipt,
    "top",
    std::clamp(y + float(6 * dp * (1 - enter - exit)), 0.f, std::max(0.f, size.y - height))
  );
  receipt->SetClass("hidden", false);
  fade(receipt, enter * (1 - exit));
  if (!banner) {
    pixels(get("check-short"), "height", float(9 * dp * ease((elapsed - .04) / .09)));
    pixels(get("check-long"), "width", float(16 * dp * ease((elapsed - .13) / .16)));
  }
}

void Panel::scene(const std::string& id) {
  scene_ = id;
  for (auto name : scenes) {
    auto* button = get(name);
    button->SetClass("selected", id == name);
    if (std::string_view(name) != "studio" && !fs::exists(texture(name))) {
      button->SetProperty("display", "none");
    }
  }
  get("scene")->SetClass("hidden", id == "studio");
  if (id != "studio") {
    get("scene")->SetAttribute("src", "../" + texture(id));
  }
}

void Panel::layout() {
  dimensions_ = context_.GetDimensions();
  const auto [width, height] = dimensions_;
  auto* scene = get("scene");
  const float ratio = std::max(width / 16.f, height / 9.f);
  pixels(scene, "width", ratio * 16);
  pixels(scene, "height", ratio * 9);
  pixels(scene, "left", (width - ratio * 16) / 2);
  pixels(scene, "top", (height - ratio * 9) / 2);
  if (position_) {
    auto* panel = get("panel");
    panel->SetProperty("margin", "0");
    panel->SetProperty("bottom", "auto");
    panel->SetProperty("right", "auto");
    pixels(
      panel,
      "left",
      std::clamp(float(position_->x), 0.f, std::max(0.f, width - panel->GetOffsetWidth()))
    );
    pixels(
      panel,
      "top",
      std::clamp(float(position_->y), 0.f, std::max(0.f, height - panel->GetOffsetHeight()))
    );
  }
  auto* marker = get("marker");
  const auto& n = values_.numbers;
  const auto rect = render::icon_rect({true, n[0], n[1], n[2] / 100.f}, float(height));
  pixels(marker, "width", rect.right - rect.left + 14);
  pixels(marker, "height", rect.bottom - rect.top + 14);
  pixels(marker, "left", rect.left - 7);
  pixels(marker, "top", rect.top - 7);
}

void Panel::sync() {
  syncing_ = true;
  for (size_t i = 0; i < fields.size(); ++i) {
    const std::string id = fields[i];
    const auto value = std::to_string(values_.numbers[i]);
    auto* input = static_cast<Input*>(get(id));
    if (input->GetValue() != value) {
      input->SetValue(value);
    }
    if (i >= 2) {
      get(id + "-bar")->SetAttribute("value", values_.numbers[i]);
    }
  }
  get("panel")->SetClass("hidden", !open_);
  get("reopen")->SetClass("hidden", open_);
  get("marker")->SetClass("hidden", !values_.visible);
  get("toggle")->SetClass("selected", values_.visible);
  get("details")->SetClass("open", diagnostics_);
  get("diagnostics")->SetClass("open", diagnostics_);
  get("mode")->SetInnerRML(values_.mode);
  get("distance")->SetInnerRML(std::to_string(values_.numbers[6]) + " m");
  for (auto mode : modes) {
    get(lower(mode))->SetClass("selected", values_.mode == mode);
  }
  layout();
  syncing_ = false;
}

void Panel::play() {
  PlaySoundW(nullptr, nullptr, 0);
  std::ifstream file("assets/treasure.wav", std::ios::binary);
  audio_.assign(std::istreambuf_iterator<char>(file), {});
  const auto wave = detail::parse_pcm_wave(audio_);
  if (!values_.numbers[4]) {
    notify("Volume is muted");
  } else if (
    !wave ||
    !detail::scale_pcm_wave(audio_, *wave, values_.numbers[4] / 100.f) ||
    !PlaySoundW(
      reinterpret_cast<LPCWSTR>(audio_.data()),
      nullptr,
      SND_MEMORY | SND_ASYNC | SND_NODEFAULT
    )
  ) {
    notify("Sound unavailable");
  } else {
    notify("Playing test sound");
  }
}

void Panel::style() {
  resize_pending_ = position_.has_value();
  auto select = [&](const auto& list, const auto& current) {
    for (auto name : list) {
      const bool active = current == name;
      document_->SetClass(name, active);
      if (auto* button = get(name)) {
        button->SetClass("selected", active);
      }
    }
  };
  select(looks, look_);
  select(tabs, tab_);
  for (auto id : confirmations) {
    get(id)->SetClass("selected", feedback_ == id);
  }
  for (auto name : accents) {
    bool active = accents_.contains(name);
    document_->SetClass(name, active);
    if (auto* button = get(name)) {
      button->SetClass("selected", active);
    }
  }
  if (auto* original = get("classic")) {
    original->SetClass("selected", look_ == "classic" && accents_.empty());
  }
}

void Panel::click(const std::string& id) {
  if (id == "replay" || std::ranges::find(confirmations, id) != confirmations.end()) {
    if (id != "replay") {
      feedback_ = id;
    }
    confirm(true);
    return;
  }
  if (confirmation_ && std::ranges::find(scenes, id) != scenes.end()) {
    scene(id);
    return;
  }
  end_confirmation();
  auto& n = values_.numbers;
  const bool accent = std::ranges::find(accents, id) != accents.end();
  if (accent || std::ranges::find(looks, id) != looks.end()) {
    if (accent) {
      if (!accents_.erase(id)) {
        accents_.insert(id);
      }
    } else {
      accents_.clear();
    }
    if (!accent || look_ != "classic") {
      position_.reset();
      for (auto key : {"margin", "top", "bottom", "left", "right"}) {
        get("panel")->RemoveProperty(key);
      }
      get("scroll")->SetScrollTop(0);
    }
    look_ = accent ? "classic" : id;
    open_ = true;
    style();
    scroll_ = diagnostics_;
  } else if (std::ranges::find(tabs, id) != tabs.end()) {
    tab_ = id;
    style();
    get("scroll")->SetScrollTop(0);
  } else if (id == "toggle") {
    values_.visible = !values_.visible;
  } else if (id == "x-minus" || id == "x-plus" || id == "y-minus" || id == "y-plus") {
    n[id[0] == 'x' ? 0 : 1] += id.ends_with("plus") ? 1 : -1;
  } else if (id == "diagnostics") {
    diagnostics_ = !diagnostics_;
    scroll_ = diagnostics_;
  } else if (id == "reset") {
    values_ = Settings{};
  } else if (id == "cancel" || id == "close") {
    values_ = saved_;
    open_ = false;
  } else if (id == "reopen") {
    open_ = true;
  } else if (id == "apply") {
    saved_ = values_;
    confirm(false);
    return;
  } else if (id == "test") {
    play();
  } else if (id == "copy") {
    std::ifstream log(log_file);
    std::string text(std::istreambuf_iterator<char>(log), {});
    Rml::GetSystemInterface()->SetClipboardText(text);
    notify("Preview log copied");
  } else if (id == "folder") {
    ShellExecuteW(nullptr, L"open", L"build\\preview", nullptr, nullptr, SW_SHOW);
  } else if (std::ranges::find(scenes, id) != scenes.end()) {
    scene(id);
  } else {
    for (auto mode : modes) {
      if (id == lower(mode)) {
        values_.mode = mode;
      }
    }
  }
  sync();
}

void Panel::drag(Rml::Event& event, const std::string& id) {
  const Rml::Vector2i mouse{event.GetParameter("mouse_x", 0), event.GetParameter("mouse_y", 0)};
  auto& n = values_.numbers;
  if (event.GetId() == Event::Dragstart) {
    auto* panel = get("panel");
    const Rml::Vector2i origin{int(panel->GetAbsoluteLeft()), int(panel->GetAbsoluteTop())};
    grab_ = mouse - (id == "marker" ? Rml::Vector2i(n[0], n[1]) : origin);
    get(id)->SetClass("moving", true);
  } else if (event.GetId() == Event::Dragend) {
    get(id)->SetClass("moving", false);
  } else {
    auto pos = mouse - grab_;
    if (id == "marker") {
      const int size = int(std::ceil(56.f * n[2] / 100.f));
      const int limit = std::max(1, dimensions_.y - size);
      n[0] = std::clamp(pos.x, 0, std::max(0, dimensions_.x - size));
      n[1] = n[1] < 0 ? std::clamp(pos.y, -limit, -1) : std::clamp(pos.y, 0, limit);
      sync();
    } else {
      position_ = pos;
      layout();
    }
  }
}

void Panel::ProcessEvent(Rml::Event& event) {
  if (syncing_ || event.GetTargetElement()->GetOwnerDocument() != document_) {
    return;
  }
  auto* target = event.GetTargetElement();
  const auto& id = target->GetId();
  const auto kind = event.GetId();
  if (kind == Event::Click && target->GetTagName() == "button") {
    click(id);
    return;
  }
  if (
    (kind == Event::Dragstart || kind == Event::Drag || kind == Event::Dragend) &&
    (id == "marker" || id == "header")
  ) {
    drag(event, id);
    return;
  }
  auto* input = dynamic_cast<Input*>(target);
  if (!input) {
    return;
  }
  const bool slider = id.ends_with("-bar");
  const auto key = slider ? id.substr(0, id.size() - 4) : id;
  const auto it = std::ranges::find(fields, key);
  if (it == fields.end()) {
    return;
  }
  const size_t index = it - fields.begin();
  if (slider && kind == Event::Change) {
    auto value = int(std::round(event.GetParameter("value", 0.f)));
    values_.numbers[index] = value;
    if (key == "radius") {
      get("distance")->SetInnerRML(std::to_string(value) + " m");
    }
    static_cast<Input*>(get(key))->SetValue(std::to_string(value));
    layout();
  } else if (
    !slider &&
    (kind == Event::Blur ||
      (kind == Event::Keydown && event.GetParameter("key_identifier", 0) == Rml::Input::KI_RETURN))
  ) {
    const auto text = input->GetValue();
    int value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size()) {
      if (index >= 2) {
        const auto* bar = get(id + "-bar");
        value = std::clamp(value, bar->GetAttribute("min", 0), bar->GetAttribute("max", 0));
      }
      values_.numbers[index] = value;
    }
    sync();
  }
}
} // namespace phi::preview
