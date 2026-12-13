#include "platform/logger.hpp"
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)
namespace {

namespace fs = std::filesystem;

std::vector<fs::path> logs(const fs::path& folder) {
  std::vector<fs::path> result;

  for (const auto& entry : fs::directory_iterator(folder)) {
    if (
      entry.path().filename().wstring().starts_with(L"PirateHatHUD_20") &&
      entry.path().extension() == L".log"
    ) {
      result.push_back(entry.path());
    }
  }

  std::sort(result.begin(), result.end());

  return result;
}

std::string read(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);

  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::wstring g_captured;

bool capture(const std::wstring& value) {
  g_captured = value;

  return true;
}

bool unavailable(const std::wstring&) {
  return false;
}
} // namespace

int main() {
  using namespace phi;
  const auto folder =
    fs::current_path() / ("logger-fixture-" + std::to_string(GetCurrentProcessId()));
  CHECK(fs::create_directory(folder));

  struct Cleanup {
    fs::path folder;
    ~Cleanup() {
      close_log();
      std::error_code error;
      fs::remove_all(folder, error);
    }
  } cleanup{folder};
  std::ofstream(folder / "PirateHatHUD.log") << "legacy";
  std::ofstream(folder / "PirateHatHUD_notes.log") << "unrelated";
  LogConfig config;
  CHECK(open_log(folder.wstring(), config));

  log(LogLevel::debug, "hidden");
  log(LogLevel::info, "startup");
  log(LogLevel::error, "failure");
  DWORD worker_id = 0;
  std::thread worker([&] {
    worker_id = GetCurrentThreadId();
    log(LogLevel::info, "worker record");
  });
  worker.join();
  close_log();
  auto files = logs(folder);
  CHECK(files.size() == 1);

  auto text = read(files.back());
  CHECK(text.find("hidden") == std::string::npos);
  CHECK(text.find("[INFO] startup") != std::string::npos);
  CHECK(text.find("[ERROR] failure") != std::string::npos);
  CHECK(text.find(" UTC]") != std::string::npos);
  CHECK(text.find("[TID=" + std::to_string(GetCurrentThreadId()) + "]") != std::string::npos);
  CHECK(worker_id != GetCurrentThreadId());
  CHECK(
    text.find("[TID=" + std::to_string(worker_id) + "] [INFO] worker record") != std::string::npos
  );
  CHECK(
    files.back().filename().wstring().size() ==
    std::wstring_view(L"PirateHatHUD_2026-09-27_18-42-03-123.log").size()
  );
  const auto oldest = files.front();

  for (int i = 0; i < 4; ++i) {
    CHECK(open_log(folder.wstring(), config));

    log(LogLevel::info, "next session");
    close_log();
  }

  CHECK(logs(folder).size() == 3);
  CHECK(!fs::exists(oldest));
  CHECK(read(folder / "PirateHatHUD.log") == "legacy");
  CHECK(read(folder / "PirateHatHUD_notes.log") == "unrelated");

  config.max_file_size = 512;
  config.max_files = 2;
  config.level = LogLevel::debug;
  CHECK(open_log(folder.wstring(), config));

  std::vector<std::thread> writers;

  for (int i = 0; i < 4; ++i) {
    writers.emplace_back([] {
      for (int j = 0; j < 30; ++j) {
        log(LogLevel::debug, "concurrent record");
      }
    });
  }

  for (auto& writer : writers) {
    writer.join();
  }

  const std::string huge(10000, 'x');
  log(LogLevel::error, huge.c_str());
  close_log();
  files = logs(folder);
  CHECK(files.size() == 2);

  for (const auto& file : files) {
    CHECK(fs::file_size(file) <= config.max_file_size);
    CHECK(read(file).back() == '\n');
  }

  CHECK(read(files.back()).find("[truncated]") != std::string::npos);

  config.max_files = 1;
  config.level = LogLevel::error;
  CHECK(open_log(folder.wstring(), config));

  log(LogLevel::warn, "filtered warning");
  log(LogLevel::error, "error only");
  close_log();
  CHECK(logs(folder).size() == 1);
  CHECK(read(logs(folder).front()).find("filtered warning") == std::string::npos);
  CHECK(read(logs(folder).front()).find("error only") != std::string::npos);

  config.level = LogLevel::off;
  const auto before = logs(folder);
  CHECK(open_log(folder.wstring(), config));

  log(LogLevel::error, "disabled");
  CHECK(logs(folder) == before);
  CHECK(!detail::copy_current_log_to(capture));
  CHECK(g_captured.empty());
  CHECK(detail::open_log_folder_with(capture));
  CHECK(g_captured == folder.native());
  CHECK(!detail::open_log_folder_with(unavailable));

  CHECK(set_log_level(LogLevel::info));
  CHECK(!detail::copy_current_log_to(capture));
  log(LogLevel::debug, "hidden");
  log(LogLevel::info, "enabled");
  const auto active = logs(folder);
  CHECK(active.size() == 1 && active != before);
  CHECK(set_log_level(LogLevel::debug));
  log(LogLevel::debug, "details \xC3\xA9");
  CHECK(logs(folder) == active);
  CHECK(!detail::copy_current_log_to(unavailable));
  CHECK(detail::copy_current_log_to(capture));
  CHECK(!g_captured.contains(L"hidden"));
  CHECK(g_captured.contains(L"[INFO] enabled"));
  CHECK(g_captured.contains(L"[DEBUG] details \u00e9"));

  log(LogLevel::error, huge.c_str());
  CHECK(detail::copy_current_log_to(capture));
  CHECK(g_captured.contains(L"[truncated]"));
  CHECK(!g_captured.contains(L"enabled"));
  const auto rotated = logs(folder);
  CHECK(rotated.size() == 1 && rotated != active);

  CHECK(set_log_level(LogLevel::off));
  CHECK(fs::file_size(rotated.front()) <= config.max_file_size);
  log(LogLevel::error, "ignored");
  CHECK(!detail::copy_current_log_to(capture));
  CHECK(logs(folder) == rotated);
  CHECK(set_log_level(LogLevel::warn));
  log(LogLevel::info, "filtered");
  log(LogLevel::warn, "resumed");
  CHECK(detail::copy_current_log_to(capture));
  CHECK(!g_captured.contains(L"filtered"));
  CHECK(!g_captured.contains(L"[truncated]"));
  CHECK(g_captured.contains(L"[WARN] resumed"));
  CHECK(logs(folder).size() == 1 && logs(folder) != rotated);
  close_log();
  CHECK(!set_log_level(LogLevel::info));
  CHECK(!detail::open_log_folder_with(capture));
  CHECK(!detail::copy_current_log_to(capture));

  config.level = LogLevel::info;
  CHECK(!open_log((folder / "missing").wstring(), config));
  CHECK(!set_log_level(LogLevel::debug));
  CHECK(!detail::open_log_folder_with(capture));
  CHECK(!detail::copy_current_log_to(capture));

  log(LogLevel::error, "safe after failure");
  CHECK(open_log(folder.wstring(), config));

  close_log();
}
