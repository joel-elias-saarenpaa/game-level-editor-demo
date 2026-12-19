#include <cli11/cli11.hpp>
#include <cstdlib>
#include <efsw/efsw.hpp>
#include <filesystem>
#include <functional>
#include <iostream>
#include <string>
#include <unordered_set>

namespace fs = std::filesystem;

// 1. One-time reusable adapter to use lambdas with efsw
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

// Helper function to convert paths to forward slashes and strip trailing
// slashes
static std::string clean_path(const fs::path& p) {
  std::string s = fs::absolute(p).generic_string();
  while (!s.empty() && (s.back() == '/' || s.back() == '\\')) {
    s.pop_back();
  }
  return s;
}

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

int main(int argc, char* argv[]) {
  CLI::App app{"Asset Watcher & Auto-Builder Tool"};

  fs::path assets_dir;
  fs::path compiler_exe;
  fs::path registry_exe;
  fs::path header_out_dir =
      ".\\src\\assets\\asset_registry\\include\\asset_registry\\";
  fs::path source_out_dir = ".\\src\\assets\\asset_registry\\src\\";
  fs::path shader_out_dir = "";
  bool     verbose        = false;

  // CLI flags & options
  app.add_flag("-v,--verbose", verbose, "Enable verbose logging");

  // Required paths
  app.add_option("-a,--assets-dir", assets_dir,
                 "Path to assets directory to watch")
      ->required()
      ->check(CLI::ExistingDirectory);

  app.add_option("-c,--compiler-path", compiler_exe,
                 "Executable path for asset_compiler")
      ->required()
      ->check(CLI::ExistingFile);

  app.add_option("-r,--registry-path", registry_exe,
                 "Executable path for asset_registry_generator")
      ->required()
      ->check(CLI::ExistingFile);

  // Optional overrides
  app.add_option("--header-dir", header_out_dir,
                 "Output dir for generated registry .hpp");
  app.add_option("--source-dir", source_out_dir,
                 "Output dir for generated registry .cpp");
  app.add_option("--shader-out-dir", shader_out_dir,
                 "Output dir for compiled shaders (defaults to "
                 "assets_dir/generated/shaders)");

  CLI11_PARSE(app, argc, argv);

  // Default shader output path if not explicitly provided
  if (shader_out_dir.empty()) {
    shader_out_dir = assets_dir / "generated" / "shaders";
  }

  // 2. Specify allowed extensions to watch
  static const std::unordered_set<std::string> valid_exts = {".vert", ".frag",
                                                             ".png"};

  // 3. Setup File Watcher
  efsw::FileWatcher fileWatcher;

  std::string abs_compiler   = clean_path(compiler_exe);
  std::string abs_registry   = clean_path(registry_exe);
  std::string abs_assets     = clean_path(assets_dir);
  std::string abs_shader_out = clean_path(shader_out_dir);
  std::string abs_header_out = clean_path(header_out_dir);
  std::string abs_source_out = clean_path(source_out_dir);

  LambdaListener listener([&](efsw::WatchID watchid, const std::string& dir,
                              const std::string& filename, efsw::Action action,
                              const std::string& oldfilename) {
    fs::path    filepath   = fs::path(dir) / filename;
    std::string clean_file = clean_path(filepath);
    std::string ext        = filepath.extension().string();

    if (valid_exts.find(ext) == valid_exts.end()) {
      return;
    }

    if (verbose) {
      std::cout << "\n[WATCHER] Detected action (" << action_to_string(action)
                << ") on: " << filename << '\n';
    }

    bool compile_success = true;

    // 1. Run Shader Compiler ONLY for Add, Modified, or Moved actions
    bool is_add_or_modify =
        (action == efsw::Actions::Add || action == efsw::Actions::Modified ||
         action == efsw::Actions::Moved);

    if (is_add_or_modify && (ext == ".vert" || ext == ".frag")) {
      std::string compile_cmd = "\"\"" + abs_compiler + "\" -f \"" +
                                clean_file + "\" -o \"" + abs_shader_out +
                                "\"\"";

      if (verbose) {
        std::cout << "[WATCHER] Executing compilation: " << compile_cmd << '\n';
      }

      int ret_code = std::system(compile_cmd.c_str());
      if (ret_code != 0) {
        std::cerr << "[WATCHER] Error: Shader compilation failed for "
                  << filename << '\n';
        compile_success = false;
      }
    }

    // 2. Run Registry Generator for ALL actions (Add, Modified, Delete, Moved)
    // as long as compilation didn't fail
    if (compile_success) {
      std::string registry_cmd = "\"\"" + abs_registry + "\" -i \"" +
                                 abs_assets + "\" --header-dir \"" +
                                 abs_header_out + "\" --source-dir \"" +
                                 abs_source_out + "\"\"";

      if (verbose) {
        std::cout << "[WATCHER] Executing registry update: " << registry_cmd
                  << '\n';
      }

      int ret_code = std::system(registry_cmd.c_str());
      if (ret_code != 0) {
        std::cerr << "[WATCHER] Error: Asset registry generation failed.\n";
      } else if (verbose) {
        std::cout << "[WATCHER] Registry successfully updated.\n";
      }
    }
  });

  // 4. Start watching the assets directory recursively
  efsw::WatchID watchID =
      fileWatcher.addWatch(assets_dir.string(), &listener, true);
  if (watchID < 0) {
    std::cerr << "Failed to initialize watcher on directory: " << assets_dir
              << '\n';
    return 1;
  }

  fileWatcher.watch();

  std::cout << "Asset Watcher started successfully.\n"
            << "Watching directory: " << fs::absolute(assets_dir) << "\n"
            << "Listening for extensions: .vert, .frag, .png\n"
            << "Press ENTER to exit...\n";

  std::cin.get();
  return 0;
}
