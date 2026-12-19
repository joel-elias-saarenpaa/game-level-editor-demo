#include "asset_registry_generator/asset_registry_generator.hpp"

#include <cctype>
#include <fstream>
#include <iostream>
#include <map>
#include <unordered_map>

namespace asset_registry {

namespace fs = std::filesystem;

namespace {

/// One logical asset discovered during the scan.
/// For grouped types, `paths_by_ext` holds one path per stage
/// extension. For ungrouped types it holds exactly one entry.
struct asset_entry_data {
  std::string                        key;
  std::map<std::string, std::string> paths_by_ext;
};

// "generated/shaders/mesh_vert.spv" -> "ASSET_SHADERS_MESH_VERT_SPV"
std::string make_enum_identifier(const std::string& key) {
  std::string result = "ASSET_";
  for (char c : key) {
    if (std::isalnum(static_cast<unsigned char>(c))) {
      result += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    } else if (!result.empty() && result.back() != '_') {
      result += '_';
    }
  }
  if (!result.empty() && result.back() == '_') {
    result.pop_back();
  }

  // Strip "GENERATED_" wherever it appears.
  std::size_t pos = result.find("GENERATED_");
  while (pos != std::string::npos) {
    result.erase(pos, 10);
    pos = result.find("GENERATED_");
  }
  return result;
}

std::string to_upper(std::string str) {
  for (char& c : str) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return str;
}

// ".png"      -> "png"
// ".vert.spv" -> "vert"
std::string ext_to_field_name(const std::string& ext) {
  std::string s = (!ext.empty() && ext.front() == '.') ? ext.substr(1) : ext;
  // Strip a trailing ".spv" so compound shader extensions yield the
  // stage name; plain extensions are returned unchanged.
  constexpr const char* kSpvSuffix = ".spv";
  constexpr std::size_t kSpvLen    = 4;
  if (s.size() > kSpvLen &&
      s.compare(s.size() - kSpvLen, kSpvLen, kSpvSuffix) == 0) {
    s.erase(s.size() - kSpvLen);
  }
  return s;
}

// True when `filename` ends with `ext`.
bool filename_has_extension(const std::string& filename,
                            const std::string& ext) {
  return filename.size() >= ext.size() &&
         filename.compare(filename.size() - ext.size(), ext.size(), ext) == 0;
}

} // namespace

generation_result generate(const generator_options& options) {
  generation_result result;

  auto log = [&](const std::string& msg) {
    if (!options.verbose)
      return;
    if (options.log_callback) {
      options.log_callback(msg);
    } else {
      std::cout << msg << '\n';
    }
  };

  // --- Validate input --------------------------------------------------
  std::error_code ec;
  if (!fs::exists(options.input_dir, ec) || ec ||
      !fs::is_directory(options.input_dir, ec) || ec) {
    result.error_message =
        "Input directory does not exist or is not a directory: " +
        options.input_dir.string();
    return result;
  }

  // --- Ensure output directories exist ---------------------------------
  fs::create_directories(options.header_out_dir, ec);
  if (ec) {
    result.error_message =
        "Failed to create header output directory: " + ec.message();
    return result;
  }
  fs::create_directories(options.source_out_dir, ec);
  if (ec) {
    result.error_message =
        "Failed to create source output directory: " + ec.message();
    return result;
  }

  // --- Validate extensions are unique across types ---------------------
  // (Matching itself is done by suffix scan below; this just catches
  // configuration mistakes early.)
  std::unordered_map<std::string, std::size_t> ext_to_type;
  for (std::size_t i = 0; i < options.asset_types.size(); ++i) {
    const auto& spec = options.asset_types[i];
    for (const auto& ext : spec.extensions) {
      auto [it, inserted] = ext_to_type.emplace(ext, i);
      if (!inserted && it->second != i) {
        result.error_message =
            "Extension '" + ext + "' is assigned to multiple asset types ('" +
            options.asset_types[it->second].name + "' and '" + spec.name + "')";
        return result;
      }
    }
  }

  // --- Collect assets by type ------------------------------------------
  std::vector<std::map<std::string, asset_entry_data>> storage(
      options.asset_types.size());

  for (const auto& entry :
       fs::recursive_directory_iterator(options.input_dir, ec)) {
    if (ec)
      break;
    if (!entry.is_regular_file())
      continue;

    const std::string filename = entry.path().filename().string();

    // Find the longest declared extension that this filename ends with.
    const asset_type_spec* matched_spec     = nullptr;
    std::size_t            matched_type_idx = 0;
    std::string            matched_ext;
    for (std::size_t i = 0; i < options.asset_types.size(); ++i) {
      for (const auto& ext : options.asset_types[i].extensions) {
        if (!filename_has_extension(filename, ext))
          continue;
        if (matched_spec == nullptr || ext.size() > matched_ext.size()) {
          matched_spec     = &options.asset_types[i];
          matched_type_idx = i;
          matched_ext      = ext;
        }
      }
    }
    if (matched_spec == nullptr)
      continue;

    const auto& spec = *matched_spec;

    const fs::path rel = fs::relative(entry.path(), options.input_dir);

    // Key shape: "<immediate_parent>/<filename>". We deliberately drop the
    // intermediate directories (and the input_dir name) so a deep path like
    // "images/prototyping/Red/texture_13.png" collapses to
    // "Red/texture_13.png".
    const std::string parent_name  = rel.parent_path().filename().string();
    const std::string rel_filename = rel.filename().string();
    std::string       rel_str =
        parent_name.empty() ? rel_filename : parent_name + "/" + rel_filename;

    std::string key;
    if (spec.grouped) {
      // Strip the *matched* extension (e.g. ".vert.spv") from the end so
      // "shaders/debug.vert.spv" + ".vert.spv" -> "shaders/debug".
      key = rel_str.substr(0, rel_str.size() - matched_ext.size());
    } else {
      key = rel_str;
    }
    const std::string abs_path = fs::absolute(entry.path()).generic_string();

    auto& bucket = storage[matched_type_idx];

    auto [entry_it, entry_inserted] = bucket.try_emplace(key);
    if (entry_inserted) {
      entry_it->second.key = key;
      ++result.total_assets;
    }

    auto [_, path_inserted] =
        entry_it->second.paths_by_ext.emplace(matched_ext, abs_path);
    if (entry_inserted) {
      log("[VERBOSE] Registered [" + spec.name + "] asset: \"" + key + "\" (" +
          matched_ext + ") -> \"" + abs_path + "\"");
    } else if (path_inserted) {
      log("[VERBOSE] Added stage [" + matched_ext + "] to [" + spec.name +
          "] asset: \"" + key + "\" -> \"" + abs_path + "\"");
    } else {
      log("[VERBOSE] Duplicate stage [" + matched_ext + "] for [" + spec.name +
          "] asset: \"" + key + "\" (keeping first)");
    }
  }

  if (ec) {
    result.error_message =
        "Error while iterating input directory: " + ec.message();
    return result;
  }

  for (const auto& bucket : storage) {
    if (!bucket.empty())
      ++result.type_count;
  }

  // --- Generate header -------------------------------------------------
  const fs::path header_path = options.header_out_dir / options.header_filename;

  std::ofstream hpp_file(header_path);
  if (!hpp_file.is_open()) {
    result.error_message = "Failed to create " + header_path.string();
    return result;
  }

  hpp_file << "#pragma once\n\n"
           << "#include <cstddef>\n\n";

  for (std::size_t i = 0; i < options.asset_types.size(); ++i) {
    const auto&        spec      = options.asset_types[i];
    const std::string& type_name = spec.name;

    // --- Enum first: the struct below references it. -----------------
    const std::string upper_type = to_upper(type_name);
    hpp_file << "enum asset_" << type_name << "_id {\n";
    for (const auto& [key, data] : storage[i]) {
      hpp_file << "    " << make_enum_identifier(key) << ",\n";
    }
    hpp_file << "    ASSET_" << upper_type << "_NUM\n";
    hpp_file << "};\n\n";

    // --- Struct: carries its own enum id. ----------------------------
    hpp_file << "struct " << type_name << "_asset_entry {\n"
             << "    asset_" << type_name << "_id id;\n"
             << "    const char* key;\n";
    if (spec.grouped) {
      for (const auto& ext : spec.extensions) {
        hpp_file << "    const char* " << ext_to_field_name(ext)
                 << "_path;  // from " << ext << ", may be nullptr\n";
      }
    } else {
      hpp_file << "    const char* path;\n";
    }
    hpp_file << "};\n\n";

    // --- Registry externs --------------------------------------------
    hpp_file << "extern const " << type_name << "_asset_entry asset_"
             << type_name << "_registry[];\n";
    hpp_file << "extern const std::size_t asset_" << type_name
             << "_registry_count;\n\n";
  }

  hpp_file.close();
  result.header_path = header_path;

  // --- Generate source -------------------------------------------------
  const fs::path source_path = options.source_out_dir / options.source_filename;

  std::ofstream cpp_file(source_path);
  if (!cpp_file.is_open()) {
    result.error_message = "Failed to create " + source_path.string();
    return result;
  }

  std::string include_path = options.include_path;
  if (include_path.empty()) {
    include_path =
        header_path.stem().string() + '/' + header_path.filename().string();
  }
  cpp_file << "#include \"" << include_path << "\"\n\n";

  for (std::size_t i = 0; i < options.asset_types.size(); ++i) {
    const auto&        spec      = options.asset_types[i];
    const std::string& type_name = spec.name;
    const auto&        bucket    = storage[i];

    if (bucket.empty()) {
      // Zero-length arrays are not standard C++; use a 1-element sentinel
      // with an explicit count of 0, same trick as the original.
      cpp_file << "const " << type_name << "_asset_entry asset_" << type_name
               << "_registry[1] = {};\n"
               << "const std::size_t asset_" << type_name
               << "_registry_count = 0;\n\n";
      continue;
    }

    cpp_file << "const " << type_name << "_asset_entry asset_" << type_name
             << "_registry[] = {\n";
    for (const auto& [key, data] : bucket) {
      // First field is the enum id; keep in lockstep with the header
      // generator above (same make_enum_identifier call).
      cpp_file << "    {" << make_enum_identifier(key) << ", \"" << key << "\"";

      if (spec.grouped) {
        for (const auto& ext : spec.extensions) {
          cpp_file << ", ";
          auto it = data.paths_by_ext.find(ext);
          if (it != data.paths_by_ext.end()) {
            cpp_file << "\"" << it->second << "\"";
          } else {
            cpp_file << "nullptr";
          }
        }
      } else {
        auto        it = data.paths_by_ext.begin();
        const char* path =
            (it != data.paths_by_ext.end()) ? it->second.c_str() : "";
        cpp_file << ", \"" << path << "\"";
      }

      cpp_file << "},\n";
    }
    cpp_file << "};\n\n"
             << "const std::size_t asset_" << type_name
             << "_registry_count = sizeof(asset_" << type_name
             << "_registry) / sizeof(asset_" << type_name
             << "_registry[0]);\n\n";
  }

  cpp_file.close();
  result.source_path = source_path;

  result.success = true;
  return result;
}

} // namespace asset_registry
