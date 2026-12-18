#include "preview/panel.hpp"
#include <RmlUi_Backend.h>
#include <RmlUi_Platform_Win32.h>
#include <algorithm>
#include <fstream>

namespace {
class System final : public SystemInterface_Win32 {
public:
  bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
    if (type <= Rml::Log::LT_WARNING) {
      std::ofstream("build/preview/preview.log", std::ios::app) << message << '\n';
    }
    return true;
  }
};

int run(Rml::Vector2i size) {
  wchar_t dir[MAX_PATH]{};
  GetWindowsDirectoryW(dir, MAX_PATH);
  const auto font = std::filesystem::path(dir) / "Fonts";
  if (!Rml::LoadFontFace((font / "seguisb.ttf").string(), "Hud", Rml::Style::FontStyle::Normal)) {
    return 1;
  }
  auto* context = Rml::CreateContext("preview", size);
  if (!context) {
    return 1;
  }
  phi::preview::Panel panel(*context);
  if (!panel.reload()) {
    return 1;
  }
  context->RequestNextUpdate(0);
  while (Backend::ProcessEvents(context, nullptr, true)) {
    panel.tick();
    context->Update();
    // Let Win32 sleep between animations, but wake up for live edits.
    context->RequestNextUpdate(.12);
    Backend::BeginFrame();
    context->Render();
    Backend::PresentFrame();
  }
  return 0;
}
} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  std::filesystem::current_path(PREVIEW_ROOT);
  std::ofstream("build/preview/preview.log") << "Pirate Hat HUD preview\n";
  Rml::Vector2i size{1600, 960};
  RECT work{};
  if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
    size.x = std::min(size.x, int(work.right - work.left) - 48);
    size.y = std::min(size.y, int(work.bottom - work.top) - 80);
  }
  if (!Backend::Initialize("Pirate Hat HUD  |  RmlUi Preview", size.x, size.y, true)) {
    return 1;
  }
  System system;
  system.SetWindow(GetActiveWindow());
  Rml::SetSystemInterface(&system);
  Rml::SetRenderInterface(Backend::GetRenderInterface());
  int result = 1;
  if (Rml::Initialise()) {
    result = run(size);
    Rml::Shutdown();
  }
  Backend::Shutdown();
  if (result) {
    MessageBoxW(nullptr, L"Check build/preview/preview.log", L"Preview error", MB_ICONERROR);
  }
  return result;
}
