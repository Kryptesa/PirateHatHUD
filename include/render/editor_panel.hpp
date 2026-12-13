#pragma once
#include "render/editor.hpp"
#include <windows.h>
#include <array>
#include <string>

namespace phi::render {
class EditorPanel {
public:
  EditorValues values;
  EditorAction action = EditorAction::none;

  // Return the desired panel dimensions in client pixels.
  SIZE layout(int game_width, int game_height);
  bool title_bar(int x, int y) const;
  void paint(HDC target);
  void press(int x, int y);
  void drag(int x, int y);
  void release();
  void wheel(int delta);
  void character(wchar_t key);
  void feedback(EditorMessage message);

private:
  enum class Field { none, x, y, scale, delay, volume, cooldown, radius, scroll };
  struct Row {
    Field field;
    int y;
    const wchar_t* name;
    const wchar_t* unit;
    double min, max, value;
    bool available;
  };
  std::array<Row, 5> rows() const;
  float scale_ = 1;
  int height_ = 0;
  int scroll_ = 0;
  int drag_offset_ = 0;
  bool diagnostics_ = false;
  Field editing_ = Field::none;
  Field dragging_ = Field::none;
  std::wstring input_;
  std::wstring message_;
  void commit_input();
  void set(Field field, double value);
  int max_scroll() const;
};
} // namespace phi::render
