#pragma once

#include "nodes/nodes.hpp"

#include <cstdint>

#include <imgui.h>

#include <ImGuizmo.h>

typedef void (*KeyMapAction)(void);

struct KeyMapping {
  enum Type { KEY_MAPPING_GROUP, KEY_MAPPING_LEAF };

  Type        type;
  const char* key_str;
  const char* description_str;

  KeyMapping*  children;     // group only — nullptr for leaves
  uint32_t     num_children; // group only — 0 for leaves
  KeyMapAction action_fn;    // leaf only  — nullptr for groups
};

#define KM_MAX_DEPTH 8
#define KM_MAX_PENDING 16

#define KM_MAX_DEPTH 8
#define KM_MAX_PENDING 16

struct LeaderState {
  bool              active = false;
  const KeyMapping* root   = nullptr;
  const KeyMapping* path[KM_MAX_DEPTH];
  int               depth = 0;

  // Multi-char key accumulator (gg, gd, ...).
  char   pending[KM_MAX_PENDING] = {};
  int    pending_len             = 0;
  double pending_since           = 0.0;

  const KeyMapping* current() const {
    return depth ? path[depth - 1] : root;
  }

  void reset() {
    active      = false;
    depth       = 0;
    pending_len = 0;
  }
};

#define MAX_FIND_ITEMS 8192
#define MAX_FIND_VISIBLE MAX_FIND_ITEMS

enum class FindItemKind {
  Unknown = 0,
  Asset, // glTF, png, mp3, etc.
  Mesh,  // imported glTF node with mesh
  Material,
  Texture,
  Nodeset,
  Scene,
};

enum class FindAttention {
  None = 0,
  NoMaterial,    // mesh with no configured material
  BrokenRef,     // nodeset/scene with missing ref
  Unreferenced,  // asset not used anywhere
  MissingImport, // file on disk, not imported
};

struct FindItem {
  char          name[128];
  char          path[256];
  FindItemKind  kind;
  FindAttention attention;
};

struct FindUI {
  bool         open        = false;
  bool         show_needs  = true;
  FindItemKind filter      = FindItemKind::Unknown; // Unknown = all
  char         search[128] = "";
  int          selected    = -1;
  bool         detail_open = false;

  FindItem items[MAX_FIND_ITEMS];
  int      item_count = 0;

  int visible[MAX_FIND_VISIBLE];
  int visible_count = 0;

  int attention[MAX_FIND_VISIBLE];
  int attention_count = 0;

  // Output signals — set by this UI, read and cleared by the caller.
  int place_item  = -1;
  int config_item = -1;

  bool file_ui_was_open = false;
};

struct ImportUI {
  bool open;        // window visibility
  int  selected;    // index into file list, -1 = none
  int  typeFilter;  // 0 = All, else type index
  char search[128]; // search box buffer
};

enum class FileKind { None, WorldObjectTree };

// #define MAX_NODES 4096
//
// struct SceneNode {
//   const char* name;
//   int         depth;
//   bool        has_children;
//   bool        is_instance;
// };

struct WorldSettings {
  float skybox_color[3]  = {1.00f, 0.95f, 0.85f};
  char  skybox[128]      = "";
  float sun_direction[3] = {-0.4f, -0.8f, -0.2f};
  float sun_color[3]     = {1.00f, 0.95f, 0.85f};
  float sun_intensity    = 1.0f;

  float ambient_color[3]  = {0.70f, 0.75f, 0.80f};
  float ambient_intensity = 1.0f;

  bool  fog_enabled  = false;
  float fog_color[3] = {0.70f, 0.75f, 0.80f};
  float fog_density  = 0.02f;

  float exposure = 1.0f;
  float gamma    = 2.2f;

  char  music[128]   = "";
  float music_volume = 0.8f;
};

struct ActiveFile {
  FileKind kind      = FileKind::None;
  char     path[256] = "";
  bool     dirty     = false;

  WorldSettings world;
  Nodes         nodes;

  int        node_count    = 0;
  NodeHandle selected_node = INVALID_NODE_HANDLE;

  // Animation state
  bool  is_ui_want_open = true;
  float ui_open_t       = 1.0f;
};

struct Ray {
  glm::vec3 origin;
  glm::vec3 dir;
};

struct RayHit {
  glm::vec3 pos;
  glm::vec3 normal;
};

struct TriangleHit {
  float     t;
  glm::vec2 uv;
};

struct MeshPlacementPreview {
  bool       active = false;
  PoolHandle mesh;
  RayHit     hit;
  glm::vec3  pos;
};

struct Editor {
  bool is_simulate_game;

  bool is_request_app_quit;
  // bool      is_request_relative_mouse;
  bool      is_relative_mouse_applied = false;
  glm::vec2 last_mouse_state;

  bool is_show_imgui_demo;

  bool is_move_camera;

  bool is_viewport_hovered =
      false; // mouse over backdrop, not over another window/item
  bool is_camera_captured =
      false; // RMB look started over viewport and is still held

  ImGuizmo::OPERATION imguizmo_op;
  ImGuizmo::MODE      imguizmo_mode;

  LeaderState leader;

  MeshPlacementPreview mesh_placement_preview;
  ActiveFile           active_file;

  glm::vec3 last_player_pos = {0, 1, 0};
  glm::quat last_player_rot = glm::identity<glm::quat>();

  FindUI   find_ui;
  ImportUI import_ui;
};
