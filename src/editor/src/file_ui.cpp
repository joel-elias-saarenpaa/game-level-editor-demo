// editor/scene_ui.cpp
#include "editor/file_ui.hpp"
#include "core/debug.hpp"
#include "renderer/definitions.hpp"

#include <cfloat>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <string>

static const char* node_type_name(NodeType t) {
  static const char* kNames[] = {"Empty", "Light", "Static Mesh"};
  return kNames[(uint8_t)t];
}

// -----------------------------------------------------------------------------
// Style palette
// -----------------------------------------------------------------------------

static const ImVec4 kColPanelBg = ImVec4(0.09f, 0.09f, 0.11f, 0.96f);
static const ImVec4 kColBorder  = ImVec4(0.28f, 0.28f, 0.34f, 1.00f);
static const ImVec4 kColGroup   = ImVec4(0.55f, 0.80f, 1.00f, 1.00f);
static const ImVec4 kColDim     = ImVec4(0.65f, 0.65f, 0.72f, 1.00f);

// -----------------------------------------------------------------------------
// World settings section
// -----------------------------------------------------------------------------

static void draw_world_settings(WorldSettings* w) {
  ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  const bool open = ImGui::TreeNodeEx("World Settings",
                                      ImGuiTreeNodeFlags_DefaultOpen |
                                          ImGuiTreeNodeFlags_SpanAvailWidth);
  ImGui::PopStyleColor();

  if (!open)
    return;

  ImGui::Indent(8.0f);

  if (ImGui::TreeNodeEx("Skybox", ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Skybox Color");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    // ImGui::InputTextWithHint("##skybox", "sky_dawn.cube", w->skybox,
    //                          sizeof(w->skybox));
    ImGui::ColorEdit3("##skybox_col", w->skybox_color);
    ImGui::TreePop();
  }

  if (ImGui::TreeNodeEx("Sun", ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Direction");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat3("##sun_dir", w->sun_direction, -1.0f, 1.0f);

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Color");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::ColorEdit3("##sun_col", w->sun_color);

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Intensity");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##sun_int", &w->sun_intensity, 0.0f, 8.0f);

    ImGui::TreePop();
  }

  if (ImGui::TreeNode("Ambient")) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Color");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::ColorEdit3("##amb_col", w->ambient_color);

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Intensity");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##amb_int", &w->ambient_intensity, 0.0f, 2.0f);

    ImGui::TreePop();
  }

  if (ImGui::TreeNode("Fog")) {
    ImGui::Checkbox("Enabled", &w->fog_enabled);
    if (w->fog_enabled) {
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted("Color");
      ImGui::PopStyleColor();
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::ColorEdit3("##fog_col", w->fog_color);

      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted("Density");
      ImGui::PopStyleColor();
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::SliderFloat("##fog_den", &w->fog_density, 0.0f, 0.2f);
    }
    ImGui::TreePop();
  }

  if (ImGui::TreeNode("Post")) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Exposure");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##exposure", &w->exposure, 0.0f, 4.0f);

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Gamma");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##gamma", &w->gamma, 1.0f, 3.0f);

    ImGui::TreePop();
  }

  if (ImGui::TreeNode("Audio")) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Music");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##music", "music track...", w->music,
                             sizeof(w->music));

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Volume");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##music_vol", &w->music_volume, 0.0f, 1.0f);

    ImGui::TreePop();
  }

  ImGui::Unindent(8.0f);
  ImGui::TreePop();
}

// -----------------------------------------------------------------------------
// Node hierarchy section
// -----------------------------------------------------------------------------

// Append `h` to `parent`'s child list. If parent is invalid, `h` becomes a root
// (roots are simply nodes with an invalid parent, per your draw_node_hierarchy).

static void node_display_name(HierarchyNode& n, char* out, size_t out_sz) {
  if (n.name[0] != '\0') {
    snprintf(out, out_sz, "%s", n.name);
    return;
  }
  snprintf(out, out_sz, "%s", node_type_name(n.type));
}

static void draw_node_recursive(ActiveFile* f, NodeHandle h, HierarchyNode& n) {
  ImGui::PushID((int)h.index);

  // Recompute every frame — a child may have been added via the popup below
  // since the last frame, and the "has_children" used for the flags must
  // reflect that.
  const bool has_children = is_valid(n.first_child);

  ImGuiTreeNodeFlags nf =
      ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow |
      ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_FramePadding;
  if (!has_children)
    nf |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
  if (h.index == f->selected_node.index &&
      h.generation == f->selected_node.generation)
    nf |= ImGuiTreeNodeFlags_Selected;

  if (n.is_instance)
    ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);

  char label[32];
  node_display_name(n, label, sizeof(label));
  const bool node_open = ImGui::TreeNodeEx(label, nf);
  const bool pushed = node_open && !(nf & ImGuiTreeNodeFlags_NoTreePushOnOpen);

  if (n.is_instance)
    ImGui::PopStyleColor();

  if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
    f->selected_node = h;

  // ---- Right-click menu ------------------------------------------------
  if (ImGui::BeginPopupContextItem("##node_ctx")) {
    if (ImGui::BeginMenu("Add Child")) {
      if (ImGui::MenuItem("Empty")) {
        NodeHandle c = add_node(f, NodeType::EMPTY, h);
        if (is_valid(c))
          f->selected_node = c;
      }
      if (ImGui::MenuItem("Light")) {
        NodeHandle c = add_node(f, NodeType::LIGHT, h);
        if (is_valid(c))
          f->selected_node = c;
      }
      if (ImGui::MenuItem("Static Mesh")) {
        NodeHandle c = add_node(f, NodeType::STATIC_MESH, h);
        if (is_valid(c))
          f->selected_node = c;
      }

      ImGui::EndMenu();
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Rename")) {
      // TODO
    }
    if (ImGui::MenuItem("Delete")) {
      // TODO: nodes_remove(&f->nodes, h); (recursive)
    }

    ImGui::EndPopup();
  }
  // ---------------------------------------------------------------------

  if (has_children && pushed) {
    NodeHandle child = n.first_child;
    while (is_valid(child)) {
      HierarchyNode* cn = pool_get(&f->nodes.hierarchy, child);
      if (!cn)
        break;
      NodeHandle next = cn->next_sibling;
      draw_node_recursive(f, child, *cn);
      child = next;
    }
    ImGui::TreePop();
  }

  ImGui::PopID();
}

static void draw_node_hierarchy(ActiveFile* f) {
  ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  const bool open = ImGui::TreeNodeEx("Node Hierarchy",
                                      ImGuiTreeNodeFlags_DefaultOpen |
                                          ImGuiTreeNodeFlags_SpanAvailWidth);
  ImGui::PopStyleColor();

  if (!open)
    return;

  ImGui::Indent(8.0f);
  ImGui::BeginChild("##node_hierarchy", ImVec2(0, 0), false);

  // Right-click on empty space → add a root node.
  if (ImGui::BeginPopupContextWindow("##root_ctx",
                                     ImGuiPopupFlags_MouseButtonRight |
                                         ImGuiPopupFlags_NoOpenOverItems)) {
    if (ImGui::MenuItem("Add Root Empty")) {
      NodeHandle c = add_node(f, NodeType::EMPTY, INVALID_NODE_HANDLE);
      if (is_valid(c))
        f->selected_node = c;
    }
    if (ImGui::MenuItem("Add Root Light")) {
      NodeHandle c = add_node(f, NodeType::LIGHT, INVALID_NODE_HANDLE);
      if (is_valid(c))
        f->selected_node = c;
    }
    if (ImGui::MenuItem("Add Root Static Mesh")) {
      NodeHandle c = add_node(f, NodeType::STATIC_MESH, INVALID_NODE_HANDLE);
      if (is_valid(c))
        f->selected_node = c;
    }
    ImGui::EndPopup();
  }

  pool_for_each(&f->nodes.hierarchy, [&](NodeHandle h, HierarchyNode& n) {
    if (!is_valid(n.parent)) // roots only; children draw via recursion
      draw_node_recursive(f, h, n);
  });

  if (f->nodes.hierarchy.count == 0) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextDisabled("(empty)");
    ImGui::PopStyleColor();
  }

  ImGui::EndChild();
  ImGui::Unindent(8.0f);
  ImGui::TreePop();
}

// -----------------------------------------------------------------------------
// Empty state (no file open)
// -----------------------------------------------------------------------------

static void draw_empty_state() {
  ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
  ImGui::TextUnformatted("No file open");
  ImGui::Spacing();
  ImGui::TextUnformatted("Ctrl+N   new scene");
  ImGui::TextUnformatted("Ctrl+Shift+N  new nodeset");
  ImGui::TextUnformatted("Ctrl+O   open...");
  ImGui::PopStyleColor();
}

// -----------------------------------------------------------------------------
// File header
// -----------------------------------------------------------------------------

static void draw_file_header(ActiveFile* f) {
  if (f->kind == FileKind::None)
    return;

  const char* display = (f->path[0] != '\0') ? f->path : "(untitled)";

  const char* type_tag = "";
  {
    const char* dot = std::strrchr(display, '.');
    if (dot && dot[1] != '\0') {
      if (std::strcmp(dot, ".scene") == 0)
        type_tag = "scene";
      else if (std::strcmp(dot, ".nodeset") == 0)
        type_tag = "nodeset";
      else
        type_tag = dot + 1;
    }
  }

  ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  ImGui::TextUnformatted(display);
  ImGui::PopStyleColor();

  if (type_tag[0] != '\0') {
    ImGui::SameLine(0, 8);
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::Text("[%s]", type_tag);
    ImGui::PopStyleColor();
  }

  if (f->dirty) {
    ImGui::SameLine(0, 6);
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("*");
    ImGui::PopStyleColor();
  }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();
}

// -----------------------------------------------------------------------------
// Menu bar
// -----------------------------------------------------------------------------

static void draw_menu_bar(ActiveFile* f) {
  if (!ImGui::BeginMenuBar())
    return;

  if (ImGui::BeginMenu("File")) {
    if (f->kind != FileKind::None) {
      if (ImGui::MenuItem("Save", "Ctrl+S")) {
      }
      if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) {
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Close File", "Ctrl+W")) {
      }
      ImGui::Separator();
    }
    if (ImGui::MenuItem("New Scene", "Ctrl+N")) {
    }
    if (ImGui::MenuItem("New Nodeset", "Ctrl+Shift+N")) {
    }
    if (ImGui::MenuItem("Open...", "Ctrl+O")) {
    }
    ImGui::EndMenu();
  }

  if (f->kind != FileKind::None && ImGui::BeginMenu("Create")) {
    if (ImGui::MenuItem("Empty Transform", "Ctrl+Shift+T")) {
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Mesh...")) {
    }
    if (ImGui::MenuItem("Light")) {
    }
    if (ImGui::MenuItem("Collider")) {
    }
    if (ImGui::MenuItem("Audio Source")) {
    }
    if (ImGui::MenuItem("Particle Emitter")) {
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Instance Nodeset...")) {
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("View")) {
    if (ImGui::MenuItem("Frame Selection", "F")) {
    }
    if (ImGui::MenuItem("Toggle Grid", "G")) {
    }
    if (ImGui::MenuItem("Toggle Gizmos", "Shift+G")) {
    }
    ImGui::EndMenu();
  }

  if (f->kind == FileKind::WorldObjectTree && ImGui::BeginMenu("Simulate")) {
    if (ImGui::MenuItem("Play", "F5")) {
    }
    if (ImGui::MenuItem("Pause", "F6")) {
    }
    if (ImGui::MenuItem("Stop", "F7")) {
    }
    ImGui::EndMenu();
  }

  ImGui::EndMenuBar();
}

// -----------------------------------------------------------------------------
// Panel
// -----------------------------------------------------------------------------

void show_file_ui(ActiveFile* f) {
  // --- Advance the animation ------------------------------------------
  // Exponential smoothing: fast toward the target, no overshoot.
  const float target = f->is_ui_want_open ? 1.0f : 0.0f;
  const float dt     = ImGui::GetIO().DeltaTime;
  const float speed  = 14.0f; // tune for feel: higher = snappier

  // Snap when very close to avoid an infinite asymptote.
  if (fabsf(target - f->ui_open_t) < 0.001f) {
    f->ui_open_t = target;
  } else {
    f->ui_open_t += (target - f->ui_open_t) * (1.0f - expf(-speed * dt));
  }

  // Fully closed — nothing to draw.
  if (f->ui_open_t < 0.001f)
    return;

  // --- Position --------------------------------------------------------
  const ImGuiViewport* vp  = ImGui::GetMainViewport();
  const float          pad = 40.0f;

  const float target_x = vp->WorkPos.x + pad;
  const float target_y = vp->WorkPos.y + pad;
  const float panel_w  = std::max(vp->WorkSize.x / 5.0f, 400.0f);
  const float panel_h  = vp->WorkSize.y - pad * 2.0f;

  // Off-screen x is one full panel width + shadow margin to the left.
  const float hidden_x = -panel_w - 24.0f;
  const float cur_x    = hidden_x + (target_x - hidden_x) * f->ui_open_t;

  ImGui::SetNextWindowPos(ImVec2(cur_x, target_y));
  ImGui::SetNextWindowSize(ImVec2(panel_w, panel_h));

  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoBringToFrontOnFocus |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar |
      ImGuiWindowFlags_NoNavInputs;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);

  // Fade the whole window with the slide.
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, f->ui_open_t);

  ImGui::PushStyleColor(ImGuiCol_WindowBg, kColPanelBg);
  ImGui::PushStyleColor(ImGuiCol_Border, kColBorder);

  ImGui::Begin("###file_panel", nullptr, flags);

  draw_menu_bar(f);
  draw_file_header(f);

  switch (f->kind) {
  case FileKind::WorldObjectTree:
    draw_node_hierarchy(f);
    break;
  case FileKind::None:
  default:
    draw_empty_state();
    break;
  }

  ImGui::End();

  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(4); // rounding, padding, border, alpha
}

// -----------------------------------------------------------------------------
// Node inspector panel
// -----------------------------------------------------------------------------

// Returns true if the user changed any component.
static bool drag_vec3(const char* label,
                      glm::vec3&  v,
                      float       speed = 1.0f,
                      float       lo    = 0.0f,
                      float       hi    = 0.0f,
                      const char* fmt   = "%.3f") {
  float      tmp[3]  = {v.x, v.y, v.z};
  const bool changed = ImGui::DragFloat3(label, tmp, speed, lo, hi, fmt);
  if (changed)
    v = {tmp[0], tmp[1], tmp[2]};
  return changed;
}

// Returns true if the user changed any component.
static bool color_edit3(const char* label, glm::vec3& v) {
  float      tmp[3]  = {v.x, v.y, v.z};
  const bool changed = ImGui::ColorEdit3(label, tmp);
  if (changed)
    v = {tmp[0], tmp[1], tmp[2]};
  return changed;
}

// Returns true if the user changed the value.
static bool slider_float(const char* label,
                         float&      v,
                         float       lo,
                         float       hi,
                         const char* fmt = "%.3f") {
  return ImGui::SliderFloat(label, &v, lo, hi, fmt);
}

// Returns true if the user changed any component.
static bool slider_vec3(const char* label,
                        glm::vec3&  v,
                        float       lo,
                        float       hi,
                        const char* fmt = "%.3f") {
  float      tmp[3]  = {v.x, v.y, v.z};
  const bool changed = ImGui::SliderFloat3(label, tmp, lo, hi, fmt);
  if (changed)
    v = {tmp[0], tmp[1], tmp[2]};
  return changed;
}

// Populate this with whatever your Transform / payload structs actually contain.
static void draw_inspector_contents(ActiveFile* f, HierarchyNode& n) {
  // --- Identity --------------------------------------------------------
  ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
  ImGui::TextUnformatted("Name");
  ImGui::PopStyleColor();
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::InputText("##insp_name", n.name, sizeof(n.name)))
    f->dirty = true;

  ImGui::Spacing();

  // ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
  // ImGui::Text("Type: %s", node_type_name(n.type));
  // ImGui::PopStyleColor();
  // if (n.is_instance) {
  //   ImGui::SameLine(0, 8);
  //   ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  //   ImGui::TextUnformatted("[instance]");
  //   ImGui::PopStyleColor();
  // }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  // --- Transform -------------------------------------------------------
  ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  const bool xform_open =
      ImGui::TreeNodeEx("Transform", ImGuiTreeNodeFlags_DefaultOpen |
                                         ImGuiTreeNodeFlags_SpanAvailWidth);
  ImGui::PopStyleColor();

  if (xform_open) {
    ImGui::Indent(8.0f);

    Transform& t = n.local_transform;

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Position");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (drag_vec3("##insp_pos", t.local_position, 0.01f))
      f->dirty = true;

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Rotation");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    // Swap for DragFloat4 / quaternion if your Transform uses one.
    if (drag_vec3("##insp_rot", t.local_euler_degrees, 0.25f))
      f->dirty = true;

    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted("Scale");
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (drag_vec3("##insp_scl", t.local_scale, 0.01f, 0.0001f, FLT_MAX))
      f->dirty = true;

    ImGui::Unindent(8.0f);
    ImGui::TreePop();
  }

  // --- Type-specific ---------------------------------------------------
  if (n.type == NodeType::LIGHT && is_valid(n.payload)) {
    LightData* L = pool_get(&f->nodes.lights, n.payload);
    if (L) {
      ImGui::Spacing();

      ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
      const bool light_open =
          ImGui::TreeNodeEx("Light", ImGuiTreeNodeFlags_DefaultOpen |
                                         ImGuiTreeNodeFlags_SpanAvailWidth);
      ImGui::PopStyleColor();
      if (light_open) {
        ImGui::Indent(8.0f);

        ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
        ImGui::TextUnformatted("Color");
        ImGui::PopStyleColor();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (color_edit3("##insp_light_col", L->color_rgb))
          f->dirty = true;

        ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
        ImGui::TextUnformatted("Intensity");
        ImGui::PopStyleColor();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (slider_float("##insp_light_int", L->intensity, 0.0f, 20.0f))
          f->dirty = true;

        ImGui::Unindent(8.0f);
        ImGui::TreePop();
      }
    }
  }

  if (n.type == NodeType::STATIC_MESH && is_valid(n.payload)) {
    StaticMeshData* SM = pool_get(&f->nodes.static_meshes, n.payload);
    if (SM) {
      ImGui::Spacing();

      ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
      const bool sm_open = ImGui::TreeNodeEx(
          "Static Mesh",
          ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
      ImGui::PopStyleColor();
      if (sm_open) {
        ImGui::Indent(8.0f);

        ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
        ImGui::TextUnformatted("Mesh Reference");
        ImGui::PopStyleColor();
        ImGui::SetNextItemWidth(-FLT_MIN);

        // int value = SM->mesh_resource_idx;
        // if (ImGui::DragInt("##insp_handle", &value, 0.1f, 0, MAX_MESHES - 1))
        //   f->dirty = true;
        // SM->mesh_resource_idx = value;

        ImGui::Unindent(8.0f);
        ImGui::TreePop();
      }
    }
  }
}

void show_node_inspector(ActiveFile* f) {
  if (!is_valid(f->selected_node))
    return;

  HierarchyNode* n = pool_get(&f->nodes.hierarchy, f->selected_node);
  if (!n) {
    f->selected_node = INVALID_NODE_HANDLE;
    return;
  }

  const ImGuiViewport* vp  = ImGui::GetMainViewport();
  const float          pad = 40.0f;

  const float target_x = vp->WorkPos.x + pad;
  const float target_y = vp->WorkPos.y + pad;
  const float panel_w  = std::max(vp->WorkSize.x / 5.0f, 400.0f);

  const float hidden_x = -panel_w - 24.0f;
  const float cur_x    = hidden_x + (target_x - hidden_x) * f->ui_open_t;

  const float inspector_x = fmaxf(cur_x + panel_w + pad, target_x);

  ImGui::SetNextWindowPos(ImVec2(inspector_x, target_y));

  const float max_h = vp->WorkSize.y - pad * 2.0f;
  ImGui::SetNextWindowSizeConstraints(ImVec2(panel_w, 0.0f),
                                      ImVec2(panel_w, max_h));

  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoBringToFrontOnFocus |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar |
      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNavInputs;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14)); // <- bigger
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);

  ImGui::PushStyleColor(ImGuiCol_WindowBg, kColPanelBg);
  ImGui::PushStyleColor(ImGuiCol_Border, kColBorder);

  ImGui::Begin("###node_inspector", nullptr, flags);

  if (ImGui::BeginMenuBar()) {
    if (ImGui::BeginMenu(node_type_name(n->type))) {
      if (ImGui::MenuItem("Deselect", nullptr)) {
        f->selected_node = INVALID_NODE_HANDLE;
      }
      ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
  }

  draw_inspector_contents(f, *n);

  // Keeps the last widget from sitting flush against the bottom border.
  // Auto-resize will include this in the fit.
  ImGui::Dummy(ImVec2(0.0f, 40));

  ImGui::End();

  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);
}

void update_file_ui_input(ActiveFile* f) {
  if (!ImGui::GetIO().WantTextInput &&
      ImGui::IsKeyPressed(ImGuiKey_Tab, /*repeat=*/false)) {
    f->is_ui_want_open = !f->is_ui_want_open;
  }

  if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_D)) {
    f->selected_node = INVALID_NODE_HANDLE;
  }
}
