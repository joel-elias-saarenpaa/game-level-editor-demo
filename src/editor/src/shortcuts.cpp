#include "editor/shortcuts.hpp"
#include "editor/console.hpp"
#include "editor/find_ui.hpp"

#include <cstring>
#include <imgui.h>

static Editor* _e = NULL;

static void act_quit(void) {
  _e->is_request_app_quit = true;
}
static void act_scene_create(void) {
}
static void act_scene_load(void) {
}
static void act_scene_delete(void) {
}

static void act_console_toggle(void) {
  console_toggle();
}
static void act_console_clear(void) {
  console_clear();
}

static void act_imgui_toggle(void) {
  _e->is_show_imgui_demo = !_e->is_show_imgui_demo;
}

static KeyMapping km_scene[] = {
    {KeyMapping::KEY_MAPPING_LEAF, "c", "Create scene", nullptr, 0,
     act_scene_create},
    {KeyMapping::KEY_MAPPING_LEAF, "l", "Load scene", nullptr, 0,
     act_scene_load},
    {KeyMapping::KEY_MAPPING_LEAF, "d", "Delete scene", nullptr, 0,
     act_scene_delete},
};

static KeyMapping km_console[] = {
    {KeyMapping::KEY_MAPPING_LEAF, "t", "Toggle console", nullptr, 0,
     act_console_toggle},
    {KeyMapping::KEY_MAPPING_LEAF, "c", "Clear console", nullptr, 0,
     act_console_clear},
};

static KeyMapping km_imgui[] = {
    {KeyMapping::KEY_MAPPING_LEAF, "t", "Toggle ImGui demo", nullptr, 0,
     act_imgui_toggle},
};

static void act_find_all(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Unknown);
}

static void act_find_asset(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Asset);
}

static void act_find_mesh(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Mesh);
}

static void act_find_material(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Material);
}

static void act_find_texture(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Texture);
}

static void act_find_nodeset(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Nodeset);
}

static void act_find_scene(void) {
  open_find_ui(_e, &_e->find_ui, FindItemKind::Scene);
}

static KeyMapping km_find[] = {
    {KeyMapping::KEY_MAPPING_LEAF, "f", "Find All", nullptr, 0, act_find_all},
    {KeyMapping::KEY_MAPPING_LEAF, "a", "Find Asset", nullptr, 0,
     act_find_asset},
    {KeyMapping::KEY_MAPPING_LEAF, "g", "Find Mesh", nullptr, 0, act_find_mesh},
    {KeyMapping::KEY_MAPPING_LEAF, "m", "Find Material", nullptr, 0,
     act_find_material},
    {KeyMapping::KEY_MAPPING_LEAF, "t", "Find Texture", nullptr, 0,
     act_find_texture},
    {KeyMapping::KEY_MAPPING_LEAF, "n", "Find Nodeset", nullptr, 0,
     act_find_nodeset},
    {KeyMapping::KEY_MAPPING_LEAF, "s", "Find Scene", nullptr, 0,
     act_find_scene},
};

static KeyMapping km_root_children[] = {
    {KeyMapping::KEY_MAPPING_LEAF, "q", "Quit", nullptr, 0, act_quit},
    {KeyMapping::KEY_MAPPING_GROUP, "f", "Find", km_find,
     (uint32_t)(sizeof(km_find) / sizeof(km_find[0])), nullptr},
    {KeyMapping::KEY_MAPPING_GROUP, "s", "Scene", km_scene,
     (uint32_t)(sizeof(km_scene) / sizeof(km_scene[0])), nullptr},
    {KeyMapping::KEY_MAPPING_GROUP, "c", "Console", km_console,
     (uint32_t)(sizeof(km_console) / sizeof(km_console[0])), nullptr},
    {KeyMapping::KEY_MAPPING_GROUP, "i", "ImGui", km_imgui,
     (uint32_t)(sizeof(km_imgui) / sizeof(km_imgui[0])), nullptr},

};

static KeyMapping km_root = {
    KeyMapping::KEY_MAPPING_GROUP,
    "",
    "<Leader>",
    km_root_children,
    (uint32_t)(sizeof(km_root_children) / sizeof(km_root_children[0])),
    nullptr,
};

static const KeyMapping* km_find_child(const KeyMapping* g, const char* key) {
  for (uint32_t i = 0; i < g->num_children; ++i) {
    const KeyMapping* c = &g->children[i];
    if (strcmp(c->key_str, key) == 0)
      return c;
  }
  return nullptr;
}

static bool km_is_prefix(const KeyMapping* g, const char* prefix) {
  const size_t plen = strlen(prefix);
  for (uint32_t i = 0; i < g->num_children; ++i) {
    const KeyMapping* c = &g->children[i];
    if (strncmp(c->key_str, prefix, plen) == 0)
      return true;
  }
  return false;
}

void update_leader_input(LeaderState* ls) {
  if (ImGui::GetIO().WantTextInput) {
    return;
  }

  constexpr double kPrefixTimeout = 0.6;

  // Space tap opens the popup. Does NOT close it — only Esc, a committed
  // leaf, or a bad key will close it.
  if (ImGui::IsKeyPressed(ImGuiKey_Space, false) && !ls->active) {
    ls->active      = true;
    ls->depth       = 0;
    ls->pending_len = 0;
  }

  if (!ls->active)
    return;

  // Esc — cancel.
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ls->reset();
    return;
  }

  // Backspace — up a level. At the root, do nothing (popup stays open).
  if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
    if (ls->depth > 0)
      --ls->depth;
    ls->pending_len = 0;
    return;
  }

  // Multi-char prefix timeout (gg, gd, ...). If you don't use multi-char
  // keys you can delete this block too.
  if (ls->pending_len > 0 &&
      ImGui::GetTime() - ls->pending_since > kPrefixTimeout) {
    ls->reset();
    return;
  }

  // Collect a letter press this frame.
  static const ImGuiKey kLetterKeys[] = {
      ImGuiKey_A, ImGuiKey_B, ImGuiKey_C, ImGuiKey_D, ImGuiKey_E, ImGuiKey_F,
      ImGuiKey_G, ImGuiKey_H, ImGuiKey_I, ImGuiKey_J, ImGuiKey_K, ImGuiKey_L,
      ImGuiKey_M, ImGuiKey_N, ImGuiKey_O, ImGuiKey_P, ImGuiKey_Q, ImGuiKey_R,
      ImGuiKey_S, ImGuiKey_T, ImGuiKey_U, ImGuiKey_V, ImGuiKey_W, ImGuiKey_X,
      ImGuiKey_Y, ImGuiKey_Z,
  };

  char c = 0;
  for (int i = 0; i < IM_ARRAYSIZE(kLetterKeys); ++i) {
    if (ImGui::IsKeyPressed(kLetterKeys[i], false)) {
      c = (char)('a' + i);
      break;
    }
  }
  if (!c)
    return;

  // Build candidate = pending + c.
  char candidate[KM_MAX_PENDING];
  memcpy(candidate, ls->pending, (size_t)ls->pending_len);
  candidate[ls->pending_len]     = c;
  candidate[ls->pending_len + 1] = '\0';
  const int candidate_len        = ls->pending_len + 1;

  const KeyMapping* node = ls->current();

  // Exact match?
  if (const KeyMapping* child = km_find_child(node, candidate)) {
    if (child->type == KeyMapping::KEY_MAPPING_GROUP) {
      if (ls->depth < KM_MAX_DEPTH)
        ls->path[ls->depth++] = child;
      ls->pending_len = 0;
    } else {
      if (child->action_fn) {
        console_info("%s", child->description_str);
        child->action_fn();
      }
      ls->reset(); // leaf committed → close
    }
    return;
  }

  // Prefix of a longer key (like 'g' before 'gg')?
  if (km_is_prefix(node, candidate)) {
    memcpy(ls->pending, candidate, (size_t)candidate_len + 1);
    ls->pending_len   = candidate_len;
    ls->pending_since = ImGui::GetTime();
    return;
  }

  // No match — close.
  ls->reset();
}

void render_leader_km(LeaderState* ls) {
  if (!ls->active)
    return;

  ImGuiIO&    io = ImGui::GetIO();
  const float em = ImGui::GetFontSize();

  ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
      ImGuiWindowFlags_NoCollapse;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.09f, 0.09f, 0.11f, 0.96f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.28f, 0.28f, 0.34f, 1.0f));

  ImGui::SetNextWindowPos(
      ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y - 40.0f),
      ImGuiCond_Always, ImVec2(0.5f, 1.0f));

  // Floor the width so short groups don't look scrawny. Height auto.
  ImGui::SetNextWindowSizeConstraints(ImVec2(28.0f * em, 0.0f),
                                      ImVec2(FLT_MAX, FLT_MAX));

  ImGui::SetNextWindowFocus();

  ImGui::Begin("##leader", nullptr, flags);

  // Breadcrumb
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.65f, 0.72f, 1.0f));
  ImGui::TextUnformatted("<Leader>");
  for (int i = 0; i < ls->depth; ++i) {
    ImGui::SameLine(0, 6);
    ImGui::TextUnformatted("->");
    ImGui::SameLine(0, 6);
    ImGui::TextUnformatted(ls->path[i]->key_str);
  }
  if (ls->pending_len > 0) {
    ImGui::SameLine(0, 6);
    ImGui::TextUnformatted("->");
    ImGui::SameLine(0, 6);
    ImGui::TextUnformatted(ls->pending);
  }
  ImGui::PopStyleColor();
  ImGui::Separator();

  // Children
  const KeyMapping* node = ls->current();
  const uint32_t    n    = node->num_children;

  if (n == 0) {
    ImGui::TextUnformatted("(empty)");
  } else {
    constexpr int max_rows   = 6;
    const int     num_rows   = (n < (uint32_t)max_rows) ? (int)n : max_rows;
    const int     num_cols   = (int)((n + num_rows - 1) / num_rows);
    const int     total_cols = num_cols * 2; // key + description per entry

    if (ImGui::BeginTable("##km", total_cols,
                          ImGuiTableFlags_SizingFixedFit |
                              ImGuiTableFlags_NoPadOuterX)) {
      for (int c = 0; c < total_cols; ++c) {
        const bool key_col = (c % 2) == 0;
        ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed,
                                key_col ? 3.0f * em : 22.0f * em);
      }

      // Row-major iteration; child index is column-major so items fill
      // down each column before wrapping to the next one.
      for (int r = 0; r < num_rows; ++r) {
        ImGui::TableNextRow();

        for (int c = 0; c < num_cols; ++c) {
          const uint32_t idx = (uint32_t)(c * num_rows + r);
          if (idx >= n)
            continue;

          const KeyMapping* child = &node->children[idx];
          const bool is_group = child->type == KeyMapping::KEY_MAPPING_GROUP;
          const int  base_col = c * 2;

          // --- Key column ---
          ImGui::TableSetColumnIndex(base_col + 0);
          ImGui::PushStyleColor(ImGuiCol_Text,
                                is_group ? ImVec4(0.55f, 0.80f, 1.00f, 1.0f)
                                         : ImVec4(1.00f, 0.78f, 0.42f, 1.0f));
          ImGui::TextUnformatted(child->key_str);
          ImGui::PopStyleColor();

          // --- Description column ---
          ImGui::TableSetColumnIndex(base_col + 1);
          if (is_group) {
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ImVec4(0.80f, 0.80f, 0.86f, 1.0f));
            ImGui::Text("%s  ->", child->description_str);
            ImGui::PopStyleColor();
          } else {
            ImGui::TextUnformatted(child->description_str);
          }
        }
      }
      ImGui::EndTable();
    }
  }

  ImGui::End();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);
}

void init_shortcuts(Editor* e) {
  e->leader.root = &km_root;
  _e             = e;
}
