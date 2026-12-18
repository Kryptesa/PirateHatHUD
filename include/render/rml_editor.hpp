#pragma once

#include "core/log.hpp"
#include "render/editor.hpp"
#include "render/editor_input.hpp"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <memory>

namespace phi::render {
class EditorPanel;

struct EditorTarget {
  ID3D12Device* device;
  ID3D12Resource* buffer;
  unsigned slot;
  DXGI_COLOR_SPACE_TYPE space;
};

struct PanelFrame {
  D3D12_RECT bounds{};
  float opacity{};
};

class RmlEditor {
public:
  RmlEditor();
  ~RmlEditor();
  void prepare(LogCallback logger) noexcept;
  editor_input::InputEvents* input_events() noexcept;
  bool
  draw(EditorPanel& panel, unsigned generation, const EditorTarget& target, EditorAction& action);
  bool draw_apply(const EditorTarget& target, bool confirmed) noexcept;
  PanelFrame prepare_frame(const EditorTarget& target, bool visible, float seconds);
  void record(ID3D12GraphicsCommandList* list, const EditorTarget& target, float opacity);
  void release_gpu() noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace phi::render
