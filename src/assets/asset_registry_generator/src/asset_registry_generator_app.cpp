#include "asset_registry_generator/asset_registry_generator.hpp"

#include <cli11/cli11.hpp>
#include <iostream>

int main(int argc, char* argv[]) {
  CLI::App app{"Asset Registry Generator Tool"};

  asset_registry::generator_options options;
  bool                              verbose = false;

  app.add_flag("-v,--verbose", verbose, "Enable verbose logging");

  app.add_option("-i,--input-dir", options.input_dir,
                 "Path to assets input directory")
      ->required()
      ->check(CLI::ExistingDirectory);

  app.add_option("--header-dir", options.header_out_dir,
                 "Output directory for generated .hpp file")
      ->default_val(".");

  app.add_option("--source-dir", options.source_out_dir,
                 "Output directory for generated .cpp file")
      ->default_val(".");

  CLI11_PARSE(app, argc, argv);

  options.verbose = verbose;

  const auto result = asset_registry::generate(options);

  if (!result.success) {
    std::cerr << "Error: " << result.error_message << '\n';
    return 1;
  }

  std::cout << "Successfully generated asset registry (" << result.total_assets
            << " entries across " << result.type_count << " types):\n"
            << "  - Header: " << result.header_path << '\n'
            << "  - Source: " << result.source_path << '\n';

  return 0;
}
