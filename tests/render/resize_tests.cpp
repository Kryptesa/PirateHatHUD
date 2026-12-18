#include "render/dx12_renderer.hpp"
#include "render/editor.hpp"
#include "render/editor_input.hpp"
#include <imgui.h>
#include <algorithm>
#include <string>
#include <vector>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

// Exercise the real editor and command list without stealing foreground focus.
namespace phi::render::editor_input {
static HWND captured{};
bool start(HWND window) {
  captured = window;
  return true;
}
void stop() noexcept {
  captured = nullptr;
}
bool focused() noexcept {
  return captured != nullptr;
}
void feed(HWND window) {
  ImGui::GetIO().MouseDrawCursor = captured == window;
}
} // namespace phi::render::editor_input

namespace {
using phi::render::ComPtr;
using phi::render::Dx12Renderer;

std::vector<std::string> messages;

void capture_log(phi::LogLevel, const char* message) {
  messages.emplace_back(message);
}

auto log_count(const char* fragment) {
  return std::count_if(messages.begin(), messages.end(), [fragment](const auto& message) {
    return message.find(fragment) != std::string::npos;
  });
}

bool logged(const char* fragment) {
  return std::any_of(messages.begin(), messages.end(), [fragment](const auto& message) {
    return message.find(fragment) != std::string::npos;
  });
}

struct Session {
  phi::render::Dx12Renderer renderer;
  HWND window{};

  ~Session() {
    renderer.shutdown();
    if (window) {
      DestroyWindow(window);
    }
    UnregisterClassW(L"PirateHatHUDResizeTest", GetModuleHandleW(nullptr));
  }
};

struct QueueGate {
  ComPtr<ID3D12Fence> fence;
  HANDLE event{CreateEventW(nullptr, FALSE, FALSE, nullptr)};

  ~QueueGate() {
    // Even a failed CHECK must unblock the GPU before Session releases resources.
    if (fence) {
      fence->Signal(1);
    }
    if (event) {
      CloseHandle(event);
    }
  }
};

int check_submission_burst(
  Dx12Renderer& renderer,
  IDXGISwapChain* swap,
  ID3D12Device* device,
  ID3D12CommandQueue* queue,
  DXGI_COLOR_SPACE_TYPE space
) {
  QueueGate gate;
  CHECK(gate.event);
  CHECK(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&gate.fence))));
  CHECK(SUCCEEDED(queue->Wait(gate.fence.Get(), 1)));
  const phi::HudState hud{true, 0, 0, 1.0f};
  const phi::HudState edited{true, 16, -8, 0.5f};
  const auto previous_skips = log_count("GPU ring busy");

  // Deliberately reuse one backbuffer with no Present and no GPU completion.
  // Alternate position and scale while prior SDR or scRGB frames are still in flight.
  // Every submission must have independent allocator/list and ImGui resources.
  for (int i = 0; i < 16; ++i) {
    CHECK(renderer.render(swap, i % 2 == 0 ? hud : edited, space));
  }
  CHECK(!renderer.render(swap, hud, space));
  CHECK(!renderer.render(swap, hud, space));
  CHECK(renderer.ready());
  CHECK(log_count("GPU ring busy") == previous_skips + 1);
  CHECK(logged("visible=yes"));

  // CPU-release the gate, then fence all queued submissions before reusing slot 0.
  CHECK(SUCCEEDED(gate.fence->Signal(1)));
  ComPtr<ID3D12Fence> completed;
  CHECK(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&completed))));
  CHECK(SUCCEEDED(queue->Signal(completed.Get(), 1)));
  CHECK(SUCCEEDED(completed->SetEventOnCompletion(1, gate.event)));
  CHECK(WaitForSingleObject(gate.event, 5000) == WAIT_OBJECT_0);
  CHECK(renderer.render(swap, hud, space));
  return 0;
}
} // namespace

int main() {
  using namespace phi::render;
  Session session;
  WNDCLASSW cls{};
  cls.lpfnWndProc = DefWindowProcW;
  cls.hInstance = GetModuleHandleW(nullptr);
  cls.lpszClassName = L"PirateHatHUDResizeTest";
  CHECK(RegisterClassW(&cls));
  session.window = CreateWindowW(
    cls.lpszClassName,
    L"",
    WS_POPUP,
    0,
    0,
    1280,
    720,
    nullptr,
    nullptr,
    cls.hInstance,
    nullptr
  );
  CHECK(session.window);

  ComPtr<IDXGIFactory4> factory;
  ComPtr<IDXGIAdapter> adapter;
  ComPtr<ID3D12Device> device;
  ComPtr<ID3D12CommandQueue> queue;
  ComPtr<IDXGISwapChain1> swap;
  CHECK(SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory))));
  CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))));
  CHECK(SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
  D3D12_COMMAND_QUEUE_DESC queue_desc{};
  CHECK(SUCCEEDED(device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue))));
  DXGI_SWAP_CHAIN_DESC1 desc{};
  desc.BufferCount = 2;
  desc.Width = 64;
  desc.Height = 64;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.SampleDesc.Count = 1;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  CHECK(SUCCEEDED(
    factory->CreateSwapChainForHwnd(queue.Get(), session.window, &desc, nullptr, nullptr, &swap)
  ));

  auto& renderer = session.renderer;
  Editor editor;
  CHECK(!editor.available() && !editor.show({}));
  renderer.set_logger(capture_log);
  renderer.set_image({1, 1, {255, 255, 255, 255}});
  CHECK(renderer.prepare_shaders());
  CHECK(renderer.initialize(swap.Get(), queue.Get()));
  // The game device here is WARP: diagnostics must describe it even if the
  // machine's default adapter is a physical GPU from a different vendor.
  CHECK(logged("DX12 GPU:"));
  CHECK(logged("vendor=0x1414;"));
  CHECK(logged("software=yes"));
  CHECK(logged("DX12 GPU driver UMD version"));
  CHECK(logged("DX12 swapchain: 64x64; format=28; buffers=2;"));
  CHECK(renderer.ready());
  CHECK(renderer.before_resize(swap.Get()));
  auto result = swap->ResizeBuffers(3, 96, 96, DXGI_FORMAT_UNKNOWN, 0);
  CHECK(SUCCEEDED(result));
  renderer.after_resize(swap.Get(), result);
  CHECK(renderer.state() == RendererState::resizing);

  // Neither a test presentation, occlusion nor an error confirms a usable chain.
  renderer.after_present(swap.Get(), S_OK, DXGI_PRESENT_TEST);
  renderer.after_present(swap.Get(), DXGI_STATUS_OCCLUDED, 0);
  renderer.after_present(swap.Get(), E_FAIL, 0);
  renderer.after_present(swap.Get(), E_FAIL, 0);
  CHECK(log_count("DX12 Present failed; HRESULT=0x80004005") == 1);
  CHECK(logged("device removed reason=0x00000000; device=available"));
  CHECK(renderer.state() == RendererState::resizing);

  // Model an outer graphics wrapper performing another resize after the hooked
  // implementation returned. No second before_resize: the overlay must still
  // have no references that would make this real DXGI call fail.
  result = swap->ResizeBuffers(2, 128, 128, DXGI_FORMAT_UNKNOWN, 0);
  CHECK(SUCCEEDED(result));
  renderer.after_resize(swap.Get(), result);
  renderer.after_present(nullptr, S_OK, 0);
  CHECK(renderer.state() == RendererState::resizing);
  result = swap->Present(0, 0);
  CHECK(SUCCEEDED(result));
  // The test window stays hidden, so DXGI may report occlusion. Inject a successful
  // presentation notification to exercise recovery without opening a visible window.
  renderer.after_present(swap.Get(), S_OK, 0);
  CHECK(renderer.ready());
  CHECK(logged("DX12 swapchain: 128x128; format=28; buffers=2;"));

  // Exercise submission and another resize with the recovered backend/resources.
  CHECK(
    check_submission_burst(
      renderer,
      swap.Get(),
      device.Get(),
      queue.Get(),
      DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709
    ) == 0
  );
  CHECK(log_count("DX12 first overlay frame begin") == 1);
  CHECK(log_count("DX12 first overlay submission begin") == 1);
  CHECK(log_count("DX12 render color space=") == 1);
  EditorValues initial;
  initial.preview.visible = true;
  CHECK(editor.available() && editor.show(initial));
  CHECK(editor.active() && editor_input::focused());
  CHECK(renderer.before_resize(swap.Get()));
  result = swap->ResizeBuffers(3, 1280, 720, DXGI_FORMAT_R16G16B16A16_FLOAT, 0);
  CHECK(SUCCEEDED(result));
  renderer.after_resize(swap.Get(), result);
  result = swap->Present(0, 0);
  CHECK(SUCCEEDED(result));
  renderer.after_present(swap.Get(), S_OK, 0);
  CHECK(renderer.ready());
  CHECK(logged("DX12 swapchain: 1280x720; format=10; buffers=3;"));
  CHECK(
    check_submission_burst(
      renderer,
      swap.Get(),
      device.Get(),
      queue.Get(),
      DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709
    ) == 0
  );

  CHECK(editor.poll() == EditorAction::none);
  CHECK(ImGui::GetDrawData()->TotalVtxCount > 100);
  CHECK(ImGui::GetIO().Fonts->TexData->TexID != ImTextureID_Invalid);
  for (auto format : {DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM}) {
    CHECK(renderer.before_resize(swap.Get()));
    result = swap->ResizeBuffers(2, 1280, 720, format, 0);
    CHECK(SUCCEEDED(result));
    renderer.after_resize(swap.Get(), result);
    renderer.after_present(swap.Get(), S_OK, 0);
    const auto space = format == DXGI_FORMAT_R10G10B10A2_UNORM
      ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
      : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    CHECK(check_submission_burst(renderer, swap.Get(), device.Get(), queue.Get(), space) == 0);
    CHECK(ImGui::GetDrawData()->TotalVtxCount > 100);
    CHECK(editor.poll() == EditorAction::none);
  }
  // No application poll or new HUD snapshot between frames, even with the mod off.
  // The actual SDR image command must already follow the current mouse position.
  auto& io = ImGui::GetIO();
  const auto draw_at = [&](float mouse_x, float mouse_y) {
    io.AddMousePosEvent(mouse_x, mouse_y);
    if (!renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709)) {
      return false;
    }
    for (const auto* list : ImGui::GetDrawData()->CmdLists) {
      for (const auto& cmd : list->CmdBuffer) {
        if (cmd.ElemCount == 6 && !cmd.TexRef._TexData) {
          const auto& vertex = list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[cmd.IdxOffset]];
          return vertex.pos.x == mouse_x - 20 && vertex.pos.y == mouse_y - 20;
        }
      }
    }
    return false;
  };
  CHECK(draw_at(370, 374));
  io.AddMouseButtonEvent(0, true);
  CHECK(draw_at(370, 374));
  for (int step = 1; step <= 8; ++step) {
    CHECK(draw_at(370.f + step, 374.f - step));
  }
  CHECK(editor.values().preview.x == 350);
  io.AddMouseButtonEvent(0, false);
  CHECK(draw_at(378, 366));
  CHECK(editor.poll() == EditorAction::none);
  CHECK(editor.values().preview.x == 358 && editor.values().preview.y == -318);
  editor.close();
  CHECK(!editor_input::focused());
  CHECK(renderer.before_resize(swap.Get()));
  renderer.after_resize(swap.Get(), S_OK);
  renderer.after_present(swap.Get(), S_OK, 0);
  CHECK(renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));
  CHECK(ImGui::GetDrawData()->TotalVtxCount == 0);
  CHECK(editor.show({}));
  // A failed resize must stay disabled even after a later successful Present.
  CHECK(renderer.before_resize(swap.Get()));
  renderer.after_resize(swap.Get(), E_INVALIDARG);
  CHECK(logged("DX12 ResizeBuffers failed; HRESULT=0x80070057"));
  CHECK(renderer.state() == RendererState::faulted);
  CHECK(!editor.available() && editor.poll() == EditorAction::cancel);
  editor.close();
  CHECK(!editor_input::focused());
  renderer.after_present(swap.Get(), S_OK, 0);
  CHECK(renderer.state() == RendererState::faulted);
  CHECK(renderer.shutdown() == ReleaseResult::released);
  CHECK(!editor.available());
  CHECK(SUCCEEDED(swap->ResizeBuffers(2, 64, 64, DXGI_FORMAT_UNKNOWN, 0)));
  return 0;
}
