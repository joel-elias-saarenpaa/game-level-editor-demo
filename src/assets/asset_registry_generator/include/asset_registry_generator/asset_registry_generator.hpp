#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace asset_registry {

/// Description of one class of assets. All extensions listed here are
/// emitted as a single generated asset type (enum + struct + registry).
///
/// Extensions may be simple (".png") or compound (".vert.spv"). Matching
/// is done on the filename suffix, preferring the longest declared
/// extension so ".vert.spv" wins over a hypothetical ".spv" entry.
struct asset_type_spec {
  /// Identifier stem used in generated names. E.g. "shader" yields:
  ///   enum asset_shader_id { ... };
  ///   struct shader_asset_entry {
  ///       asset_shader_id id;
  ///       const char* key;
  ///       ...
  ///   };
  ///   extern const shader_asset_entry asset_shader_registry[];
  ///   extern const std::size_t asset_shader_registry_count;
  std::string name;

  /// Extensions that belong to this type, including the leading dot.
  std::vector<std::string> extensions;

  /// When true, files sharing the same relative path with the matched
  /// extension stripped are merged into a single asset entry, with one
  /// nullable `const char* <stage>_path` field per extension:
  ///
  ///   shaders/mesh.vert.spv + shaders/mesh.frag.spv + shaders/mesh.comp.spv
  ///   ->  shader_asset_entry {
  ///           id        = ASSET_SHADERS_MESH,
  ///           key       = "shaders/mesh",
  ///           vert_path = ".../shaders/mesh.vert.spv",
  ///           frag_path = ".../shaders/mesh.frag.spv",
  ///           comp_path = ".../shaders/mesh.comp.spv",
  ///       }
  ///
  /// When false, every file becomes its own entry with fields
  /// `id`, `key` (relative path incl. extension) and `path` (absolute path).
  bool grouped = false;
};

struct generator_options {
  std::filesystem::path input_dir;            // required
  std::filesystem::path header_out_dir = "."; // where .hpp lands
  std::filesystem::path source_out_dir = "."; // where .cpp lands

  std::string header_filename = "asset_registry.hpp";
  std::string source_filename = "asset_registry.cpp";

  /// If empty, defaults to "<header-stem>/<header-filename>".
  std::string include_path;

  /// Asset type descriptions. Order does not affect generated output
  /// (entries are sorted alphabetically by key inside each type).
  std::vector<asset_type_spec> asset_types = {
      // Compiled shader stages, grouped by base name: `foo.vert.spv`,
      // `foo.frag.spv`, `foo.comp.spv` collapse into one
      // `shader_asset_entry`. Source .vert/.frag/.comp files are
      // intentionally not registered.
      {"shader", {".vert.spv", ".frag.spv", ".comp.spv"}, true},

      // Everything else stays one-file-per-entry. Duplicate extensions
      // across types are rejected at generate() time.
      {"image", {".png"}, false},
      {"gltf", {".gltf"}, false},
      {"scene", {".scene"}, false},
      {"asset", {".asset"}, false},
      {"prefab", {".prefab"}, false},
      {"node", {".node"}, false},
  };

  bool verbose = false;

  /// Optional sink for log lines. When null and verbose is true,
  /// messages are written to std::cout.
  std::function<void(const std::string&)> log_callback;
};

struct generation_result {
  bool        success = false;
  std::string error_message;

  /// Number of logical assets (grouped stages count once).
  std::size_t total_assets = 0;
  /// Number of asset types that ended up with at least one entry.
  std::size_t type_count = 0;

  std::filesystem::path header_path;
  std::filesystem::path source_path;
};

generation_result generate(const generator_options& options);

} // namespace asset_registry
