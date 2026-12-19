// editor/find_ui.cpp
#include "editor/find_ui.hpp"

#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <imgui.h>

// -----------------------------------------------------------------------------
// Style palette (matches scene_ui / assets_ui)
// -----------------------------------------------------------------------------

static const ImVec4 kColPanelBg = ImVec4(0.09f, 0.09f, 0.11f, 0.96f);
static const ImVec4 kColBorder  = ImVec4(0.28f, 0.28f, 0.34f, 1.00f);
static const ImVec4 kColGroup   = ImVec4(0.55f, 0.80f, 1.00f, 1.00f);
static const ImVec4 kColDim     = ImVec4(0.65f, 0.65f, 0.72f, 1.00f);
static const ImVec4 kColAccent  = ImVec4(1.00f, 0.78f, 0.42f, 1.00f);
static const ImVec4 kColWarn    = ImVec4(1.00f, 0.55f, 0.35f, 1.00f);
static const ImVec4 kColDimBg   = ImVec4(0.00f, 0.00f, 0.00f, 0.60f);

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

static bool contains_ci(const char* hay, const char* needle) {
  if (needle[0] == '\0')
    return true;
  for (const char* h = hay; *h; ++h) {
    const char* a = h;
    const char* b = needle;
    while (*a && *b &&
           std::tolower((unsigned char)*a) == std::tolower((unsigned char)*b)) {
      ++a;
      ++b;
    }
    if (*b == '\0')
      return true;
  }
  return false;
}

static const char* kind_tag(FindItemKind k) {
  switch (k) {
  case FindItemKind::Asset:
    return "asset";
  case FindItemKind::Mesh:
    return "mesh";
  case FindItemKind::Material:
    return "mat";
  case FindItemKind::Texture:
    return "tex";
  case FindItemKind::Nodeset:
    return "nodeset";
  case FindItemKind::Scene:
    return "scene";
  default:
    return "";
  }
}

static const char* attention_tag(FindAttention a) {
  switch (a) {
  case FindAttention::NoMaterial:
    return "no material";
  case FindAttention::BrokenRef:
    return "broken ref";
  case FindAttention::Unreferenced:
    return "unused";
  case FindAttention::MissingImport:
    return "not imported";
  default:
    return "";
  }
}

static void rebuild_visible(FindUI* ui) {
  ui->visible_count   = 0;
  ui->attention_count = 0;

  for (int i = 0; i < ui->item_count; ++i) {
    const FindItem& it = ui->items[i];

    // Attention list is independent of the filter/search.
    if (it.attention != FindAttention::None) {
      if (ui->attention_count < MAX_FIND_VISIBLE)
        ui->attention[ui->attention_count++] = i;
    }

    if (ui->filter != FindItemKind::Unknown && it.kind != ui->filter)
      continue;
    if (!contains_ci(it.name, ui->search) && !contains_ci(it.path, ui->search))
      continue;
    if (ui->visible_count < MAX_FIND_VISIBLE)
      ui->visible[ui->visible_count++] = i;
  }

  if (ui->selected >= 0 && ui->selected < ui->item_count) {
    bool visible = false;
    for (int k = 0; k < ui->visible_count; ++k)
      if (ui->visible[k] == ui->selected) {
        visible = true;
        break;
      }
    if (!visible) {
      ui->selected    = -1;
      ui->detail_open = false;
    }
  }
}

// -----------------------------------------------------------------------------
// Category chips
// -----------------------------------------------------------------------------

struct CategoryChip {
  const char*  label;
  FindItemKind kind;
};

static const CategoryChip kChips[] = {
    {"all", FindItemKind::Unknown},        {"meshes", FindItemKind::Mesh},
    {"materials", FindItemKind::Material}, {"nodesets", FindItemKind::Nodeset},
    {"scenes", FindItemKind::Scene},       {"textures", FindItemKind::Texture},
    {"assets", FindItemKind::Asset},
};
static const int kChipCount = (int)(sizeof(kChips) / sizeof(kChips[0]));

// -----------------------------------------------------------------------------
// Needs-attention section
// -----------------------------------------------------------------------------

static bool draw_needs_attention(FindUI* ui) {
  if (ui->attention_count == 0)
    return false;

  char header[64];
  std::snprintf(header, sizeof(header), "Needs attention (%d)",
                ui->attention_count);

  ImGui::PushStyleColor(ImGuiCol_Text, kColWarn);
  const bool open =
      ImGui::TreeNodeEx(header, ImGuiTreeNodeFlags_DefaultOpen |
                                    ImGuiTreeNodeFlags_SpanAvailWidth);
  ImGui::PopStyleColor();

  bool clicked_item = false;

  if (open) {
    ImGui::Indent(8.0f);
    for (int k = 0; k < ui->attention_count; ++k) {
      const int       idx = ui->attention[k];
      const FindItem& it  = ui->items[idx];

      ImGui::PushID(100000 + idx);

      // Name — clicking selects and opens detail
      ImGui::PushStyleColor(ImGuiCol_Text, kColWarn);
      ImGui::TextUnformatted(it.name);
      ImGui::PopStyleColor();
      if (ImGui::IsItemClicked()) {
        ui->selected    = idx;
        ui->detail_open = true;
        clicked_item    = true;
      }

      // Attention reason, dim
      ImGui::SameLine(0, 8);
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::Text("(%s)", attention_tag(it.attention));
      ImGui::PopStyleColor();

      ImGui::PopID();
    }
    ImGui::Unindent(8.0f);
    ImGui::TreePop();
  }

  ImGui::Spacing();
  return clicked_item;
}

// -----------------------------------------------------------------------------
// List rows — shared by the main list
// -----------------------------------------------------------------------------

static void draw_list_row(FindUI* ui, int idx) {
  FindItem&  it       = ui->items[idx];
  const bool selected = (idx == ui->selected);

  ImGui::PushID(idx);

  // Row: name (colored by kind) + dim kind tag on the right
  const ImVec4 name_col = (it.attention != FindAttention::None)
                              ? kColWarn
                              : ((it.kind == FindItemKind::Nodeset ||
                                  it.kind == FindItemKind::Scene)
                                     ? kColGroup
                                     : ImVec4(0.92f, 0.92f, 0.92f, 1.0f));

  ImGui::PushStyleColor(ImGuiCol_Text, name_col);
  if (ImGui::Selectable(it.name, selected)) {
    ui->selected    = idx;
    ui->detail_open = true;
  }
  ImGui::PopStyleColor();

  // Kind tag on the right side of the row
  const char* tag = kind_tag(it.kind);
  if (tag[0]) {
    const float tag_w = ImGui::CalcTextSize(tag).x;
    const float row_w = ImGui::GetContentRegionAvail().x;
    ImGui::SameLine(row_w - tag_w - 8.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextUnformatted(tag);
    ImGui::PopStyleColor();
  }

  // Hover tooltip shows full path
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", it.path);

  // Drag out to place: user pressed and dragged past a threshold.
  if (ImGui::IsItemActive() &&
      ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)) {
    ui->place_item  = idx;
    ui->open        = false;
    ui->detail_open = false;
  }

  ImGui::PopID();
}

// -----------------------------------------------------------------------------
// Detail pane
// -----------------------------------------------------------------------------

static void draw_detail(FindUI* ui) {
  if (!ui->detail_open || ui->selected < 0 || ui->selected >= ui->item_count) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextDisabled("(select an item to see details)");
    ImGui::PopStyleColor();
    return;
  }

  const FindItem& it = ui->items[ui->selected];

  ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  ImGui::TextUnformatted(it.name);
  ImGui::PopStyleColor();

  ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
  ImGui::TextUnformatted(it.path);
  ImGui::PopStyleColor();

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  if (it.attention != FindAttention::None) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColWarn);
    ImGui::Text("⚠ %s", attention_tag(it.attention));
    ImGui::PopStyleColor();
    ImGui::Spacing();
  }

  // Per-kind placeholder sections. Fill these in with real data when the
  // asset pipeline is wired up.
  switch (it.kind) {
  case FindItemKind::Mesh: {
    if (ImGui::TreeNodeEx("Mesh", ImGuiTreeNodeFlags_DefaultOpen)) {
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted("Collider");
      ImGui::PopStyleColor();
      static int col = 0;
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::Combo("##col", &col, "none\0box\0sphere\0capsule\0convex\0");

      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted("Default material");
      ImGui::PopStyleColor();
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::InputText("##mat", (char*)"", 1, ImGuiInputTextFlags_ReadOnly);
      ImGui::TreePop();
    }
    break;
  }
  case FindItemKind::Material: {
    if (ImGui::TreeNodeEx("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
      static ImVec4 tint(1, 1, 1, 1);
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted("Albedo tint");
      ImGui::PopStyleColor();
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::ColorEdit4("##tint", (float*)&tint);
      ImGui::TreePop();
    }
    break;
  }
  case FindItemKind::Nodeset:
  case FindItemKind::Scene: {
    if (ImGui::TreeNodeEx("References", ImGuiTreeNodeFlags_DefaultOpen)) {
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted("(contents wired up by caller)");
      ImGui::PopStyleColor();
      ImGui::TreePop();
    }
    break;
  }
  default:
    break;
  }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  // Actions
  const bool can_place =
      (it.kind == FindItemKind::Mesh || it.kind == FindItemKind::Nodeset);

  if (can_place) {
    if (ImGui::Button("Place at cursor", ImVec2(-FLT_MIN, 0))) {
      ui->place_item = ui->selected;
      ui->open       = false;
    }
  }

  if (ImGui::Button("Configure...", ImVec2(-FLT_MIN, 0))) {
    ui->config_item = ui->selected;
    ui->open        = false;
  }
}

// -----------------------------------------------------------------------------
// Main
// -----------------------------------------------------------------------------
void open_find_ui(Editor* editor, FindUI* ui, FindItemKind filter) {

  ui->open        = true;
  ui->filter      = filter;
  ui->selected    = -1;
  ui->detail_open = false;
  ui->search[0]   = '\0';

  if (editor->active_file.is_ui_want_open) {
    ui->file_ui_was_open                = true;
    editor->active_file.is_ui_want_open = false;
  } else {
    ui->file_ui_was_open = false;
  }
}

void close_find_ui(Editor* editor, FindUI* ui) {
  ui->open = false;

  if (ui->file_ui_was_open) {
    editor->active_file.is_ui_want_open = true;
    ui->file_ui_was_open                = false;
  }
}

void show_find_ui(Editor* e) {
  FindUI* ui = &e->find_ui;

  if (!ui->open)
    return;

  rebuild_visible(ui);

  const ImGuiViewport* vp = ImGui::GetMainViewport();

  const float  w      = vp->WorkSize.x * 0.72f;
  const float  h      = vp->WorkSize.y * 0.75f;
  const ImVec2 center = ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f,
                               vp->WorkPos.y + vp->WorkSize.y * 0.5f);

  // --- Backdrop ---------------------------------------------------------
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, kColDimBg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("##find_backdrop", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoDecoration);
  const bool backdrop_clicked =
      ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0);
  ImGui::End();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();

  // --- Panel ------------------------------------------------------------
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(w, h));

  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, kColPanelBg);
  ImGui::PushStyleColor(ImGuiCol_Border, kColBorder);

  ImGui::Begin("##find_panel", nullptr, flags);

  // --- Title ------------------------------------------------------------
  ImGui::PushStyleColor(ImGuiCol_Text, kColGroup);
  ImGui::TextUnformatted("Find");
  ImGui::PopStyleColor();

  const char* scope_hint = "";
  for (int c = 0; c < kChipCount; ++c) {
    if (kChips[c].kind == ui->filter) {
      scope_hint = kChips[c].label;
      break;
    }
  }
  if (scope_hint[0]) {
    ImGui::SameLine(0, 8);
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::Text("· %s", scope_hint);
    ImGui::PopStyleColor();
  }

  ImGui::Spacing();

  // --- Search -----------------------------------------------------------
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::IsWindowAppearing())
    ImGui::SetKeyboardFocusHere();
  ImGui::InputTextWithHint("##find_search", "search...", ui->search,
                           sizeof(ui->search));
  const bool search_focused = ImGui::IsItemActive();

  // --- Category chips ---------------------------------------------------
  ImGui::Spacing();
  for (int c = 0; c < kChipCount; ++c) {
    const bool active = (ui->filter == kChips[c].kind);
    if (active) {
      ImGui::PushStyleColor(ImGuiCol_Button,
                            ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    if (ImGui::Button(kChips[c].label)) {
      ui->filter      = kChips[c].kind;
      ui->selected    = -1;
      ui->detail_open = false;
    }
    if (active)
      ImGui::PopStyleColor();
    if (c < kChipCount - 1)
      ImGui::SameLine();
  }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  // --- Body: list | detail ----------------------------------------------
  const float body_h = ImGui::GetContentRegionAvail().y;
  const bool  detail = ui->detail_open;

  const float detail_w =
      detail ? ImGui::GetContentRegionAvail().x * 0.42f : 0.0f;
  const float list_w =
      ImGui::GetContentRegionAvail().x - detail_w - (detail ? 8.0f : 0.0f);

  // List
  ImGui::BeginChild("##find_list", ImVec2(list_w, body_h), true);

  // Needs-attention section (only when no search filter is active, so the
  // list stays focused during a search)
  if (ui->search[0] == '\0' && ui->filter == FindItemKind::Unknown) {
    if (draw_needs_attention(ui)) {
      // item was clicked; keep detail open on next frame
    }
    if (ui->attention_count > 0) {
      ImGui::Separator();
      ImGui::Spacing();
    }
  }

  for (int k = 0; k < ui->visible_count; ++k)
    draw_list_row(ui, ui->visible[k]);

  if (ui->visible_count == 0) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
    ImGui::TextDisabled("(no matches)");
    ImGui::PopStyleColor();
  }

  // Keyboard navigation when the search field isn't focused
  if (!search_focused && ui->visible_count > 0) {
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
      int cur = 0;
      for (int i = 0; i < ui->visible_count; ++i)
        if (ui->visible[i] == ui->selected) {
          cur = i;
          break;
        }
      cur             = (cur + 1) % ui->visible_count;
      ui->selected    = ui->visible[cur];
      ui->detail_open = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
      int cur = 0;
      for (int i = 0; i < ui->visible_count; ++i)
        if (ui->visible[i] == ui->selected) {
          cur = i;
          break;
        }
      cur             = (cur - 1 + ui->visible_count) % ui->visible_count;
      ui->selected    = ui->visible[cur];
      ui->detail_open = true;
    }
  }

  ImGui::EndChild();

  if (detail) {
    ImGui::SameLine();
    ImGui::BeginChild("##find_detail", ImVec2(detail_w, body_h), true);
    draw_detail(ui);
    ImGui::EndChild();
  }

  // --- Close conditions -------------------------------------------------
  if (ImGui::IsKeyPressed(ImGuiKey_Escape))
    close_find_ui(e, ui);
  if (backdrop_clicked && !detail)
    close_find_ui(e, ui);
  if (backdrop_clicked && detail)
    ui->detail_open = false;

  ImGui::End();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);
}

void find_ui_clear_outputs(FindUI* ui) {
  ui->place_item  = -1;
  ui->config_item = -1;
}
