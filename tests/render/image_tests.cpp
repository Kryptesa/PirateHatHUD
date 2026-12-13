#include "render/image.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main(int argc, char** argv) {
  CHECK(argc == 2);

  phi::render::Image image{1, 1, {1, 2, 3, 4}};
  CHECK(phi::render::decode_image(nullptr, image));

  const auto embedded = image;
  const auto broken = std::filesystem::current_path() /
    (L"truncated-icon-" + std::to_wstring(GetCurrentProcessId()) + L".png");
  {
    std::ofstream output(broken, std::ios::binary | std::ios::noreplace);
    CHECK(output);
    output << "\x89PNG\r\n\x1a\n";
  }
  const bool decoded = phi::render::decode_image(broken.c_str(), image);
  CHECK(std::filesystem::remove(broken));
  CHECK(!decoded && image.pixels.empty());
  CHECK(phi::render::decode_image(nullptr, image));
  CHECK(image.pixels == embedded.pixels);

  CHECK(!phi::render::decode_image(L"", image));

  const auto icon = std::filesystem::path(argv[1]).wstring();
  CHECK(phi::render::decode_image(icon.c_str(), image));
  CHECK(image.width > 0 && image.height > 0);
  CHECK(image.pixels.size() == static_cast<std::size_t>(image.width) * image.height * 4);
  CHECK(image.width == embedded.width && image.height == embedded.height);
  CHECK(image.pixels == embedded.pixels);

  const auto missing = icon + L".missing";
  CHECK(!phi::render::decode_image(missing.c_str(), image));
  CHECK(image.width == 0 && image.height == 0 && image.pixels.empty());
  CHECK(phi::render::decode_image(icon.c_str(), image));

  return 0;
}
