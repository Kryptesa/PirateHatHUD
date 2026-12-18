#pragma once

#include "render/dxgi_hooks.hpp"
#include <utility>

namespace phi::render {
// Owner-thread only. Process exit can skip stop entirely. In that case neither
// RmlUi nor the renderer's COM objects may be destroyed under the loader lock.
class RendererOwner {
public:
  RendererOwner() = default;
  RendererOwner(const RendererOwner&) = delete;
  RendererOwner& operator=(const RendererOwner&) = delete;

  Dx12Renderer* get() const noexcept {
    return renderer_;
  }

  Dx12Renderer& prepare() {
    if (!renderer_) {
      renderer_ = new Dx12Renderer{};
    }
    return *renderer_;
  }

  bool stop(const HooksStopResult& result) noexcept {
    auto* renderer = std::exchange(renderer_, nullptr);
    if (!result.hooks_disabled || !result.callbacks_drained || !result.gpu_resources_released) {
      // Late callbacks or GPU work may still reference the allocation.
      return false;
    }
    delete renderer;
    return true;
  }

private:
  Dx12Renderer* renderer_ = nullptr;
};
} // namespace phi::render
