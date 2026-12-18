#include "preview/panel.hpp"
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi_Include_Windows.h>
#include <cmath>
#include <cstdio>
#include <fstream>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #c);                                  \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
namespace fs = std::filesystem;
using namespace Rml;

struct Headless final : RenderInterface {
  CompiledGeometryHandle CompileGeometry(Span<const Vertex>, Span<const int>) override {
    return 1;
  }
  void RenderGeometry(CompiledGeometryHandle, Vector2f, TextureHandle) override {}
  void ReleaseGeometry(CompiledGeometryHandle) override {}
  TextureHandle LoadTexture(Vector2i& size, const String&) override {
    size = {56, 56};
    return 1;
  }
  TextureHandle GenerateTexture(Span<const Rml::byte>, Vector2i) override {
    return 1;
  }
  void ReleaseTexture(TextureHandle) override {}
  CompiledShaderHandle CompileShader(const String&, const Dictionary&) override {
    return 1;
  }
  void ReleaseShader(CompiledShaderHandle) override {}
  CompiledFilterHandle CompileFilter(const String&, const Dictionary&) override {
    return 1;
  }
  void ReleaseFilter(CompiledFilterHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(Rectanglei) override {}
};

struct Clock final : SystemInterface {
  double now = 0;
  double GetElapsedTime() override {
    return now;
  }
  bool LogMessage(Log::Type, const String& message) override {
    std::fprintf(stderr, "%s\n", message.c_str());
    return true;
  }
};

int test(Clock& clock) {
  CHECK(phi::preview::load_fonts());
  auto* ui = CreateContext("test", {1600, 960});
  CHECK(ui);
  phi::preview::Panel panel(*ui);
  CHECK(panel.reload());
  const auto frame = [&](double dt = .016) {
    clock.now += dt;
    panel.tick();
    ui->Update();
    ui->Render();
  };
  auto get = [&](const char* id) { return ui->GetDocument(0)->GetElementById(id); };
  auto input = [&](const char* id) { return static_cast<ElementFormControlInput*>(get(id)); };
  auto move = [&](const char* id) {
    auto* button = get(id);
    int x = int(button->GetAbsoluteLeft() + button->GetOffsetWidth() / 2);
    int y = int(button->GetAbsoluteTop() + button->GetOffsetHeight() / 2);
    ui->ProcessMouseMove(x, y, 0);
    return Vector2i{x, y};
  };
  auto click = [&](const char* id) {
    move(id);
    ui->ProcessMouseButtonDown(0, 0);
    ui->ProcessMouseButtonUp(0, 0);
    frame();
  };
  auto drag = [&](const char* id) {
    auto pos = move(id);
    ui->ProcessMouseButtonDown(0, 0);
    ui->ProcessMouseMove(pos.x - 10, pos.y + 4, 0);
    frame();
    ui->ProcessMouseMove(pos.x - 60, pos.y + 15, 0);
    ui->ProcessMouseButtonUp(0, 0);
    frame();
  };
  frame();
  CHECK(get("gilded")->IsClassSet("selected"));
  CHECK(get("glass")->IsClassSet("selected"));
  CHECK(!get("compact")->IsClassSet("selected"));
  CHECK(!get("classic")->IsClassSet("selected"));
  CHECK(ui->GetDocument(0)->IsClassSet("gilded"));
  CHECK(ui->GetDocument(0)->IsClassSet("glass"));
  drag("marker");
  CHECK(input("x")->GetValue() == "290");
  CHECK(input("y")->GetValue() == "-295");
  click("volume-bar");
  CHECK(input("volume")->GetValue() == "50");
  click("reset");
  CHECK(input("volume")->GetValue() == "100");
  click("x-plus");
  CHECK(input("x")->GetValue() == "351");
  CHECK(get("inline")->IsClassSet("selected"));
  const auto button_width = get("apply")->GetOffsetWidth();
  const auto button_left = get("apply")->GetAbsoluteLeft();
  const auto confirmation_centered = [&] {
    auto* button = get("apply");
    auto* label = get("applied-label");
    const auto left = get("applied-tick")->GetAbsoluteLeft();
    const auto right = label->GetAbsoluteLeft() + label->GetOffsetWidth();
    const auto center = button->GetAbsoluteLeft() + button->GetOffsetWidth() / 2.f;
    return std::abs((left + right) / 2.f - center) <= .5f;
  };
  click("apply");
  CHECK(get("apply")->IsClassSet("confirmed"));
  CHECK(get("applied-tick")->GetParentNode() == get("apply-after"));
  CHECK(get("applied-label")->GetParentNode() == get("apply-after"));
  CHECK(get("apply-before")->GetProperty<float>("opacity") == 1.f);
  CHECK(get("apply-after")->GetProperty<float>("opacity") == 0.f);
  CHECK(get("tick-up")->GetOffsetWidth() == 0);
  // Advance the animation across actual frame boundaries, including its first update.
  for (int i = 0; i < 6; ++i) {
    frame();
  }
  CHECK(get("tick-down")->GetOffsetHeight() > 0 && get("tick-down")->GetOffsetHeight() < 8);
  CHECK(get("tick-up")->GetOffsetWidth() == 0);
  frame(.1);
  CHECK(get("tick-up")->GetOffsetWidth() > 0 && get("tick-up")->GetOffsetWidth() < 14);
  CHECK(confirmation_centered());
  frame(.19);
  CHECK(get("apply-before")->GetProperty<float>("opacity") == 0.f);
  CHECK(get("apply-after")->GetProperty<float>("opacity") == 1.f);
  CHECK(get("tick-up")->GetOffsetWidth() == 14);
  CHECK(confirmation_centered());
  CHECK(
    get("apply")->GetOffsetWidth() == button_width && get("apply")->GetAbsoluteLeft() == button_left
  );
  frame(.4);
  CHECK(get("panel")->IsClassSet("hidden"));
  click("reopen");
  click("notice");
  frame(.34);
  frame(.22);
  CHECK(get("panel")->IsClassSet("hidden"));
  CHECK(!get("receipt")->IsClassSet("hidden") && get("receipt")->IsClassSet("notice"));
  CHECK(get("check-short")->GetOffsetHeight() > 0);
  frame(.3);
  CHECK(get("check-long")->GetOffsetWidth() == 16);
  frame(2.5);
  CHECK(get("receipt")->IsClassSet("hidden") && !get("panel")->IsClassSet("hidden"));
  click("x-minus");
  click("inline");
  frame(.46);
  CHECK(get("apply")->IsClassSet("confirmed") && get("applied-tick"));
  CHECK(get("applied-tick")->GetAbsoluteLeft() > get("apply")->GetAbsoluteLeft());
  frame(.7);
  CHECK(get("panel")->IsClassSet("hidden"));
  frame(.4);
  CHECK(!get("panel")->IsClassSet("hidden") && !get("apply")->IsClassSet("confirmed"));
  click("banner");
  frame(.62);
  CHECK(get("receipt")->IsClassSet("banner") && !get("receipt")->IsClassSet("hidden"));
  CHECK(
    std::abs(get("receipt")->GetAbsoluteLeft() + get("receipt")->GetOffsetWidth() / 2 - 800) < 1
  );
  click("seal");
  frame(.7);
  CHECK(get("receipt")->IsClassSet("seal") && !get("receipt")->IsClassSet("hidden"));
  click("replay");
  frame(.8);
  CHECK(get("receipt")->IsClassSet("seal") && !get("receipt")->IsClassSet("hidden"));
  frame(2.);
  CHECK(!get("panel")->IsClassSet("hidden"));
  CHECK(input("x")->GetValue() == "350");
  click("cancel");
  CHECK(get("receipt")->IsClassSet("hidden"));
  CHECK(get("panel")->IsClassSet("hidden"));
  click("reopen");
  CHECK(!get("panel")->IsClassSet("hidden"));
  CHECK(input("x")->GetValue() == "351");
  click("toggle");
  CHECK(get("marker")->IsClassSet("hidden"));
  click("toggle");
  const auto baseline = get("panel")->GetOffsetHeight();
  auto close_centered = [&]() {
    auto* button = get("close");
    auto* mark = get("close-mark");
    if (!mark || mark->GetOffsetWidth() <= 0 || mark->GetOffsetWidth() != mark->GetOffsetHeight()) {
      return false;
    }
    const auto dx = mark->GetAbsoluteLeft() - button->GetAbsoluteLeft();
    const auto dy = mark->GetAbsoluteTop() - button->GetAbsoluteTop();
    return std::abs(2 * dx + mark->GetOffsetWidth() - button->GetOffsetWidth()) <= 1.f &&
      std::abs(2 * dy + mark->GetOffsetHeight() - button->GetOffsetHeight()) <= 1.f;
  };
  CHECK(close_centered());
  auto footer_gap = [&]() {
    auto* row = get("diagnostics");
    return get("footer")->GetAbsoluteTop() - row->GetAbsoluteTop() - row->GetOffsetHeight();
  };
  auto equal_actions = [&]() {
    // Transparent borders can shrink the visible hover fill inside an equal layout box.
    auto* apply = get("apply");
    for (auto id : {"reset", "cancel"}) {
      auto* action = get(id);
      if (
        action->GetClientHeight() != apply->GetClientHeight() ||
        action->GetClientWidth() != apply->GetClientWidth() ||
        action->GetAbsoluteTop() != apply->GetAbsoluteTop()
      ) {
        return false;
      }
    }
    return std::round(apply->GetClientWidth()) == apply->GetClientWidth();
  };
  CHECK(equal_actions());
  CHECK(std::abs(footer_gap()) < 1.f);
  ui->SetDimensions({2560, 1440});
  ui->SetDensityIndependentPixelRatio(1.25f);
  frame();
  CHECK(close_centered());
  CHECK(get("close")->GetOffsetWidth() == 40 && get("close-mark")->GetOffsetWidth() == 20);
  ui->SetDimensions({2400, 1440});
  ui->SetDensityIndependentPixelRatio(1.5f);
  frame();
  CHECK(close_centered());
  CHECK(equal_actions());
  CHECK(std::abs(footer_gap()) < 1.f);
  click("compact");
  CHECK(equal_actions());
  CHECK(std::abs(footer_gap()) < 1.f);
  click("inline");
  frame(.35);
  frame(.38);
  CHECK(confirmation_centered());
  frame(1.);
  ui->SetDensityIndependentPixelRatio(1.f);
  ui->SetDimensions({1280, 720});
  frame();
  CHECK(!get("classic")->IsClassSet("selected"));
  CHECK(get("panel")->GetOffsetHeight() < baseline);
  CHECK(equal_actions());
  CHECK(get("scroll")->GetScrollHeight() <= get("scroll")->GetClientHeight());
  CHECK(std::abs(footer_gap()) < 1.f);
  CHECK(panel.reload());
  frame();
  for (auto id : {"gilded", "glass", "compact"}) {
    CHECK(get(id)->IsClassSet("selected"));
  }
  click("glass");
  CHECK(!get("glass")->IsClassSet("selected"));
  CHECK(get("gilded")->IsClassSet("selected"));
  CHECK(get("compact")->IsClassSet("selected"));
  ui->SetDimensions({1600, 960});
  frame();
  drag("header");
  click("compact");
  frame();
  CHECK(get("panel")->GetAbsoluteTop() + get("panel")->GetOffsetHeight() <= 960);
  click("classic");
  CHECK(get("classic")->IsClassSet("selected"));
  CHECK(!get("gilded")->IsClassSet("selected"));
  CHECK(!get("glass")->IsClassSet("selected"));
  CHECK(!get("compact")->IsClassSet("selected"));
  CHECK(get("panel")->GetOffsetHeight() == baseline);
  click("compact");
  click("atlas");
  frame(.4);
  CHECK(!get("compact")->IsClassSet("selected"));
  CHECK(get("rose")->IsVisible());
  CHECK(input("x")->GetValue() == "351");
  click("lagoon");
  frame(.4);
  CHECK(get("radar")->IsVisible());
  CHECK(!get("sound-group")->IsVisible());
  auto tab_top = get("sound-tab")->GetAbsoluteTop();
  click("sound-tab");
  frame(.4);
  CHECK(get("sound-group")->IsVisible());
  CHECK(!get("indicator-group")->IsVisible());
  CHECK(get("sound-tab")->GetAbsoluteTop() == tab_top);
  click("radius-tab");
  frame(.4);
  click("radius-bar");
  CHECK(get("distance")->GetInnerRML() == input("radius")->GetValue() + " m");
  CHECK(input("radius")->GetValue() != "15");
  std::ofstream("preview/looks.rcss", std::ios::app) << "\n.lagoon #panel { width: 430dp; }\n";
  frame(.2);
  frame(.2);
  frame(.4);
  CHECK(get("panel")->GetOffsetWidth() == 430);
  CHECK(get("radius-tab")->IsClassSet("selected"));
  CHECK(get("radius-group")->IsVisible());
  click("relay");
  frame(.4);
  CHECK(get("indicator-group")->GetAbsoluteLeft() < get("sound-group")->GetAbsoluteLeft());
  ui->SetDimensions({960, 720});
  frame();
  CHECK(get("indicator-group")->GetAbsoluteTop() < get("sound-group")->GetAbsoluteTop());
  CHECK(get("scroll")->GetScrollHeight() > get("scroll")->GetClientHeight());
  ui->SetDimensions({1600, 960});
  frame();
  click("classic");
  frame(.4);
  CHECK(input("x")->GetValue() == "351");
  click("diagnostics");
  CHECK(get("details")->IsClassSet("open"));
  for (int i = 0; i < 60; ++i) {
    frame();
  }
  CHECK(get("scroll")->GetScrollTop() > 50);
  auto* row = get("diagnostics");
  auto* mode = get("mode");
  const auto inset = get("arrow")->GetAbsoluteLeft() - row->GetAbsoluteLeft();
  const auto right = row->GetAbsoluteLeft() + row->GetOffsetWidth();
  CHECK(
    inset >= 10 && std::abs(right - mode->GetAbsoluteLeft() - mode->GetOffsetWidth() - inset) <= 1.f
  );
  const auto gap = get("off")->GetAbsoluteTop() - row->GetAbsoluteTop() - row->GetOffsetHeight();
  const auto next_gap =
    get("copy")->GetAbsoluteTop() - get("off")->GetAbsoluteTop() - get("off")->GetOffsetHeight();
  CHECK(gap >= 12 && std::abs(gap - next_gap) <= 1.f);
  click("detailed");
  CHECK(get("mode")->GetInnerRML() == "Detailed");
  ui->SetDimensions({1280, 720});
  frame();
  get("scroll")->SetScrollTop(120);
  input("volume")->Focus();
  input("volume")->SetValue("73");
  input("volume")->SetSelectionRange(0, 1);
  frame();
  const auto scroll = get("scroll")->GetScrollTop();
  std::ofstream("preview/theme.rcss", std::ios::app) << "\n#panel { width: 424dp; }\n";
  frame(.2);
  frame(.2);
  CHECK(get("panel")->GetOffsetWidth() == 424);
  CHECK(get("scroll")->GetScrollTop() == scroll);
  CHECK(get("details")->IsClassSet("open"));
  CHECK(get("mode")->GetInnerRML() == "Detailed");
  CHECK(ui->GetFocusElement() == get("volume"));
  CHECK(input("volume")->GetValue() == "73");
  int first = 0, last = 0;
  String selected;
  input("volume")->GetSelection(&first, &last, &selected);
  CHECK(selected == "7");
  ui->ProcessKeyDown(Input::KI_RETURN, 0);
  ui->ProcessKeyUp(Input::KI_RETURN, 0);
  frame();
  CHECK(input("volume-bar")->GetAttribute("value", 0) == 73);
  std::ifstream file("preview/editor.rml");
  String markup(std::istreambuf_iterator<char>(file), {});
  file.close();
  markup.insert(markup.find("</body>"), "<div id=\"added\"/>");
  std::ofstream("preview/editor.rml") << markup;
  frame(.2);
  frame(.2);
  CHECK(get("added"));
  CHECK(input("volume")->GetValue() == "73");
  std::ofstream("preview/editor.rml") << "<rml><head/><body/></rml>";
  frame(.2);
  frame(.2);
  CHECK(input("x")->GetValue() == "351");
  CHECK(get("added"));
  float left = get("panel")->GetAbsoluteLeft();
  float top = get("panel")->GetAbsoluteTop();
  drag("header");
  CHECK(get("panel")->GetAbsoluteLeft() == left - 60);
  CHECK(std::abs(get("panel")->GetAbsoluteTop() - top - 15) < 1);
  return 0;
}
} // namespace

int main(int argc, char** argv) {
  CHECK(argc == 2);
  for (auto file : {"theme.rcss", "looks.rcss", "feedback.rcss", "editor.rml"}) {
    fs::copy_file(
      fs::path(argv[1]) / file,
      fs::path("preview") / file,
      fs::copy_options::overwrite_existing
    );
  }
  Headless render;
  Clock clock;
  Rml::SetRenderInterface(&render);
  Rml::SetSystemInterface(&clock);
  CHECK(Rml::Initialise());
  const int result = test(clock);
  Rml::Shutdown();
  return result;
}
