#include <cli11/cli11.hpp>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_set>

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
  CLI::App app{"Vulkan Shader Compiler Tool"};

  fs::path input_file;
  fs::path output_dir = ".";
  bool     verbose    = false;

  // CLI flags & options
  app.add_flag("-v,--verbose", verbose, "Enable verbose logging");

  // Check that input file exists on disk
  app.add_option("-f,--file", input_file, "Path to input shader file")
      ->required()
      ->check(CLI::ExistingFile);

  // Output directory option
  app.add_option("-o,--out-dir", output_dir,
                 "Output directory for compiled .spv files")
      ->default_val(".");

  CLI11_PARSE(app, argc, argv);

  // 1. Ensure the output directory exists
  if (!fs::exists(output_dir)) {
    fs::create_directories(output_dir);
  }

  // 2. Validate shader extension
  std::string ext = input_file.extension().string(); // e.g., ".vert"
  static const std::unordered_set<std::string> valid_exts = {
      ".vert", ".frag", ".comp", ".geom", ".tesc", ".tese", ".mesh", ".task"};

  if (valid_exts.find(ext) == valid_exts.end()) {
    std::cerr << "Error: Unsupported shader file extension: " << ext << '\n';
    return 1;
  }

  // 3. Construct output file path: output_dir / "filename_ext.spv"
  std::string ext_name = ext.substr(1); // Strips the leading dot -> "vert"
  std::string out_filename =
      input_file.stem().string() + "." + ext_name + ".spv";
  fs::path output_path = output_dir / out_filename;

  // 4. Build command dynamically
  std::string command = "glslang -V --target-env vulkan1.3 " +
                        input_file.string() + " -o " + output_path.string();

  if (verbose) {
    std::cout << "[VERBOSE] Executing: " << command << '\n';
  }

  // 5. Execute system call
  int ret_code = std::system(command.c_str());
  if (ret_code != 0) {
    std::cerr << "Error: Shader compilation failed with exit code " << ret_code
              << '\n';
    return ret_code;
  }

  std::cout << "Successfully generated: " << output_path << '\n';
  return 0;
}
