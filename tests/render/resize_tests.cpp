#include "render/dx12_renderer.hpp"
#include "render/editor.hpp"
#include "render/editor_input.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstdlib>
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
static InputEvents pending;
static float frame_seconds = 1.f / 60.f;
void button(float x, float y, bool down) {
  pending.push_back({down ? InputEvent::Kind::press : InputEvent::Kind::release, x, y});
}
void feed(HWND window, InputEvents* pointer) {
  ImGui::GetIO().DeltaTime = frame_seconds;
  ImGui::GetIO().MouseDrawCursor = captured == window;
  if (pointer) {
    pointer->clear();
    pointer->swap(pending);
  }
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

struct Sample {
  int button, icon;
  int left, right;
};

int check_panel_pixels(
  ID3D12Device* device,
  ID3D12CommandQueue* queue,
  IDXGISwapChain* swap,
  Sample* sample = nullptr
) {
  ComPtr<IDXGISwapChain3> chain;
  CHECK(SUCCEEDED(swap->QueryInterface(IID_PPV_ARGS(&chain))));
  ComPtr<ID3D12Resource> target;
  CHECK(SUCCEEDED(chain->GetBuffer(chain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&target))));
  const auto desc = target->GetDesc();
  CHECK(desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM && desc.Width == 1280 && desc.Height == 720);
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
  UINT64 bytes = 0;
  device->GetCopyableFootprints(&desc, 0, 1, 0, &layout, nullptr, nullptr, &bytes);
  D3D12_HEAP_PROPERTIES heap{};
  heap.Type = D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC buffer{};
  buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  buffer.Width = bytes;
  buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = 1;
  buffer.SampleDesc.Count = 1;
  buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  ComPtr<ID3D12Resource> readback;
  CHECK(SUCCEEDED(device->CreateCommittedResource(
    &heap,
    D3D12_HEAP_FLAG_NONE,
    &buffer,
    D3D12_RESOURCE_STATE_COPY_DEST,
    nullptr,
    IID_PPV_ARGS(&readback)
  )));
  ComPtr<ID3D12CommandAllocator> allocator;
  ComPtr<ID3D12GraphicsCommandList> list;
  CHECK(SUCCEEDED(
    device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))
  ));
  CHECK(SUCCEEDED(device->CreateCommandList(
    0,
    D3D12_COMMAND_LIST_TYPE_DIRECT,
    allocator.Get(),
    nullptr,
    IID_PPV_ARGS(&list)
  )));
  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition = {
    target.Get(),
    D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
    D3D12_RESOURCE_STATE_PRESENT,
    D3D12_RESOURCE_STATE_COPY_SOURCE
  };
  list->ResourceBarrier(1, &barrier);
  D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
  src.pResource = target.Get();
  src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  dst.pResource = readback.Get();
  dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  dst.PlacedFootprint = layout;
  list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
  std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
  ComPtr<ID3D12DescriptorHeap> rtv;
  if (sample) {
    // Simulate the game's next clean frame without presenting a visible window.
    D3D12_DESCRIPTOR_HEAP_DESC view{};
    view.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    view.NumDescriptors = 1;
    CHECK(SUCCEEDED(device->CreateDescriptorHeap(&view, IID_PPV_ARGS(&rtv))));
    auto handle = rtv->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target.Get(), nullptr, handle);
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    list->ResourceBarrier(1, &barrier);
    const float black[4]{0, 0, 0, 1};
    list->ClearRenderTargetView(handle, black, 0, nullptr);
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
  }
  list->ResourceBarrier(1, &barrier);
  CHECK(SUCCEEDED(list->Close()));
  ID3D12CommandList* lists[] = {list.Get()};
  queue->ExecuteCommandLists(1, lists);
  QueueGate gate;
  CHECK(
    gate.event &&
    SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&gate.fence)))
  );
  CHECK(SUCCEEDED(queue->Signal(gate.fence.Get(), 1)));
  CHECK(SUCCEEDED(gate.fence->SetEventOnCompletion(1, gate.event)));
  CHECK(WaitForSingleObject(gate.event, 5000) == WAIT_OBJECT_0);
  void* data = nullptr;
  CHECK(SUCCEEDED(readback->Map(0, nullptr, &data)));
  const auto* rgba = static_cast<const unsigned char*>(data);
  if (sample) {
    sample->button = rgba[600 * layout.Footprint.RowPitch + 1130 * 4];
    sample->icon = rgba[382 * layout.Footprint.RowPitch + 378 * 4];
    sample->left = 1226;
    sample->right = 0;
    for (int y = 597; y < 619; ++y) {
      for (int x = 1124; x < 1222; ++x) {
        if (rgba[y * layout.Footprint.RowPitch + x * 4] < 150) {
          sample->left = std::min(sample->left, x);
          sample->right = std::max(sample->right, x);
        }
      }
    }
    readback->Unmap(0, nullptr);
    return 0;
  }
  // An opaque gold Apply button with a dark label. A fallback or empty
  // command list must not satisfy this just by logging that it was recorded.
  int gold = 0, ink = 0;
  for (unsigned y = 590; y < 624; ++y) {
    for (unsigned x = 1120; x < 1226; ++x) {
      auto* pixel = rgba + y * layout.Footprint.RowPitch + x * 4;
      if (pixel[0] == 231 && pixel[1] == 191 && pixel[2] == 128) {
        ++gold;
      }
      if (pixel[0] < 100 && pixel[1] < 100 && pixel[2] < 100) {
        ++ink;
      }
    }
  }
  readback->Unmap(0, nullptr);
  CHECK(gold > 3000 && ink > 25);
  return 0;
}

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
  CHECK(logged("RmlUi DX12 editor recorded"));
  CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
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
    CHECK(
      log_count("RmlUi DX12 editor recorded") == (format == DXGI_FORMAT_R10G10B10A2_UNORM ? 2 : 3)
    );
    CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
    CHECK(editor.poll() == EditorAction::none);
  }
  CHECK(check_panel_pixels(device.Get(), queue.Get(), swap.Get()) == 0);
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
  editor_input::button(370, 374, true);
  CHECK(draw_at(370, 374));
  for (int step = 1; step <= 8; ++step) {
    CHECK(draw_at(370.f + step, 374.f - step));
  }
  CHECK(editor.values().preview.x == 350);
  editor_input::button(378, 366, false);
  CHECK(draw_at(378, 366));
  CHECK(editor.poll() == EditorAction::none);
  CHECK(editor.values().preview.x == 358 && editor.values().preview.y == -318);
  // Click the RmlUi X stepper and Apply through the shared input channel.
  const auto click = [&](float x, float y) {
    io.AddMousePosEvent(x, y);
    for (bool down : {true, false}) {
      editor_input::button(x, y, down);
      if (!renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709)) {
        return false;
      }
    }
    return true;
  };
  CHECK(click(1031, 206));
  CHECK(editor.poll() == EditorAction::none && editor.values().preview.x == 359);
  CHECK(check_panel_pixels(device.Get(), queue.Get(), swap.Get()) == 0);
  CHECK(click(1173, 607));
  // Only the fading icon remains in ImGui. Input and selection handles are gone.
  CHECK(!io.MouseDrawCursor && ImGui::GetDrawData()->TotalVtxCount == 4);
  CHECK(renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));
  CHECK(!io.MouseDrawCursor && ImGui::GetDrawData()->TotalVtxCount == 4);
  CHECK(editor.poll() == EditorAction::apply && editor.values().preview.x == 359);
  CHECK(renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));
  CHECK(!io.MouseDrawCursor && ImGui::GetDrawData()->TotalVtxCount == 4);
  editor.feedback(EditorMessage::save_failed);
  CHECK(renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));
  CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
  CHECK(editor.poll() == EditorAction::none && editor.values().preview.x == 359);
  editor.close();
  CHECK(editor.show(initial));
  CHECK(click(1200, 403));
  CHECK(editor.poll() == EditorAction::none && !editor.values().preview.visible);
  CHECK(editor.values().preview.x == initial.preview.x);
  CHECK(click(1152, 256));
  const auto draw = [&] {
    return renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
  };
  using Edge = editor_input::InputEvent::Kind;
  auto& pending = editor_input::pending;
  pending.push_back({.kind = Edge::key_down, .value = ImGuiKey_A, .ctrl = true});
  pending.push_back({.kind = Edge::key_up, .value = ImGuiKey_A, .ctrl = true});
  CHECK(draw());
  // Text and the entire click can arrive before a single Present. Apply must
  // commit the text in the field that was focused when the digits arrived.
  for (const char digit : {'1', '7', '5'}) {
    pending.push_back({.kind = Edge::character, .value = digit});
  }
  io.AddMousePosEvent(1173, 607);
  editor_input::button(1173, 607, true);
  editor_input::button(1173, 607, false);
  CHECK(draw());
  CHECK(editor.poll() == EditorAction::apply && editor.values().preview.scale == 1.75f);
  CHECK(!logged("using ImGui editor"));
  editor.close(EditorResult::applied);
  CHECK(!editor_input::focused());
  Sample pixels{};
  const auto sample = [&](float seconds) {
    editor_input::frame_seconds = seconds;
    return draw() && check_panel_pixels(device.Get(), queue.Get(), swap.Get(), &pixels) == 0;
  };
  // The real RmlUi clock advances independently of the simulated ImGui frames.
  CHECK(sample(0.016f));
  CHECK(!editor.active() && !io.MouseDrawCursor && pixels.button > 180);
  CHECK(draw());
  Sleep(300);
  CHECK(sample(0.016f));
  CHECK(pixels.button > 235 && pixels.right - pixels.left >= 65);
  CHECK(std::abs(pixels.left + pixels.right - 2 * 1173) <= 3);
  Sleep(400);
  CHECK(sample(0.25f));
  CHECK(pixels.button == 0);
  CHECK(editor.show(initial));
  io.AddMousePosEvent(630, 210);
  CHECK(sample(0.075f));
  // Apply can still be transitioning from hover on a quick reopen.
  CHECK(pixels.button >= 114 && pixels.button <= 128);
  CHECK(pixels.icon > 90 && pixels.icon < 105);
  CHECK(sample(0.2f));
  CHECK(pixels.button >= 231 && pixels.icon == 255);
  const int full_button = pixels.button;
  editor.close();
  CHECK(sample(0.05f));
  CHECK(!io.MouseDrawCursor && !editor_input::focused());
  CHECK(std::abs(2 * pixels.button - full_button) <= 2);
  CHECK(pixels.icon > 170 && pixels.icon < 185);
  CHECK(sample(0.1f));
  CHECK(pixels.button == 0 && pixels.icon == 0);
  // An opaque SDR preview over Apply must leave the panel visible and clickable.
  auto overlap = initial;
  overlap.preview = {true, 1100, 545, 2.5f};
  CHECK(editor.show(overlap));
  io.AddMousePosEvent(630, 210);
  editor_input::frame_seconds = 0.25f;
  CHECK(draw());
  CHECK(check_panel_pixels(device.Get(), queue.Get(), swap.Get()) == 0);
  CHECK(click(1173, 607));
  CHECK(editor.poll() == EditorAction::apply);
  editor.close();
  CHECK(sample(0.25f));

  // A real detection has no editor. A hidden snapshot may carry new coordinates.
  editor_input::frame_seconds = 0.09f;
  const auto sdr = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
  CHECK(renderer.render(swap.Get(), {true, 350, -310, 1.f}, sdr));
  CHECK(check_panel_pixels(device.Get(), queue.Get(), swap.Get(), &pixels) == 0);
  CHECK(pixels.button == 0 && pixels.icon == 128);
  editor_input::frame_seconds = 0.035f;
  CHECK(renderer.render(swap.Get(), {false, 0, 0, 1.f}, sdr));
  CHECK(check_panel_pixels(device.Get(), queue.Get(), swap.Get(), &pixels) == 0);
  CHECK(pixels.button == 0 && pixels.icon == 40);
  editor_input::frame_seconds = 1.f / 60.f;
  CHECK(renderer.before_resize(swap.Get()));
  CHECK(SUCCEEDED(swap->ResizeBuffers(2, 2560, 1440, DXGI_FORMAT_R8G8B8A8_UNORM, 0)));
  renderer.after_resize(swap.Get(), S_OK);
  renderer.after_present(swap.Get(), S_OK, 0);
  CHECK(renderer.render(swap.Get(), {}, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));
  CHECK(ImGui::GetDrawData()->TotalVtxCount == 0);
  // The game can stretch a 1440p buffer into a smaller client area.
  initial.sound_available = true;
  CHECK(editor.show(initial));
  CHECK(click(2249, 328));
  CHECK(editor.poll() == EditorAction::none && editor.values().preview.x == 351);
  CHECK(click(2275, 880));
  CHECK(editor.poll() == EditorAction::test_sound);
  // At 125% density the close button occupies a 40px square. The title
  // remains draggable above it, but a press on the button must not start a drag.
  io.AddMousePosEvent(2480, 185);
  CHECK(draw() && ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeAll);
  io.AddMousePosEvent(2460, 209);
  CHECK(draw() && ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand);
  editor_input::button(2460, 209, true);
  io.AddMousePosEvent(2464, 209);
  CHECK(draw() && ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand);
  editor_input::button(2400, 209, false);
  io.AddMousePosEvent(2400, 209);
  CHECK(draw() && editor.poll() == EditorAction::none);
  // Fast click followed by motion, all between two frames.
  editor_input::button(2480, 209, true);
  editor_input::button(2480, 209, false);
  io.AddMousePosEvent(1500, 800);
  CHECK(draw());
  const auto fast = editor.poll();
  CHECK(fast == EditorAction::cancel);
  CHECK(io.MousePos.x == 1500 && io.MousePos.y == 800);
  CHECK(!io.MouseDrawCursor && ImGui::GetDrawData()->TotalVtxCount == 4);
  CHECK(!logged("using ImGui editor"));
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
