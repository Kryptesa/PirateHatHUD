#pragma once

#include <RmlUi/Core.h>
#include <array>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace phi::preview {
bool load_fonts();

struct Settings {
  // X, Y, scale, delay, volume, cooldown and radius.
  std::array<int, 7> numbers{350, -310, 100, 1000, 100, 1000, 15};
  bool visible = true;
  std::string mode = "Normal";
};

class Panel final : public Rml::EventListener {
public:
  explicit Panel(Rml::Context& context);
  ~Panel() override;
  bool reload();
  void tick();
  void ProcessEvent(Rml::Event& event) override;

private:
  using Stamp = std::array<std::filesystem::file_time_type, 4>;
  Rml::Context& context_;
  Rml::ElementDocument* document_ = nullptr;
  Settings values_, saved_;
  Stamp loaded_{};
  std::optional<Stamp> pending_;
  std::string scene_ = "studio";
  std::string look_ = "classic";
  std::set<std::string> accents_{"gilded", "glass"};
  std::string tab_ = "indicator-tab";
  bool open_ = true;
  bool diagnostics_ = false;
  bool syncing_ = false;
  bool scroll_ = false;
  bool resize_pending_ = false;
  double next_check_ = 0;
  double hide_toast_ = 0;
  std::string feedback_ = "inline";
  std::optional<double> confirmation_;
  bool replay_ = false;
  Rml::Vector2f anchor_{};
  Rml::Vector2i dimensions_{};
  Rml::Vector2i grab_{};
  std::optional<Rml::Vector2i> position_;
  std::vector<uint8_t> audio_;

  Rml::Element* get(const std::string& id) const;
  void sync();
  void layout();
  void scene(const std::string& id);
  void style();
  void click(const std::string& id);
  void drag(Rml::Event& event, const std::string& id);
  void notify(const std::string& message);
  void confirm(bool replay);
  void animate_confirmation(double now);
  void end_confirmation();
  void play();
};
} // namespace phi::preview
