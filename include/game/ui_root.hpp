#pragma once

#include <cstdint>

namespace phi {
// Counts for one owner-thread sample, including any layout probes.
struct UiPollStats {
  unsigned walks{};
  unsigned shared_walks{};
  unsigned entries{};
  unsigned reads{};
  unsigned cold_queries{};
  unsigned boundary_queries{};
  unsigned rejected{};
  unsigned copy_failures{};

  UiPollStats& operator+=(const UiPollStats& other) {
    walks += other.walks;
    shared_walks += other.shared_walks;
    entries += other.entries;
    reads += other.reads;
    cold_queries += other.cold_queries;
    boundary_queries += other.boundary_queries;
    rejected += other.rejected;
    copy_failures += other.copy_failures;
    return *this;
  }
};

namespace detail {
struct UiBinding;
} // namespace detail

class MenuObserver;
class MinimapObserver;

struct MenuPoll {
  UiPollStats stats{};
  bool captured{};
  bool during_sample{};
  bool opening_latched{};
  bool root_changed{};
};

struct UiPollResult {
  UiPollStats stats{};
  MenuPoll menu{};
  unsigned minimap_only_walks{};
};

// Collect both observations before dispatching changes in minimap, menu order.
UiPollResult poll_ui(MinimapObserver& minimap, MenuObserver& menu);

// A session shares the validated image slot, never a resolved heap object.
class UiRootLocation {
public:
  bool available() const noexcept {
    return module_ != 0 && slot_ != 0;
  }

private:
  friend UiRootLocation resolve_ui_root();
  friend class MinimapObserver;
  friend class MenuObserver;

  std::uintptr_t module_ = 0;
  std::uintptr_t slot_ = 0;
};

UiRootLocation resolve_ui_root();
} // namespace phi
