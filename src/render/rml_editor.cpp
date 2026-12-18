#include "render/rml_backend.hpp"
#include "render/editor_panel.hpp"
#include "render/visibility_fade.hpp"
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <string_view>
#include <utility>

namespace phi::render {
namespace {
#include <editor.inc>

using Input = Rml::ElementFormControlInput;
using Event = Rml::EventId;

constexpr std::array fields = {"x", "y", "scale", "delay", "volume", "cooldown", "radius"};

void pixels(Rml::Element* element, const char* property, float value) {
  element->SetProperty(property, std::to_string(value) + "px");
}

float density(ImVec2 size) {
  if (size.x < 450 || size.y < 540) {
    return .75f;
  }
  for (float scale : {2.f, 1.5f, 1.25f}) {
    if (size.y >= 1080 * scale && size.x >= 440 * scale) {
      return scale;
    }
  }
  return 1.f;
}

std::string meters(float value) {
  char text[32]{};
  const auto result = std::to_chars(text, text + sizeof(text), value, std::chars_format::fixed);
  return std::string(text, result.ptr);
}

Rml::Input::KeyIdentifier key_for(int key) {
  using namespace Rml::Input;
  switch (key) {
  case ImGuiKey_Backspace:
    return KI_BACK;
  case ImGuiKey_Delete:
    return KI_DELETE;
  case ImGuiKey_LeftArrow:
    return KI_LEFT;
  case ImGuiKey_RightArrow:
    return KI_RIGHT;
  case ImGuiKey_Home:
    return KI_HOME;
  case ImGuiKey_End:
    return KI_END;
  case ImGuiKey_Tab:
    return KI_TAB;
  case ImGuiKey_A:
    return KI_A;
  case ImGuiKey_Enter:
    return KI_RETURN;
  default:
    return KI_UNKNOWN;
  }
}

// Deliver text before any later blur or Apply in the same frame.
void feed(
  Rml::Context& context,
  const editor_input::InputEvents& events,
  int& mods,
  const EditorAction& action
) {
  const auto& io = ImGui::GetIO();
  using namespace Rml::Input;
  for (const auto& event : events) {
    using Edge = editor_input::InputEvent::Kind;
    mods = (event.ctrl ? KM_CTRL : 0) | (event.shift ? KM_SHIFT : 0);
    if (event.kind == Edge::character) {
      const auto ch = event.value == ',' ? '.' : event.value;
      context.ProcessTextInput(static_cast<Rml::Character>(ch));
      continue;
    }
    if (event.kind == Edge::key_down || event.kind == Edge::key_up) {
      const auto code = key_for(event.value);
      if (code != KI_UNKNOWN) {
        if (event.kind == Edge::key_down) {
          context.ProcessKeyDown(code, mods);
        } else {
          context.ProcessKeyUp(code, mods);
        }
      }
      continue;
    }
    context.ProcessMouseMove(int(event.x), int(event.y), mods);
    if (event.kind == Edge::wheel) {
      context.ProcessMouseWheel(-event.wheel, mods);
    } else if (event.kind == Edge::press) {
      context.ProcessMouseButtonDown(0, mods);
    } else {
      context.ProcessMouseButtonUp(0, mods);
      if (action == EditorAction::apply || action == EditorAction::cancel) {
        return;
      }
    }
  }
  if (ImGui::IsMousePosValid()) {
    context.ProcessMouseMove(int(io.MousePos.x), int(io.MousePos.y), mods);
  }
}
} // namespace

struct RmlEditor::Impl final : Rml::SystemInterface, Rml::EventListener {
  RmlBackend backend;
  VisibilityFade fade{0.15f, 0.10f};
  editor_input::InputEvents events;
  int modifiers = 0;
  LogCallback logger{};
  Rml::Context* context{};
  Rml::ElementDocument* document{};
  EditorPanel* panel{};
  EditorAction action{};
  unsigned generation{};
  bool initialized{}, failed{}, syncing{}, diagnostics{}, scroll{}, reported{};
  Rml::Vector2i grab{};
  ImGuiMouseCursor cursor{ImGuiMouseCursor_Arrow};
  double hide_at{};

  ~Impl() override {
    panel = nullptr;
    logger = nullptr;
    if (initialized) {
      Rml::Shutdown();
    }
  }

  double GetElapsedTime() override {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
  }

  bool LogMessage(Rml::Log::Type type, const Rml::String& text) override {
    if (logger && type <= Rml::Log::LT_WARNING) {
      logger(LogLevel::warn, text.c_str());
    }
    return true;
  }

  void SetMouseCursor(const Rml::String& name) override {
    cursor = ImGuiMouseCursor_Arrow;
    if (name == "move") {
      cursor = ImGuiMouseCursor_ResizeAll;
    }
    if (name == "pointer") {
      cursor = ImGuiMouseCursor_Hand;
    }
    if (name == "text") {
      cursor = ImGuiMouseCursor_TextInput;
    }
  }

  bool prepare() {
    events.reserve(256);
    if (!backend.prepare(logger)) {
      return false;
    }
    Rml::SetSystemInterface(this);
    Rml::SetRenderInterface(&backend);
    initialized = Rml::Initialise();
    if (!initialized) {
      Rml::SetRenderInterface(nullptr);
      Rml::SetSystemInterface(nullptr);
      return false;
    }
    wchar_t dir[MAX_PATH]{};
    const auto length = GetWindowsDirectoryW(dir, MAX_PATH);
    if (!length || length >= MAX_PATH) {
      return false;
    }
    const auto fonts = std::filesystem::path(dir) / L"Fonts";
    for (auto [file, name] :
      {std::pair{"seguisb.ttf", "Hud"}, std::pair{"georgia.ttf", "Georgia"}}) {
      if (
        !Rml::LoadFontFace((fonts / file).string(), name, Rml::Style::FontStyle::Normal) &&
        !Rml::LoadFontFace((fonts / "segoeui.ttf").string(), name, Rml::Style::FontStyle::Normal)
      ) {
        return false;
      }
    }
    context = Rml::CreateContext("PirateHatHUD", {1280, 720});
    return context && load();
  }

  Rml::Element* get(const std::string& id) const {
    return document->GetElementById(id);
  }

  bool load() {
    syncing = true;
    if (document) {
      document->Close();
      context->Update();
    }
    document = context->LoadDocumentFromMemory(kDocument, "PirateHatHUD.rml");
    if (!document || !document->GetStyleSheet()) {
      return false;
    }
    for (auto id :
      {"panel",
        "apply",
        "header",
        "scroll",
        "details",
        "diagnostics",
        "mode",
        "toast",
        "test",
        "toggle",
        "off",
        "normal",
        "detailed",
        "range-hint"}) {
      if (!get(id)) {
        return false;
      }
    }
    for (size_t i = 0; i < fields.size(); ++i) {
      if (!dynamic_cast<Input*>(get(fields[i]))) {
        return false;
      }
      if (i < 2 || i == 6) {
        get(fields[i])->SetAttribute("maxlength", 11);
      }
      if (i >= 2 && !dynamic_cast<Input*>(get(std::string(fields[i]) + "-bar"))) {
        return false;
      }
    }
    for (auto event :
      {Event::Click, Event::Change, Event::Blur, Event::Keydown, Event::Dragstart, Event::Drag}) {
      document->AddEventListener(event, this, true);
    }
    diagnostics = scroll = false;
    hide_at = 0;
    get("toast")->SetClass("hidden", true);
    document->Show();
    syncing = false;
    return true;
  }

  void fill(size_t index, const std::string& text, bool update_bar = true) {
    const std::string id = fields[index];
    auto* field = static_cast<Input*>(get(id));
    if (field->GetValue() != text) {
      field->SetValue(text);
    }
    if (index >= 2 && update_bar) {
      get(id + "-bar")->SetAttribute("value", text);
    }
  }

  void sync() {
    syncing = true;
    auto& v = panel->values;
    fill(0, std::to_string(v.preview.x));
    fill(1, std::to_string(v.preview.y));
    fill(2, std::to_string(std::lround(v.preview.scale * 100)));
    fill(3, std::to_string(v.delay_ms));
    fill(4, std::to_string(v.volume));
    fill(5, std::to_string(v.cooldown_ms));
    fill(6, meters(v.radius));
    get("toggle")->SetClass("selected", v.preview.visible);
    get("mode")->SetInnerRML(panel->level_label());
    get("off")->SetClass("selected", v.level == LogLevel::off);
    get("normal")->SetClass("selected", v.level == LogLevel::info);
    get("detailed")->SetClass("selected", v.level == LogLevel::debug);
    syncing = false;
  }

  void configure() {
    const auto& v = panel->values;
    for (size_t i : {4, 5, 6}) {
      bool disabled = i == 6 ? !v.radius_available : !v.sound_available;
      const std::string key = fields[i];
      static_cast<Input*>(get(key))->SetDisabled(disabled);
      static_cast<Input*>(get(key + "-bar"))->SetDisabled(disabled);
    }
    if (!v.sound_available) {
      get("test")->SetAttribute("disabled", true);
      get("test")->SetInnerRML("Sound unavailable");
    }
    if (!v.radius_available) {
      get("range-hint")->SetInnerRML("Enable [treasure] in the INI and restart");
    }
    sync();
  }

  void click(const std::string& id) {
    auto& values = panel->values;
    if (id == "cancel" || id == "close") {
      action = EditorAction::cancel;
    } else if (id == "apply") {
      action = EditorAction::apply;
    } else if (id == "copy") {
      action = EditorAction::copy_log;
    } else if (id == "folder") {
      action = EditorAction::open_folder;
    } else if (id == "test" && values.sound_available) {
      action = EditorAction::test_sound;
    } else if (id == "reset") {
      panel->reset_values();
    } else if (id == "toggle") {
      values.preview.visible = !values.preview.visible;
    } else if (id == "off") {
      values.level = LogLevel::off;
    } else if (id == "normal") {
      values.level = LogLevel::info;
    } else if (id == "detailed") {
      values.level = LogLevel::debug;
    } else if (id == "diagnostics") {
      diagnostics = !diagnostics;
      get("details")->SetClass("open", diagnostics);
      get("diagnostics")->SetClass("open", diagnostics);
      scroll = diagnostics;
    } else if (id == "x-minus" || id == "x-plus" || id == "y-minus" || id == "y-plus") {
      auto& n = id.front() == 'x' ? values.preview.x : values.preview.y;
      if (id.ends_with("plus") && n < INT_MAX) {
        ++n;
      }
      if (id.ends_with("minus") && n > INT_MIN) {
        --n;
      }
    }
    sync();
  }

  void update(Input& input, Rml::Event& event) {
    auto id = input.GetId();
    const bool slider = id.ends_with("-bar");
    if (slider) {
      id.resize(id.size() - 4);
    }
    const auto it = std::ranges::find(fields, id);
    if (it == fields.end() || input.IsDisabled()) {
      return;
    }
    const auto index = static_cast<size_t>(it - fields.begin());
    auto& v = panel->values;
    double number = 0;
    if (slider) {
      if (event.GetId() != Event::Change) {
        return;
      }
      number = event.GetParameter("value", 0.f);
    } else {
      if (
        event.GetId() != Event::Blur &&
        !(event.GetId() == Event::Keydown &&
          event.GetParameter("key_identifier", 0) == Rml::Input::KI_RETURN)
      ) {
        return;
      }
      const auto text = input.GetValue();
      const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number);
      if (
        parsed.ec != std::errc{} ||
        parsed.ptr != text.data() + text.size() ||
        !std::isfinite(number)
      ) {
        sync();
        return;
      }
    }
    const auto value =
      static_cast<int>(std::clamp(std::round(number), double(INT_MIN), double(INT_MAX)));
    switch (index) {
    case 0:
      v.preview.x = value;
      break;
    case 1:
      v.preview.y = value;
      break;
    case 2:
      v.preview.scale = std::clamp(value, 25, 400) / 100.f;
      break;
    case 3:
      v.delay_ms = std::clamp(value, 0, 60000);
      break;
    case 4:
      v.volume = std::clamp(value, 0, 100);
      break;
    case 5:
      v.cooldown_ms = std::clamp(value, 0, 60000);
      break;
    case 6:
      v.radius = float(std::clamp(number, 1., 1000.));
      break;
    }
    if (slider) {
      syncing = true;
      fill(index, std::to_string(value), false);
      syncing = false;
    } else {
      sync();
    }
  }

  D3D12_RECT bounds() const {
    auto* box = get("panel");
    const auto size = context->GetDimensions();
    const auto w = std::min(LONG(std::round(box->GetOffsetWidth())), LONG(size.x));
    const auto h = std::min(LONG(std::round(box->GetOffsetHeight())), LONG(size.y));
    auto x = std::clamp(LONG(std::round(box->GetAbsoluteLeft())), 0L, LONG(size.x) - w);
    auto y = std::clamp(LONG(std::round(box->GetAbsoluteTop())), 0L, LONG(size.y) - h);
    return {x, y, x + w, y + h};
  }

  void ProcessEvent(Rml::Event& e) override {
    if (syncing || !panel || e.GetTargetElement()->GetOwnerDocument() != document) {
      return;
    }
    auto* element = e.GetTargetElement();
    const auto& id = element->GetId();
    if (e.GetId() == Event::Click && element->GetTagName() == "button") {
      click(id);
    } else if (id == "header" && (e.GetId() == Event::Dragstart || e.GetId() == Event::Drag)) {
      Rml::Vector2i mouse{e.GetParameter("mouse_x", 0), e.GetParameter("mouse_y", 0)};
      auto box = bounds();
      if (e.GetId() == Event::Dragstart) {
        grab = mouse - Rml::Vector2i{int(box.left), int(box.top)};
      } else {
        const auto size = context->GetDimensions();
        auto* body = get("panel");
        body->SetProperty("right", "auto");
        body->SetProperty("bottom", "auto");
        body->SetProperty("margin", "0");
        pixels(
          body,
          "left",
          float(std::clamp(mouse.x - grab.x, 0, size.x - int(box.right - box.left)))
        );
        pixels(
          body,
          "top",
          float(std::clamp(mouse.y - grab.y, 0, size.y - int(box.bottom - box.top)))
        );
      }
    } else if (auto* input = dynamic_cast<Input*>(element)) {
      update(*input, e);
    }
  }

  bool draw(EditorPanel& current, unsigned epoch, const EditorTarget& target) {
    const auto size = ImGui::GetIO().DisplaySize;
    const Rml::Vector2i dims{int(size.x), int(size.y)};
    if (dims.x < 350 || dims.y < 260) {
      return false;
    }
    const bool resized = context->GetDimensions() != dims;
    if (generation != epoch || resized) {
      syncing = true;
      context->SetDimensions(dims);
      context->SetDensityIndependentPixelRatio(density(size));
      if (generation && !load()) {
        return false;
      }
      reported = false;
      modifiers = 0;
      generation = epoch;
      configure();
      context->Update();
    }
    action = EditorAction::none;
    feed(*context, events, modifiers, action);
    if (action == EditorAction::apply || action == EditorAction::cancel) {
      return true;
    }
    ImGui::SetMouseCursor(cursor);
    if (const auto* message = current.take_message_text()) {
      get("toast")->SetInnerRML(message);
      get("toast")->SetClass("hidden", false);
      hide_at = GetElapsedTime() + 3;
    }
    if (hide_at && GetElapsedTime() >= hide_at) {
      hide_at = 0;
      get("toast")->SetClass("hidden", true);
    }
    context->Update();
    if (scroll) {
      auto* body = get("scroll");
      body->ScrollTo(
        {0, body->GetScrollHeight() - body->GetClientHeight()},
        Rml::ScrollBehavior::Smooth
      );
      scroll = false;
    }
    auto box = bounds();
    if (box.right <= box.left || box.bottom <= box.top) {
      return false;
    }
    auto& hud = current.values.preview;
    auto previous = hud;
    current.preview_at(
      {float(box.left), float(box.top)},
      {float(box.right - box.left), float(box.bottom - box.top)},
      events
    );
    if (previous.x != hud.x || previous.y != hud.y) {
      fill(0, std::to_string(hud.x));
      fill(1, std::to_string(hud.y));
      context->Update();
    }
    backend.begin();
    return context->Render() && backend.upload(target, box);
  }
};

RmlEditor::RmlEditor() = default;
RmlEditor::~RmlEditor() = default;

void RmlEditor::prepare(LogCallback logger) noexcept {
  if (impl_) {
    return;
  }
  try {
    auto candidate = std::make_unique<Impl>();
    candidate->logger = logger;
    if (candidate->prepare()) {
      impl_ = std::move(candidate);
      if (logger) {
        logger(LogLevel::debug, "RmlUi embedded editor ready");
      }
      return;
    }
  } catch (...) {
  }
  if (logger) {
    logger(LogLevel::warn, "RmlUi setup failed, using ImGui editor");
  }
}

editor_input::InputEvents* RmlEditor::input_events() noexcept {
  return impl_ && !impl_->failed ? &impl_->events : nullptr;
}

bool RmlEditor::draw(
  EditorPanel& panel,
  unsigned generation,
  const EditorTarget& target,
  EditorAction& action
) {
  if (!impl_ || impl_->failed) {
    return false;
  }
  auto& ui = *impl_;
  ui.panel = &panel;
  bool success = false;
  try {
    success = ui.draw(panel, generation, target);
  } catch (...) {
  }
  ui.panel = nullptr;
  if (!success) {
    ui.failed = true;
    if (ui.logger) {
      ui.logger(LogLevel::warn, "RmlUi frame failed, using ImGui editor");
    }
    return false;
  }
  action = ui.action;
  return true;
}

bool RmlEditor::draw_apply(const EditorTarget& target, bool confirmed) noexcept {
  if (!impl_ || impl_->failed) {
    return false;
  }
  auto& ui = *impl_;
  try {
    if (!confirmed) {
      return ui.backend.replay(target);
    }
    // No input, draft updates or preview overrides after a successful Apply.
    ui.get("toast")->SetClass("hidden", true);
    ui.get("apply")->SetClass("confirmed", true);
    ui.context->Update();
    ui.backend.begin();
    return ui.context->Render() && ui.backend.upload(target, ui.bounds());
  } catch (...) {
    return false;
  }
}

PanelFrame RmlEditor::prepare_frame(const EditorTarget& target, bool visible, float seconds) {
  if (!impl_ || impl_->failed) {
    return {};
  }
  const float opacity = impl_->fade.advance(visible, seconds);
  if (opacity <= 0 || (!visible && !impl_->backend.replay(target))) {
    return {};
  }
  return {impl_->backend.panel_bounds(), opacity};
}

void RmlEditor::record(ID3D12GraphicsCommandList* list, const EditorTarget& target, float opacity) {
  impl_->backend.record(list, target, opacity);
  if (!impl_->reported && impl_->logger) {
    impl_->logger(LogLevel::debug, "RmlUi DX12 editor recorded");
    impl_->reported = true;
  }
}

void RmlEditor::release_gpu() noexcept {
  if (impl_) {
    impl_->backend.release_gpu();
    impl_->fade.reset();
    impl_->reported = false;
    impl_->failed = false;
  }
}
} // namespace phi::render
