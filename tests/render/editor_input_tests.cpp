#include "render/editor_input.hpp"
#include <commctrl.h>
#include <imgui.h>
#include <atomic>
#include <thread>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
namespace input = phi::render::editor_input;
std::atomic<HWND> g_host = nullptr;
std::atomic<bool> g_stalled = false;

LRESULT CALLBACK
existing_mod(HWND window, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR) {
  switch (message) {
  case WM_CLOSE:
  case WM_SYSCOMMAND:
  case WM_CHAR:
  case WM_KEYDOWN:
  case WM_KEYUP:
  case WM_SYSKEYDOWN:
  case WM_MOUSEMOVE:
  case WM_LBUTTONUP:
  case WM_RBUTTONUP:
  case WM_RBUTTONDOWN:
  case WM_XBUTTONUP:
  case WM_LBUTTONDOWN:
  case WM_MOUSEWHEEL:
  case WM_APP:
    return 42;
  case WM_APP + 1:
    g_stalled = true;
    for (int i = 0; i < 2000 && g_stalled; ++i) {
      Sleep(1);
    }
    return 0;
  }
  return DefSubclassProc(window, message, wparam, lparam);
}

void host_thread(std::stop_token stop) {
  // Never show or focus the test window. No global input or cursor manipulation.
  const auto host = CreateWindowExW(
    0,
    L"STATIC",
    L"",
    WS_POPUP,
    0,
    0,
    640,
    480,
    nullptr,
    nullptr,
    GetModuleHandleW(nullptr),
    nullptr
  );
  if (!host || !SetWindowSubclass(host, existing_mod, 1, 0)) {
    return;
  }
  g_host = host;
  while (!stop.stop_requested()) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      DispatchMessageW(&message);
    }
    MsgWaitForMultipleObjectsEx(0, nullptr, 10, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
  }
  RemoveWindowSubclass(host, existing_mod, 1);
  DestroyWindow(host);
}

DWORD_PTR send(UINT message, WPARAM wparam = 0, LPARAM lparam = 0) {
  DWORD_PTR result = 0;
  if (!SendMessageTimeoutW(g_host, message, wparam, lparam, SMTO_BLOCK, 2000, &result)) {
    return DWORD_PTR(-1);
  }
  return result;
}

void frame() {
  input::feed(g_host);
  ImGui::NewFrame();
}
} // namespace

int main() {
  // A repeated raw MAKE has no KF_REPEAT bit. A key held before the
  // editor opened must keep its original owner through the first BREAK.
  using input::detail::RawKeyOwner;
  using input::detail::RawKeyRoute;
  using input::detail::route_raw_key;
  auto movement = RawKeyOwner::game;
  CHECK(route_raw_key(movement, true) == RawKeyRoute::suppress_repeat);
  CHECK(route_raw_key(movement, true) == RawKeyRoute::suppress_repeat);
  CHECK(route_raw_key(movement, false) == RawKeyRoute::forward);
  CHECK(movement == RawKeyOwner::none);
  CHECK(route_raw_key(movement, true) == RawKeyRoute::capture);
  CHECK(route_raw_key(movement, true) == RawKeyRoute::capture);
  CHECK(route_raw_key(movement, false) == RawKeyRoute::capture);
  CHECK(route_raw_key(movement, false) == RawKeyRoute::forward);

  std::jthread host(host_thread);
  for (int i = 0; i < 2000 && !g_host; ++i) {
    Sleep(1);
  }
  CHECK(g_host);
  CHECK(!input::start(nullptr));
  CHECK(!input::start(g_host));
  CHECK(!input::focused());
  CHECK(send(WM_LBUTTONUP) == 42);
  CHECK(input::detail::attach(g_host));
  CHECK(!input::detail::attach(g_host));
  CHECK(send(WM_APP) == 42);
  CHECK(send(WM_SYSKEYDOWN, VK_TAB) == 42);
  CHECK(send(WM_KEYDOWN, 'W', MAKELPARAM(1, KF_REPEAT)) == 0);
  CHECK(send(WM_KEYUP, 'W') == 42);
  CHECK(send(WM_KEYUP, VK_SHIFT) == 42);
  CHECK(send(WM_KEYDOWN, 'S') == 0);
  CHECK(send(WM_KEYUP, 'S') == 0);

  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {640, 480};
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

  CHECK(send(WM_MOUSEMOVE, 0, MAKELPARAM(120, 80)) == 0);
  CHECK(send(WM_LBUTTONUP) == 42);
  CHECK(send(WM_RBUTTONUP) == 42);
  CHECK(send(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1)) == 42);
  CHECK(send(WM_RBUTTONDOWN) == 0);
  CHECK(send(WM_RBUTTONUP) == 0);
  frame();
  CHECK(io.MouseDrawCursor && io.MousePos.x == 120 && io.MousePos.y == 80);
  CHECK(!io.MouseDown[0] && !ImGui::IsMouseReleased(0));
  ImGui::EndFrame();
  io.DisplaySize = {1280, 960};
  frame();
  CHECK(io.MousePos.x == 240 && io.MousePos.y == 160);
  ImGui::EndFrame();

  // The RmlUi path must retain both click coordinates and the newer motion
  // without waiting for ImGui to consume down/up on subsequent frames.
  input::InputEvents events;
  CHECK(send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(120, 80)) == 0);
  CHECK(send(WM_LBUTTONUP, 0, MAKELPARAM(122, 81)) == 0);
  CHECK(send(WM_MOUSEMOVE, 0, MAKELPARAM(170, 98)) == 0);
  CHECK(send(WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA)) == 0);
  CHECK(send(WM_MOUSEMOVE, 0, MAKELPARAM(200, 100)) == 0);
  input::feed(g_host, &events);
  ImGui::NewFrame();
  using Edge = input::InputEvent::Kind;
  CHECK(events.size() == 3);
  CHECK(events[0].kind == Edge::press && events[0].x == 240 && events[0].y == 160);
  CHECK(events[1].kind == Edge::release && events[1].x == 244 && events[1].y == 162);
  CHECK(events[2].kind == Edge::wheel && events[2].x == 340 && events[2].wheel == 1);
  CHECK(io.MousePos.x == 400 && io.MousePos.y == 200 && !io.MouseDown[0]);
  ImGui::EndFrame();
  input::feed(g_host, &events);
  ImGui::NewFrame();
  CHECK(events.empty() && !ImGui::IsMouseReleased(0));
  ImGui::EndFrame();

  // Modifier snapshots, text and clicks must keep their original order.
  // ImGui owns only the cursor while the RmlUi event stream is active.
  CHECK(send(WM_KEYDOWN, VK_CONTROL) == 0);
  CHECK(send(WM_KEYDOWN, 'A') == 0);
  CHECK(send(WM_KEYUP, 'A') == 0);
  CHECK(send(WM_KEYUP, VK_CONTROL) == 0);
  CHECK(send(WM_CHAR, '1') == 0);
  CHECK(send(WM_CHAR, '7') == 0);
  CHECK(send(WM_CHAR, '5') == 0);
  CHECK(send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(100, 50)) == 0);
  CHECK(send(WM_LBUTTONUP, 0, MAKELPARAM(105, 50)) == 0);
  input::feed(g_host, &events);
  ImGui::NewFrame();
  CHECK(events.size() == 9);
  CHECK(events[0].kind == Edge::key_down && events[0].value == ImGuiMod_Ctrl);
  CHECK(events[1].kind == Edge::key_down && events[1].value == ImGuiKey_A && events[1].ctrl);
  CHECK(events[2].kind == Edge::key_up && events[2].value == ImGuiKey_A && events[2].ctrl);
  CHECK(events[3].kind == Edge::key_up && !events[3].ctrl);
  CHECK(events[4].kind == Edge::character && events[4].value == '1');
  CHECK(events[5].kind == Edge::character && events[5].value == '7');
  CHECK(events[6].kind == Edge::character && events[6].value == '5');
  CHECK(events[7].kind == Edge::press && events[7].x == 200);
  CHECK(events[8].kind == Edge::release && events[8].x == 210);
  CHECK(io.InputQueueCharacters.empty() && !io.KeyCtrl && !ImGui::IsKeyDown(ImGuiKey_A));
  CHECK(io.MousePos.x == 210 && io.MousePos.y == 100);
  ImGui::EndFrame();

  CHECK(send(WM_LBUTTONDOWN) == 0);
  CHECK(send(WM_LBUTTONUP) == 0);
  frame();
  CHECK(ImGui::IsMouseClicked(0));
  ImGui::EndFrame();
  frame();
  CHECK(ImGui::IsMouseReleased(0));
  ImGui::EndFrame();
  CHECK(send(WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA)) == 0);
  frame();
  CHECK(io.MouseWheel == 1);
  ImGui::EndFrame();
  CHECK(send(WM_CHAR, '1') == 0);
  CHECK(send(WM_CHAR, 'a') == 0);
  CHECK(send(WM_CHAR, '-') == 0);
  frame();
  CHECK(io.InputQueueCharacters.Size == 2);
  CHECK(io.InputQueueCharacters[0] == '1' && io.InputQueueCharacters[1] == '-');
  ImGui::EndFrame();
  CHECK(send(WM_KEYDOWN, VK_BACK) == 0);
  CHECK(send(WM_KEYDOWN, VK_RETURN) == 0);
  frame();
  CHECK(ImGui::IsKeyDown(ImGuiKey_Backspace) && ImGui::IsKeyDown(ImGuiKey_Enter));
  ImGui::EndFrame();
  CHECK(send(WM_LBUTTONDOWN) == 0);
  frame();
  CHECK(io.MouseDown[0]);
  ImGui::EndFrame();

  input::stop();
  input::stop();
  CHECK(send(WM_LBUTTONDOWN) == 42 && send(WM_KEYDOWN, VK_RETURN) == 42);
  frame();
  CHECK(!io.MouseDrawCursor && !io.MouseDown[0] && !ImGui::IsKeyDown(ImGuiKey_Enter));
  ImGui::EndFrame();
  CHECK(input::detail::attach(g_host));
  CHECK(send(WM_SYSKEYDOWN, VK_F4) == 42);
  CHECK(send(WM_SYSCOMMAND, SC_MINIMIZE) == 42);
  CHECK(send(WM_KEYDOWN, VK_F4) == 0);
  CHECK(send(WM_KEYUP, VK_F4) == 0);
  CHECK(send(WM_CHAR, '7') == 0);
  send(WM_KILLFOCUS);
  CHECK(send(WM_CHAR, '9') == 42);
  frame();
  CHECK(!io.MouseDrawCursor && io.InputQueueCharacters.empty());
  ImGui::EndFrame();
  input::stop();

  CHECK(input::detail::attach(g_host));
  send(WM_SIZE, SIZE_RESTORED, MAKELPARAM(800, 600));
  CHECK(send(WM_MOUSEMOVE) == 42);
  input::stop();

  // The game can ask for confirmation on the same window without a focus change.
  struct ExitRequest {
    UINT message;
    WPARAM wparam;
    LPARAM lparam;
  };
  for (const auto& request : {
         ExitRequest{WM_SYSKEYDOWN, VK_F4, MAKELPARAM(1, KF_ALTDOWN)},
         ExitRequest{WM_SYSCOMMAND, SC_CLOSE | 1, 0},
         ExitRequest{WM_CLOSE, 0, 0},
       }) {
    CHECK(input::detail::attach(g_host));
    CHECK(send(WM_CHAR, '7') == 0);
    CHECK(send(request.message, request.wparam, request.lparam) == 42);
    CHECK(send(WM_KEYDOWN, VK_SPACE) == 42);
    CHECK(send(WM_LBUTTONDOWN) == 42 && send(WM_LBUTTONUP) == 42);
    frame();
    CHECK(!io.MouseDrawCursor && io.InputQueueCharacters.empty());
    ImGui::EndFrame();
    input::stop();
  }

  CHECK(input::detail::attach(g_host));
  CHECK(PostMessageW(g_host, WM_APP + 1, 0, 0));
  for (int i = 0; i < 2000 && !g_stalled; ++i) {
    Sleep(1);
  }
  CHECK(g_stalled);
  input::stop();
  CHECK(g_stalled);
  g_stalled = false;
  CHECK(send(WM_LBUTTONDOWN) == 42);
  CHECK(input::detail::attach(g_host));
  CHECK(send(WM_LBUTTONDOWN) == 0);
  input::stop();
  ImGui::DestroyContext();
}
