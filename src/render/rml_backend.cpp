#include "render/rml_backend.hpp"
#include <RmlUi/Core/DecorationTypes.h>
#include <algorithm>
#include <bit>
#include <cstring>

namespace phi::render {
namespace {
using namespace Rml;

struct Geometry {
  std::vector<Vertex> vertices;
  std::vector<int> indices;
};
struct Texture {
  Vector2i size;
  std::vector<Rml::byte> pixels;
  uint64_t frame{};
  UINT offset{};
};
struct Gradient {
  Vector2f origin, direction;
  UINT radial, count;
  struct Stop {
    float position;
    ColourbPremultiplied color;
  };
  Stop stops[8];
};
static_assert(
  sizeof(Vertex) == 20 && offsetof(Vertex, colour) == 8 && offsetof(Vertex, tex_coord) == 12
);
static_assert(sizeof(Gradient::Stop) == 8 && offsetof(Gradient, stops) == 24);

constexpr char shader[] = R"hlsl(
cbuffer UI : register(b0) {
  uint vertices, indices, atlas, gradient;
  float2 display;
  uint space, backdrop;
  float2 panelOrigin, panelSize;
  float opacity;
};
ByteAddressBuffer streamData : register(t0);
Texture2D scene : register(t1);
SamplerState linearClamp : register(s0);
struct Pixel {float4 position:SV_POSITION; float4 color:COLOR; float2 uv:TEXCOORD;};
float4 rgba(uint v) { return float4(v&255, (v>>8)&255, (v>>16)&255, v>>24)/255.0; }
Pixel VS(uint id:SV_VertexID) {
  Pixel o=(Pixel)0;
  if (backdrop) {
    o.position=float4(id==1 ? 3 : -1,id==2 ? 3 : -1,0,1);
  } else {
    uint p=vertices+20*streamData.Load(indices+4*id);
    float2 xy=asfloat(streamData.Load2(p));
    o.position=float4(xy/display*float2(2,-2)+float2(-1,1),0,1);
    o.color=rgba(streamData.Load(p+8));
    o.uv=asfloat(streamData.Load2(p+12));
  }
  return o;
}
float4 shade(float2 uv) {
  float2 v=uv-asfloat(streamData.Load2(gradient));
  float2 d=asfloat(streamData.Load2(gradient+8));
  float t=streamData.Load(gradient+16) ? length(v*d) : dot(v,d)/max(dot(d,d),0.00001);
  uint n=streamData.Load(gradient+20);
  float4 color=0;
  float last=0;
  for(uint i=0;i<n;++i) {
    uint2 stop=streamData.Load2(gradient+24+8*i);
    float x=asfloat(stop.x);
    float a=saturate((t-last)/max(x-last,0.000001));
    color=lerp(color,rgba(stop.y),i==0 ? 1 : a*a*(3-2*a));
    last=x;
  }
  return color;
}
float3 outputColor(float3 rgb) {
  if(space==0) return rgb;
  float3 linearRgb=lerp(rgb/12.92,pow((rgb+0.055)/1.055,2.4),step(0.04045,rgb));
  if(space==1) return linearRgb;
  float3 rec=mul(float3x3(0.627404,0.329283,0.043313,0.069097,0.919540,0.011362,0.016391,0.088013,0.895595),linearRgb);
  float3 p=pow(max(rec*0.0203,0),2610.0/16384.0);
  return pow((0.8359375+18.8515625*p)/(1+18.6875*p),2523.0/32.0);
}
float4 PS(Pixel i):SV_TARGET {
  if(backdrop==2) {
    float3 original=scene.Load(int3(i.position.xy-panelOrigin,0)).rgb;
    return float4(original,1)*(1-opacity);
  }
  if(backdrop) {
    float2 uv=(i.position.xy-panelOrigin)/panelSize;
    float3 sum=0;
    // Three linear samples per axis, with the original blur's second moment.
    [unroll] for(int y=-1;y<=1;y++) {
      [unroll] for(int x=-1;x<=1;x++) {
        float2 delta=float2(x,y)*float2(0.01306,0.00653);
        sum+=scene.SampleLevel(linearClamp,uv+delta,0).rgb*(2-abs(x))*(2-abs(y));
      }
    }
    return float4(sum/16.0,1);
  }
  float4 c=i.color;
  if(atlas) {
    uint2 size=streamData.Load2(atlas);
    uint2 xy=min(uint2(saturate(i.uv)*size),size-1);
    c*=rgba(streamData.Load(atlas+8+4*(xy.y*size.x+xy.x)));
  }
  if(gradient) c*=shade(i.uv);
  if(space && c.a>0) c.rgb=outputColor(saturate(c.rgb/c.a))*c.a;
  // Feedback outside the glass rectangle has no saved backdrop to composite over it.
  if(opacity<1 && (any(i.position.xy<panelOrigin) || any(i.position.xy>=panelOrigin+panelSize))) c*=opacity;
  return c;
}
)hlsl";
} // namespace

bool RmlBackend::prepare(LogCallback logger) {
  const auto compile = [&](const char* entry, const char* profile, Ptr<ID3DBlob>& code) {
    Ptr<ID3DBlob> errors;
    const auto hr = D3DCompile(
      shader,
      sizeof(shader) - 1,
      "PirateHatHUD RmlUi",
      nullptr,
      nullptr,
      entry,
      profile,
      D3DCOMPILE_OPTIMIZATION_LEVEL3,
      0,
      &code,
      &errors
    );
    if (FAILED(hr) && errors && logger) {
      logger(LogLevel::warn, static_cast<const char*>(errors->GetBufferPointer()));
    }
    return SUCCEEDED(hr);
  };
  return compile("VS", "vs_5_0", vs_) && compile("PS", "ps_5_0", ps_);
}

void RmlBackend::begin() {
  data_.clear();
  data_.resize(4); // Offset zero means no gradient or texture.
  batches_.clear();
  overflow_ = clipped_ = false;
  transform_ = Matrix4f::Identity();
  ++frame_;
}

UINT RmlBackend::append(const void* bytes, size_t size) {
  constexpr size_t capacity = 8 * 1024 * 1024;
  if (size > capacity - data_.size()) {
    overflow_ = true;
    return 0;
  }
  const auto start = data_.size();
  data_.resize(start + size);
  if (size) {
    std::memcpy(data_.data() + start, bytes, size);
  }
  return static_cast<UINT>(start);
}

CompiledGeometryHandle RmlBackend::CompileGeometry(Span<const Vertex> v, Span<const int> i) {
  return reinterpret_cast<CompiledGeometryHandle>(
    new Geometry{{v.begin(), v.end()}, {i.begin(), i.end()}}
  );
}

void RmlBackend::ReleaseGeometry(CompiledGeometryHandle handle) {
  delete reinterpret_cast<Geometry*>(handle);
}

TextureHandle RmlBackend::GenerateTexture(Span<const Rml::byte> bytes, Vector2i size) {
  if (size.x <= 0 || size.y <= 0 || bytes.size() != size_t(size.x) * size.y * 4) {
    return 0;
  }
  return reinterpret_cast<TextureHandle>(new Texture{size, {bytes.begin(), bytes.end()}});
}

void RmlBackend::ReleaseTexture(TextureHandle handle) {
  delete reinterpret_cast<Texture*>(handle);
}

void RmlBackend::SetTransform(const Matrix4f* transform) {
  transform_ = transform ? *transform : Matrix4f::Identity();
}

void RmlBackend::EnableScissorRegion(bool enable) {
  clipped_ = enable;
}
void RmlBackend::SetScissorRegion(Rectanglei rect) {
  clip_ = {rect.Left(), rect.Top(), rect.Right(), rect.Bottom()};
}

CompiledShaderHandle RmlBackend::CompileShader(const String& name, const Dictionary& params) {
  const auto it = params.find("color_stop_list");
  if (it == params.end() || (name != "linear-gradient" && name != "radial-gradient")) {
    return 0;
  }
  const auto& stops = it->second.GetReference<ColorStopList>();
  if (stops.empty() || stops.size() > 8) {
    return 0;
  }
  auto* g = new Gradient{};
  g->radial = name == "radial-gradient";
  if (g->radial) {
    g->origin = Rml::Get(params, "center", Vector2f(0.f));
    g->direction = Vector2f(1.f) / Rml::Get(params, "radius", Vector2f(1.f));
  } else {
    g->origin = Rml::Get(params, "p0", Vector2f(0.f));
    g->direction = Rml::Get(params, "p1", Vector2f(0.f)) - g->origin;
  }
  for (const auto& stop : stops) {
    g->stops[g->count++] = {stop.position.number, stop.color};
  }
  return reinterpret_cast<CompiledShaderHandle>(g);
}

void RmlBackend::ReleaseShader(CompiledShaderHandle handle) {
  delete reinterpret_cast<Gradient*>(handle);
}

void RmlBackend::RenderGeometry(
  CompiledGeometryHandle geometry,
  Vector2f translation,
  TextureHandle texture
) {
  RenderShader(0, geometry, translation, texture);
}

void RmlBackend::RenderShader(
  CompiledShaderHandle effect,
  CompiledGeometryHandle geometry,
  Vector2f translation,
  TextureHandle texture
) {
  const auto& mesh = *reinterpret_cast<const Geometry*>(geometry);
  if (mesh.indices.empty() || overflow_) {
    return;
  }
  Batch batch{};
  batch.clip = clipped_ ? clip_ : D3D12_RECT{0, 0, LONG_MAX, LONG_MAX};
  batch.count = static_cast<UINT>(mesh.indices.size());
  batch.indices = append(mesh.indices.data(), mesh.indices.size() * sizeof(int));
  batch.vertices = static_cast<UINT>(data_.size());
  for (auto vertex : mesh.vertices) {
    auto xy = vertex.position + translation;
    auto pos = transform_ * Vector4f(xy.x, xy.y, 0.f, 1.f);
    vertex.position = {pos.x, pos.y};
    append(&vertex, sizeof(vertex));
  }
  if (auto* tex = reinterpret_cast<Texture*>(texture)) {
    if (tex->frame != frame_) {
      tex->offset = append(&tex->size, sizeof(tex->size));
      append(tex->pixels.data(), tex->pixels.size());
      tex->frame = frame_;
    }
    batch.texture = tex->offset;
  }
  if (effect) {
    batch.gradient = append(reinterpret_cast<const Gradient*>(effect), sizeof(Gradient));
  }
  batches_.push_back(batch);
}

bool RmlBackend::initialize(const EditorTarget& target) {
  auto* device = target.device;
  const auto source = target.buffer->GetDesc();
  D3D12_DESCRIPTOR_RANGE range{};
  range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  range.BaseShaderRegister = 1;
  range.NumDescriptors = 1;
  D3D12_ROOT_PARAMETER params[3]{};
  params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  params[0].Constants.Num32BitValues = 13;
  params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[2].DescriptorTable = {1, &range};
  params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_STATIC_SAMPLER_DESC sampler{};
  sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
  sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  sampler.MaxAnisotropy = 1;
  sampler.MaxLOD = D3D12_FLOAT32_MAX;
  sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_SIGNATURE_DESC root{3, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
  Ptr<ID3DBlob> blob;
  if (
    FAILED(D3D12SerializeRootSignature(&root, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr)) ||
    FAILED(device->CreateRootSignature(
      0,
      blob->GetBufferPointer(),
      blob->GetBufferSize(),
      IID_PPV_ARGS(&gpu_.root)
    ))
  ) {
    return false;
  }
  D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline{};
  pipeline.pRootSignature = gpu_.root.Get();
  pipeline.VS = {vs_->GetBufferPointer(), vs_->GetBufferSize()};
  pipeline.PS = {ps_->GetBufferPointer(), ps_->GetBufferSize()};
  auto& blend = pipeline.BlendState.RenderTarget[0];
  blend.BlendEnable = TRUE;
  blend.SrcBlend = blend.SrcBlendAlpha = D3D12_BLEND_ONE;
  blend.DestBlend = blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
  blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
  blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
  pipeline.SampleMask = UINT_MAX;
  pipeline.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
  pipeline.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
  pipeline.RasterizerState.DepthClipEnable = TRUE;
  pipeline.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  pipeline.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  pipeline.NumRenderTargets = 1;
  pipeline.RTVFormats[0] = source.Format;
  pipeline.SampleDesc.Count = 1;
  D3D12_DESCRIPTOR_HEAP_DESC
  heap{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
  if (
    FAILED(device->CreateGraphicsPipelineState(&pipeline, IID_PPV_ARGS(&gpu_.pipeline))) ||
    FAILED(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&gpu_.heap)))
  ) {
    return false;
  }
  D3D12_HEAP_PROPERTIES local{};
  local.Type = D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC desc{};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  desc.Format = source.Format;
  desc.Width = panel_.right - panel_.left;
  desc.Height = panel_.bottom - panel_.top;
  desc.SampleDesc.Count = desc.MipLevels = desc.DepthOrArraySize = 1;
  if (
    FAILED(device->CreateCommittedResource(
      &local,
      D3D12_HEAP_FLAG_NONE,
      &desc,
      D3D12_RESOURCE_STATE_COPY_DEST,
      nullptr,
      IID_PPV_ARGS(&gpu_.background)
    ))
  ) {
    return false;
  }
  device->CreateShaderResourceView(
    gpu_.background.Get(),
    nullptr,
    gpu_.heap->GetCPUDescriptorHandleForHeapStart()
  );
  return true;
}

bool RmlBackend::upload(const EditorTarget& target, D3D12_RECT panel) {
  if (overflow_ || batches_.empty() || target.slot >= gpu_.uploads.size()) {
    return false;
  }
  const auto source = target.buffer->GetDesc();
  if (
    source.SampleDesc.Count != 1 ||
    panel.left < 0 ||
    panel.top < 0 ||
    UINT(panel.right) > source.Width ||
    UINT(panel.bottom) > source.Height
  ) {
    return false;
  }
  panel_ = panel;
  if (!gpu_.background && !initialize(target)) {
    return false;
  }
  const auto desc = gpu_.background->GetDesc();
  if (
    desc.Width != UINT(panel.right - panel.left) || desc.Height != UINT(panel.bottom - panel.top)
  ) {
    return false;
  }

  // Only the owner of the completed submission slot may replace this upload.
  auto& buffer = gpu_.uploads[target.slot];
  if (!buffer || buffer->GetDesc().Width < data_.size()) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC upload{};
    upload.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    upload.Width = std::bit_ceil(data_.size());
    upload.Height = upload.SampleDesc.Count = 1;
    upload.DepthOrArraySize = upload.MipLevels = 1;
    upload.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (
      FAILED(target.device->CreateCommittedResource(
        &heap,
        D3D12_HEAP_FLAG_NONE,
        &upload,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(buffer.ReleaseAndGetAddressOf())
      ))
    ) {
      return false;
    }
  }
  D3D12_RANGE reads{0, 0};
  void* mapped = nullptr;
  if (FAILED(buffer->Map(0, &reads, &mapped))) {
    return false;
  }
  std::memcpy(mapped, data_.data(), data_.size());
  const D3D12_RANGE writes{0, data_.size()};
  buffer->Unmap(0, &writes);
  return true;
}

bool RmlBackend::replay(const EditorTarget& target) {
  // Only replay CPU batches. Never reuse an earlier submission's upload buffer.
  return gpu_.background && upload(target, panel_);
}

void RmlBackend::record(
  ID3D12GraphicsCommandList* list,
  const EditorTarget& target,
  float opacity
) {
  // One queue orders both the copy and the last read of this GPU-only backdrop.
  const auto transition =
    [&](ID3D12Resource* resource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
      D3D12_RESOURCE_BARRIER barrier{};
      barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
      barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
      list->ResourceBarrier(1, &barrier);
    };
  auto* bg = gpu_.background.Get();
  transition(target.buffer, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
  D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
  src.pResource = target.buffer;
  dst.pResource = bg;
  src.Type = dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  D3D12_BOX box{UINT(panel_.left), UINT(panel_.top), 0, UINT(panel_.right), UINT(panel_.bottom), 1};
  list->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
  transition(target.buffer, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
  transition(bg, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

  auto* heap = gpu_.heap.Get();
  list->SetDescriptorHeaps(1, &heap);
  list->SetGraphicsRootSignature(gpu_.root.Get());
  list->SetPipelineState(gpu_.pipeline.Get());
  list->SetGraphicsRootShaderResourceView(1, gpu_.uploads[target.slot]->GetGPUVirtualAddress());
  list->SetGraphicsRootDescriptorTable(2, heap->GetGPUDescriptorHandleForHeapStart());
  const auto desc = target.buffer->GetDesc();
  D3D12_VIEWPORT viewport{0, 0, float(desc.Width), float(desc.Height), 0, 1};
  list->RSSetViewports(1, &viewport);
  list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  struct Constants {
    UINT vertices, indices, atlas, gradient;
    float width, height;
    UINT space, backdrop;
    float left, top, panel_width, panel_height;
    float opacity;
  };
  auto space = target.space == DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709
    ? 1u
    : target.space == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
      ? 2u
      : 0u;
  Constants args{
    0,
    0,
    0,
    0,
    viewport.Width,
    viewport.Height,
    space,
    1,
    float(panel_.left),
    float(panel_.top),
    float(panel_.right - panel_.left),
    float(panel_.bottom - panel_.top),
    opacity
  };
  list->SetGraphicsRoot32BitConstants(0, 13, &args, 0);
  list->RSSetScissorRects(1, &panel_);
  list->DrawInstanced(3, 1, 0, 0);
  args.backdrop = 0;
  for (const auto& batch : batches_) {
    auto rect = batch.clip;
    rect.left = std::max(0L, rect.left);
    rect.top = std::max(0L, rect.top);
    rect.right = std::min(LONG(desc.Width), rect.right);
    rect.bottom = std::min(LONG(desc.Height), rect.bottom);
    if (rect.right <= rect.left || rect.bottom <= rect.top) {
      continue;
    }
    args.vertices = batch.vertices;
    args.indices = batch.indices;
    args.atlas = batch.texture;
    args.gradient = batch.gradient;
    list->SetGraphicsRoot32BitConstants(0, 8, &args, 0);
    list->RSSetScissorRects(1, &rect);
    list->DrawInstanced(batch.count, 1, 0, 0);
  }
  if (opacity < 1.f) {
    // Blend the sharp scene back over the completed glass, text and controls as
    // a single layer. Fading individual primitives would leave a rectangle of blur.
    args.backdrop = 2;
    list->SetGraphicsRoot32BitConstants(0, 1, &args.backdrop, 7);
    list->RSSetScissorRects(1, &panel_);
    list->DrawInstanced(3, 1, 0, 0);
  }
  transition(bg, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
}

void RmlBackend::release_gpu() noexcept {
  gpu_ = {};
}
} // namespace phi::render
