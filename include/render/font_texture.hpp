#pragma once

#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <array>

struct ImDrawData;
struct ImGuiContext;
struct ImTextureData;

namespace phi::render {
class FontTexture {
public:
  static constexpr unsigned kSlotCount = 16;

  // The slot and its dedicated descriptor must have completed their previous submission.
  bool update(
    ID3D12Device* device,
    ID3D12GraphicsCommandList* list,
    ImDrawData& draw,
    D3D12_CPU_DESCRIPTOR_HANDLE cpu,
    D3D12_GPU_DESCRIPTOR_HANDLE gpu,
    unsigned slot
  );

  // After draining submissions, with the owning context current and before backend shutdown.
  void reset() noexcept;

private:
  struct Slot {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload;

    bool record(ID3D12Device* device, ID3D12GraphicsCommandList* list, const ImTextureData& atlas);
  };

  std::array<Slot, kSlotCount> slots_{};
  Microsoft::WRL::ComPtr<ID3D12Resource> latest_;
  ImGuiContext* context_{};
  D3D12_GPU_DESCRIPTOR_HANDLE bound_{};
};
} // namespace phi::render
