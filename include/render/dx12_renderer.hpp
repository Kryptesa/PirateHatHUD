#pragma once

#include "core/log.hpp"
#include "render/image.hpp"
#include "render/font_texture.hpp"
#include "render/hdr_bytecode.hpp"
#include "render/frame_ring.hpp"
#include "render/wait_policy.hpp"
#include "render/hud_state.hpp"
#include "render/rml_editor.hpp"
#include "render/visibility_fade.hpp"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <array>
#include <vector>

struct ImGui_ImplDX12_InitInfo;

namespace phi::render {
using Microsoft::WRL::ComPtr;

enum class RendererState { waiting, ready, resizing, faulted, stopped };

enum class ReleaseResult { released, retained };

bool same_device(ID3D12CommandQueue* queue, ID3D12Device* device);

void draw_hud(const HudState& hud, D3D12_GPU_DESCRIPTOR_HANDLE texture, float opacity);

// Called under the hook module's graphics mutex. Image/logger are set before hooks start.
class Dx12Renderer {
public:
  Dx12Renderer() = default;
  Dx12Renderer(const Dx12Renderer&) = delete;
  Dx12Renderer& operator=(const Dx12Renderer&) = delete;

  void set_image(Image image);

  void set_logger(LogCallback logger);

  bool prepare_shaders();

  bool ready() const {
    return state_ == RendererState::ready;
  }

  bool handles(IDXGISwapChain* candidate) const {
    return swap == candidate;
  }

  bool initialize(IDXGISwapChain* swap, ID3D12CommandQueue* queue);

  bool replace_swapchain(IDXGISwapChain* swap, ID3D12CommandQueue* queue);

  // Returns true only when HUD commands were submitted and fenced.
  bool render(IDXGISwapChain* swap, const HudState& hud, DXGI_COLOR_SPACE_TYPE color_space);

  bool before_resize(IDXGISwapChain* swap);

  void after_resize(
    IDXGISwapChain* swap,
    HRESULT result,
    UINT count = 0,
    IUnknown* const* queues = nullptr
  );

  // Reacquire backbuffers only after presentation confirms the resized chain is usable.
  void after_present(IDXGISwapChain* swap, HRESULT result, UINT flags);

  ReleaseResult shutdown() noexcept;

  RendererState state() const {
    return state_;
  }

  void fault() noexcept;

private:
  struct Frame {
    ComPtr<ID3D12Resource> buffer;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
  };

  // Commands and ImGui buffers follow submissions, not swapchain indices.
  static constexpr std::size_t kSubmissionCount = FontTexture::kSlotCount;
  struct Submission {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
  };

  static void descriptor_alloc(
    ImGui_ImplDX12_InitInfo* info,
    D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
    D3D12_GPU_DESCRIPTOR_HANDLE* gpu
  );

  static void descriptor_free(
    ImGui_ImplDX12_InitInfo* info,
    D3D12_CPU_DESCRIPTOR_HANDLE cpu,
    D3D12_GPU_DESCRIPTOR_HANDLE gpu
  );

  WaitResult wait_fence(UINT64 value, ULONGLONG deadline);

  WaitResult wait_all();

  void release_buffers();

  bool create_buffers(IDXGISwapChain* swap);

  bool initialize_backend(const DXGI_SWAP_CHAIN_DESC& desc);

  bool load_icon();

  bool record_icon_upload(ID3D12GraphicsCommandList* list);

  bool initialize_hdr(DXGI_FORMAT format);

  void draw_hdr(
    ID3D12GraphicsCommandList* list,
    const HudState& hud,
    float opacity,
    UINT width,
    UINT height,
    DXGI_COLOR_SPACE_TYPE color_space
  );

  void log(LogLevel level, const char* message) const;

  void log_adapter() const;

  void log_swapchain(const DXGI_SWAP_CHAIN_DESC& desc) const;

  bool check_result(HRESULT result, const char* operation) const;

  void log_wait_failure(WaitResult result, const char* operation) const;

  RendererState state_{RendererState::waiting};
  Image image_;
  std::vector<unsigned char> editor_font_;
  FontTexture font_texture_;
  RmlEditor rml_editor_;
  VisibilityFade icon_fade_{0.18f, 0.14f};
  HudState last_icon_;
  HdrBytecode hdr_bytecode_;
  LogCallback logger_{};
  IDXGISwapChain* swap{};
  HWND window{};
  ComPtr<ID3D12Device> device;
  ComPtr<ID3D12CommandQueue> queue;
  ComPtr<ID3D12DescriptorHeap> rtv_heap, srv_heap;
  ComPtr<ID3D12Fence> fence;
  ComPtr<ID3D12Resource> icon_texture, icon_upload;
  ComPtr<ID3D12RootSignature> hdr_root;
  ComPtr<ID3D12PipelineState> hdr_pipeline;
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT icon_footprint{};
  D3D12_GPU_DESCRIPTOR_HANDLE icon_gpu{};
  bool icon_pending{};
  HANDLE fence_event{};
  UINT64 fence_next{1};
  std::vector<Frame> frames;
  std::array<Submission, kSubmissionCount> submissions;
  FrameRing submission_ring;
  std::uint64_t busy_skips{};
  ULONGLONG next_busy_log{};
  bool imgui{};
  bool context{};
  bool win32{};
  bool untracked_submission{};
  bool first_frame_pending{true};
  bool first_frame_started{};
  bool selection_error_logged{};
  HRESULT last_present_error{S_OK};
  DXGI_COLOR_SPACE_TYPE last_color_space{};
  bool has_color_space{};
  std::array<bool, 64> descriptors{};
};
} // namespace phi::render
