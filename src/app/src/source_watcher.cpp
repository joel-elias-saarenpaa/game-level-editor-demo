#include "app/source_watcher.hpp"
#include "core/core.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <mutex>

#include <efsw/efsw.hpp>
#include <unordered_set>

namespace fs = std::filesystem;

using Clock = std::chrono::steady_clock;

static std::mutex                                         DEBOUNCE_MUTEX;
static std::unordered_map<std::string, Clock::time_point> LAST_EVENT;
static constexpr auto DEBOUNCE = std::chrono::milliseconds(150);

static bool should_process(const std::string& path) {
  std::lock_guard<std::mutex> lock(DEBOUNCE_MUTEX);
  auto                        now = Clock::now();
  auto                        it  = LAST_EVENT.find(path);
  if (it != LAST_EVENT.end() && now - it->second < DEBOUNCE) {
    return false; // duplicate burst, ignore
  }
  LAST_EVENT[path] = now;
  return true;
}

static std::string clean_path(const fs::path& p) {
  std::string s = fs::absolute(p).generic_string();
  while (!s.empty() && (s.back() == '/' || s.back() == '\\')) {
    s.pop_back();
  }
  return s;
}

struct LambdaListener : public efsw::FileWatchListener {
  using Callback = std::function<void(efsw::WatchID,
                                      const std::string&,
                                      const std::string&,
                                      efsw::Action,
                                      const std::string&)>;
  Callback callback;

  explicit LambdaListener(Callback cb) : callback(std::move(cb)) {
  }

  void handleFileAction(efsw::WatchID      watchid,
                        const std::string& dir,
                        const std::string& filename,
                        efsw::Action       action,
                        std::string        oldfilename) override {
    if (callback) {
      callback(watchid, dir, filename, action, oldfilename);
    }
  }
};

// Helper to display action names in verbose log
static std::string action_to_string(efsw::Action action) {
  switch (action) {
  case efsw::Actions::Add:
    return "ADD";
  case efsw::Actions::Modified:
    return "MODIFIED";
  case efsw::Actions::Delete:
    return "DELETE";
  case efsw::Actions::Moved:
    return "MOVED";
  default:
    return "UNKNOWN";
  }
}

static const std::unordered_set<std::string> valid_exts = {
    ".hpp",
    ".h",
    ".cpp",
    ".c",
};

static efsw::FileWatcher               FILE_WATCHER;
static efsw::WatchID                   WATCH_ID;
static std::unique_ptr<LambdaListener> LISTENER;

void start_source_watcher(bool verbose, void (*on_src_files_changed)(void)) {
  const fs::path src_dir = clean_path(fs::path(SOURCE_DIR_PATH));

  LISTENER = std::make_unique<LambdaListener>(
      [verbose, on_src_files_changed](efsw::WatchID, const std::string& dir,
                                      const std::string& filename,
                                      efsw::Action action, const std::string&) {
        fs::path    filepath   = fs::path(dir) / filename;
        std::string clean_file = clean_path(filepath);
        std::string ext        = filepath.extension().string();

        if (valid_exts.find(ext) == valid_exts.end()) {
          return;
        }

        if (verbose) {
          LOG_INF("[WATCHER] Detected action (%s) on: %s ",
                  action_to_string(action).c_str(), filename.c_str());
        }

        if (action == efsw::Actions::Delete) {
          return; // or handle removal separately
        }

        if (!should_process(clean_file)) {
          return;
        }

        LOG_INF("SHOULD PROCESS CHANGE");

        // handle "file changed" once here
        ASSERT(on_src_files_changed, "INVALID FILE WATCHER CALLBACK");
        if (on_src_files_changed) {
          on_src_files_changed();
        }
      });

  WATCH_ID = FILE_WATCHER.addWatch(src_dir.string(), LISTENER.get(), true);
  FILE_WATCHER.watch();

  if (WATCH_ID < 0) {
    LOG_ERR("FAILED TO INITIALIZE WATCHER ON DIRECTORY: %ls", src_dir.c_str());
    return;
  } else {
    LOG_INF("STARTING SOURCE FILE WATCHER WITH WATCH_ID: %lu", WATCH_ID);
    LOG_INF("SOURCE_DIR_PATH: %ls", src_dir.c_str());
  }
}

void stop_source_file_watcher() {
  if (WATCH_ID >= 0) {
    FILE_WATCHER.removeWatch(WATCH_ID);
    LOG_INF("STOPPING WATCHER WITH WATCH ID: %ld", WATCH_ID);
  } else {
    LOG_ERR("COULD NOT STOP WATCHER WITH WATCH_ID: %ld", WATCH_ID);
  }
  LISTENER.reset(); // only after the thread is gone
}
