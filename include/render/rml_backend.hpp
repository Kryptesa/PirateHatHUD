#pragma once

#include "render/rml_editor.hpp"
#include "render/font_texture.hpp"
#include <RmlUi/Core.h>
#include <d3dcompiler.h>
#include <array>
#include <vector>

namespace phi::render {
// Only owns resources for the embedded document. Submission and fences stay with Dx12Renderer.
class RmlBackend final : public Rml::RenderInterface {
public:
  bool prepare(LogCallback logger);
  void begin();
  bool upload(const EditorTarget& target, D3D12_RECT panel);
  bool replay(const EditorTarget& target);
  D3D12_RECT panel_bounds() const noexcept {
    return panel_;
  }
  void record(ID3D12GraphicsCommandList* list, const EditorTarget& target, float opacity);
  void release_gpu() noexcept;

  Rml::CompiledGeometryHandle
  CompileGeometry(Rml::Span<const Rml::Vertex> v, Rml::Span<const int> i) override;
  void RenderGeometry(
    Rml::CompiledGeometryHandle geometry,
    Rml::Vector2f translation,
    Rml::TextureHandle texture
  ) override;
  void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;
  Rml::TextureHandle LoadTexture(Rml::Vector2i&, const Rml::String&) override {
    return 0;
  }
  Rml::TextureHandle
  GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size) override;
  void ReleaseTexture(Rml::TextureHandle texture) override;
  void EnableScissorRegion(bool enable) override;
  void SetScissorRegion(Rml::Rectanglei region) override;
  void SetTransform(const Rml::Matrix4f* transform) override;
  Rml::CompiledShaderHandle
  CompileShader(const Rml::String& name, const Rml::Dictionary& params) override;
  void ReleaseShader(Rml::CompiledShaderHandle handle) override;
  void RenderShader(
    Rml::CompiledShaderHandle handle,
    Rml::CompiledGeometryHandle geometry,
    Rml::Vector2f translation,
    Rml::TextureHandle texture
  ) override;

private:
  template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;
  struct Batch {
    D3D12_RECT clip;
    UINT count, vertices, indices, texture, gradient;
  };
  struct Resources {
    Ptr<ID3D12RootSignature> root;
    Ptr<ID3D12PipelineState> pipeline;
    Ptr<ID3D12DescriptorHeap> heap;
    Ptr<ID3D12Resource> background;
    std::array<Ptr<ID3D12Resource>, FontTexture::kSlotCount> uploads;
  };
  bool initialize(const EditorTarget& target);
  UINT append(const void* data, size_t bytes);
  Ptr<ID3DBlob> vs_, ps_;
  Resources gpu_;
  std::vector<unsigned char> data_;
  std::vector<Batch> batches_;
  Rml::Matrix4f transform_ = Rml::Matrix4f::Identity();
  D3D12_RECT clip_{}, panel_{};
  bool clipped_ = false;
  bool overflow_ = false;
  uint64_t frame_ = 0;
};
} // namespace phi::render
