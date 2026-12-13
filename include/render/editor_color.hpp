#pragma once

#include <imgui.h>
#include <cmath>

namespace phi::render {
// The stock ImGui shader samples white glyphs and multiplies by UNORM vertex
// colors. Convert the palette before upload, leaving coverage and alpha alone.
inline ImU32 editor_color(ImU32 color, bool hdr10) {
  const auto linear = [](unsigned byte) {
    const float s = byte / 255.f;
    return s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f);
  };
  const auto pq = [](float channel) {
    const float p = std::pow(channel * .0203f, 2610.f / 16384);
    return std::pow((.8359375f + 18.8515625f * p) / (1 + 18.6875f * p), 2523.f / 32);
  };
  const auto byte = [](float channel) { return static_cast<unsigned>(channel * 255.f + .5f); };
  const float r = linear((color >> IM_COL32_R_SHIFT) & 255);
  const float g = linear((color >> IM_COL32_G_SHIFT) & 255);
  const float b = linear((color >> IM_COL32_B_SHIFT) & 255);
  const unsigned a = color >> IM_COL32_A_SHIFT;

  if (!hdr10) {
    // scRGB unit white is 80 nits, the maximum representable in ImGui's vertex format.
    return IM_COL32(byte(r), byte(g), byte(b), a);
  }
  // Match the icon shader's Rec.2020 conversion and 203 nit HDR10 reference white.
  return IM_COL32(
    byte(pq(.627404f * r + .329283f * g + .043313f * b)),
    byte(pq(.069097f * r + .919540f * g + .011362f * b)),
    byte(pq(.016391f * r + .088013f * g + .895595f * b)),
    a
  );
}

inline void convert_editor_colors(ImDrawData& draw, bool hdr10) {
  ImU32 previous = 0, converted = 0;
  for (auto* list : draw.CmdLists) {
    for (auto& vertex : list->VtxBuffer) {
      if (vertex.col != previous) {
        previous = vertex.col;
        converted = editor_color(previous, hdr10);
      }
      vertex.col = converted;
    }
  }
}
} // namespace phi::render
