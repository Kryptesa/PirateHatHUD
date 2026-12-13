#include "render/font_texture.hpp"
#include <imgui.h>
#include <cstddef>
#include <cstring>
#include <utility>

namespace phi::render {
namespace {
bool supported(const ImTextureData& atlas) {
  constexpr int limit = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
  return atlas.Pixels &&
    atlas.Format == ImTextureFormat_RGBA32 &&
    atlas.BytesPerPixel == 4 &&
    atlas.Width > 0 &&
    atlas.Width <= limit &&
    atlas.Height > 0 &&
    atlas.Height <= limit;
}

// ImGui may retire the previous atlas after growing it. GPU copies belong to the ring,
// so the retired CPU atlas can be detached without touching any in-flight descriptors.
void detach(ImVector<ImTextureData*>& textures, D3D12_GPU_DESCRIPTOR_HANDLE bound) {
  for (auto* texture : textures) {
    if (texture->TexID == bound.ptr && !texture->BackendUserData) {
      texture->SetTexID(ImTextureID_Invalid);
      texture->SetStatus(ImTextureStatus_Destroyed);
      return;
    }
  }
}
} // namespace

bool FontTexture::Slot::record(
  ID3D12Device* device,
  ID3D12GraphicsCommandList* list,
  const ImTextureData& atlas
) {
  D3D12_RESOURCE_DESC desc{};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  desc.Width = static_cast<UINT>(atlas.Width);
  desc.Height = static_cast<UINT>(atlas.Height);
  desc.DepthOrArraySize = 1;
  desc.MipLevels = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count = 1;

  D3D12_HEAP_PROPERTIES heap{};
  heap.Type = D3D12_HEAP_TYPE_DEFAULT;
  HRESULT result = device->CreateCommittedResource(
    &heap,
    D3D12_HEAP_FLAG_NONE,
    &desc,
    D3D12_RESOURCE_STATE_COPY_DEST,
    nullptr,
    IID_PPV_ARGS(&texture)
  );
  if (FAILED(result)) {
    return false;
  }

  UINT64 size{};
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
  device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &size);
  desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  desc.Width = size;
  desc.Height = 1;
  desc.Format = DXGI_FORMAT_UNKNOWN;
  desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  heap.Type = D3D12_HEAP_TYPE_UPLOAD;
  result = device->CreateCommittedResource(
    &heap,
    D3D12_HEAP_FLAG_NONE,
    &desc,
    D3D12_RESOURCE_STATE_GENERIC_READ,
    nullptr,
    IID_PPV_ARGS(&upload)
  );
  if (FAILED(result)) {
    return false;
  }

  const D3D12_RANGE no_read{};
  void* mapped{};
  if (FAILED(upload->Map(0, &no_read, &mapped))) {
    return false;
  }

  auto* dst = static_cast<unsigned char*>(mapped) + footprint.Offset;
  const auto pitch = static_cast<std::size_t>(atlas.GetPitch());
  for (std::size_t row = 0; row < footprint.Footprint.Height; ++row) {
    std::memcpy(dst + row * footprint.Footprint.RowPitch, atlas.Pixels + row * pitch, pitch);
  }
  upload->Unmap(0, nullptr);

  D3D12_TEXTURE_COPY_LOCATION target{}, source{};
  target.pResource = texture.Get();
  target.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  source.pResource = upload.Get();
  source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  source.PlacedFootprint = footprint;
  list->CopyTextureRegion(&target, 0, 0, 0, &source, nullptr);

  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition.pResource = texture.Get();
  barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
  barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
  list->ResourceBarrier(1, &barrier);
  return true;
}

bool FontTexture::update(
  ID3D12Device* device,
  ID3D12GraphicsCommandList* list,
  ImDrawData& draw,
  D3D12_CPU_DESCRIPTOR_HANDLE cpu,
  D3D12_GPU_DESCRIPTOR_HANDLE gpu,
  unsigned slot
) {
  auto* context = ImGui::GetCurrentContext();
  if (!context || (context_ && context_ != context) || !draw.Textures) {
    return false;
  }
  if (!device || !list || !cpu.ptr || !gpu.ptr || slot >= kSlotCount) {
    return false;
  }

  auto* atlas = ImGui::GetIO().Fonts->TexData;
  if (!atlas || !draw.Textures->contains(atlas) || atlas->BackendUserData || !supported(*atlas)) {
    return false;
  }

  const bool changed =
    atlas->Status == ImTextureStatus_WantCreate || atlas->Status == ImTextureStatus_WantUpdates;
  if (!changed && (atlas->Status != ImTextureStatus_OK || !latest_)) {
    return false;
  }

  // The direct queue orders readers after the upload. Each slot pins the immutable version
  // it samples until its fence passes. Only the writer also needs to retain an upload buffer.
  auto& current = slots_[slot];
  current.upload.Reset();
  if (changed) {
    Slot next;
    if (!next.record(device, list, *atlas)) {
      return false;
    }
    current.upload = std::move(next.upload);
    latest_ = std::move(next.texture);
  }
  if (current.texture.Get() != latest_.Get()) {
    current.texture = latest_;
    device->CreateShaderResourceView(current.texture.Get(), nullptr, cpu);
  }

  if (bound_.ptr && bound_.ptr != atlas->TexID) {
    detach(*draw.Textures, bound_);
  }
  // Keep BackendUserData empty: the stock DX12 backend owns no resource for this atlas.
  atlas->SetTexID(gpu.ptr);
  atlas->SetStatus(ImTextureStatus_OK);
  context_ = context;
  bound_ = gpu;
  return true;
}

void FontTexture::reset() noexcept {
  if (context_ && context_ == ImGui::GetCurrentContext()) {
    detach(ImGui::GetPlatformIO().Textures, bound_);
  }
  slots_ = {};
  latest_.Reset();
  context_ = nullptr;
  bound_ = {};
}
} // namespace phi::render
