#include "editor/import_ui.hpp"

#include <cstring>
#include <imgui.h>

// ─────────────────────────────────────────────────────────────────────────────
// Mock data - throwaway, just to preview the layout
// ─────────────────────────────────────────────────────────────────────────────

struct MockFile {
  const char* name;      // "Flame" for shaders, "Character.gltf" otherwise
  const char* path;      // primary path, or "Assets/Shaders/Flame.*"
  int         type;      // index into kTypeNames
  int         state;     // 0 = not imported, 1 = imported, 2 = broken
  const char* stages[8]; // shader stage extensions; empty for non-shaders
  int         stageCount;
  const char* brokenNote; // shown in config when state == 2
};

static const char* kTypeNames[] = {"All",     "GLTF",  "Shader", "Material",
                                   "Texture", "Audio", "VFX",    "Scene"};

static MockFile g_mockFiles[] = {
    // GLTF
    {"Character.gltf", "Assets/Character.gltf", 1, 0, {}, 0, nullptr},
    {"Environment.gltf", "Assets/Environment.gltf", 1, 1, {}, 0, nullptr},

    // Shaders (multi-file - grouped by base name)
    {"Flame", "Assets/Shaders/Flame.*", 2, 1, {"vert", "frag"}, 2, nullptr},
    {"Water", "Assets/Shaders/Water.*", 2, 1, {"vert", "frag"}, 2, nullptr},
    {"Slash", "Assets/Shaders/Slash.*", 2, 0, {"vert", "frag"}, 2, nullptr},
    {"Plasma", "Assets/Shaders/Plasma.*", 2, 0, {"comp"}, 1, nullptr},
    {"Post",
     "Assets/Shaders/Post.*",
     2,
     2,
     {"vert", "frag"},
     2,
     "Missing .frag stage file"},

    // Materials
    {"PlayerSkin.mat", "Assets/PlayerSkin.mat", 3, 1, {}, 0, nullptr},
    {"Water_North.mat", "Assets/Water_North.mat", 3, 1, {}, 0, nullptr},

    // Textures
    {"FlameNoise.png", "Assets/FlameNoise.png", 4, 1, {}, 0, nullptr},
    {"WaterNormal.png", "Assets/WaterNormal.png", 4, 1, {}, 0, nullptr},
    {"RockDiffuse.png", "Assets/RockDiffuse.png", 4, 0, {}, 0, nullptr},

    // Audio
    {"SlashHit.ogg", "Assets/SlashHit.ogg", 5, 1, {}, 0, nullptr},
    {"AmbientWind.ogg", "Assets/AmbientWind.ogg", 5, 1, {}, 0, nullptr},

    // VFX
    {"Slash.vfx", "Assets/Slash.vfx", 6, 1, {}, 0, nullptr},
    {"Flame.vfx", "Assets/Flame.vfx", 6, 1, {}, 0, nullptr},

    // Scenes
    {"Level01.scene", "Assets/Level01.scene", 7, 1, {}, 0, nullptr},
    {"Level02.scene",
     "Assets/Level02.scene",
     7,
     2,
     {},
     0,
     "References missing VFX \"BossDeath\""},
};

static const int g_mockFileCount =
    (int)(sizeof(g_mockFiles) / sizeof(g_mockFiles[0]));

// Mock material slots for the GLTF panel
struct MockSlot {
  const char* source;
  const char* assigned;
};
static MockSlot g_mockSlots[] = {
    {"Skin", "PlayerSkin"}, {"Eyes", "PlayerEyes"}, {"Cloth", "(none)"},
    {"Hair", "PlayerHair"}, {"Default", "(none)"},
};
static int g_mockSlotCount = 5;

// ─────────────────────────────────────────────────────────────────────────────
// Geometric icons drawn with ImDrawList
// ─────────────────────────────────────────────────────────────────────────────

// Draws a small state indicator in a reserved square the size of one text line.
//   0 = empty gray ring (not imported)
//   1 = filled green dot  (imported)
//   2 = red X             (broken)
static void draw_state_icon(int state) {
  ImVec2      cursor = ImGui::GetCursorScreenPos();
  float       h      = ImGui::GetTextLineHeight();
  float       r      = h * 0.28f;
  ImVec2      c      = ImVec2(cursor.x + h * 0.5f, cursor.y + h * 0.5f);
  ImDrawList* dl     = ImGui::GetWindowDrawList();

  if (state == 1) {
    dl->AddCircleFilled(c, r, IM_COL32(128, 217, 128, 255));
  } else if (state == 2) {
    float e   = r * 0.95f;
    ImU32 col = IM_COL32(242, 102, 102, 255);
    dl->AddLine(ImVec2(c.x - e, c.y - e), ImVec2(c.x + e, c.y + e), col, 1.8f);
    dl->AddLine(ImVec2(c.x - e, c.y + e), ImVec2(c.x + e, c.y - e), col, 1.8f);
  } else {
    dl->AddCircle(c, r, IM_COL32(128, 128, 128, 200), 0, 1.5f);
  }

  ImGui::Dummy(ImVec2(h, h));
}

// Draws a small filled orange triangle with a dark outline. Used to mark
// missing assignments inside the material mapping table.
static void draw_warning_icon() {
  ImVec2      cursor = ImGui::GetCursorScreenPos();
  float       h      = ImGui::GetTextLineHeight();
  ImVec2      c      = ImVec2(cursor.x + h * 0.5f, cursor.y + h * 0.5f);
  float       s      = h * 0.32f;
  ImDrawList* dl     = ImGui::GetWindowDrawList();

  ImVec2 p1 = ImVec2(c.x, c.y - s);
  ImVec2 p2 = ImVec2(c.x - s * 1.15f, c.y + s * 0.85f);
  ImVec2 p3 = ImVec2(c.x + s * 1.15f, c.y + s * 0.85f);

  dl->AddTriangleFilled(p1, p2, p3, IM_COL32(255, 153, 51, 255));
  dl->AddTriangle(p1, p2, p3, IM_COL32(60, 40, 0, 200), 1.2f);

  ImGui::Dummy(ImVec2(h, h));
}

// ─────────────────────────────────────────────────────────────────────────────
// Small helpers
// ─────────────────────────────────────────────────────────────────────────────

// Combo that also cycles its selection on mouse wheel while hovered.
// The popup check prevents the wheel from changing the value while the
// dropdown list itself is open (in that case the wheel scrolls the list).
static bool combo_scroll(const char*        label,
                         int*               current,
                         const char* const* items,
                         int                count) {
  bool changed = ImGui::Combo(label, current, items, count);

  if (ImGui::IsItemHovered() &&
      !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
    float wheel = ImGui::GetIO().MouseWheel;
    if (wheel > 0.0f && *current > 0) {
      (*current)--;
      changed = true;
    } else if (wheel < 0.0f && *current < count - 1) {
      (*current)++;
      changed = true;
    }
  }
  return changed;
}

// A filter chip: highlighted when active, toggles on click.
// When it becomes active, it clears the other filter.
static bool filter_toggle(const char* label, bool* active, bool* other) {
  if (*active)
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.45f, 0.75f, 1.0f));
  bool clicked = ImGui::Button(label);
  if (*active)
    ImGui::PopStyleColor();
  if (clicked) {
    *active = !*active;
    if (*active && other)
      *other = false;
  }
  return clicked;
}

static bool passes_filters(const MockFile* f,
                           int             typeFilter,
                           const char*     search,
                           bool            unimportedOnly,
                           bool            brokenOnly) {
  if (typeFilter > 0 && f->type != typeFilter)
    return false;

  if (search[0] && !strstr(f->name, search))
    return false;

  if (unimportedOnly || brokenOnly) {
    bool match =
        (unimportedOnly && f->state == 0) || (brokenOnly && f->state == 2);
    if (!match)
      return false;
  }
  return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Entry point
// ─────────────────────────────────────────────────────────────────────────────

void show_import_ui(ImportUI* ui) {
  if (!ui->open)
    return;

  ImGui::SetNextWindowSize(ImVec2(960, 620), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Import Asset", &ui->open)) {
    ImGui::End();
    return;
  }

  static bool showUnimported = false;
  static bool showBroken     = false;

  // -- Toolbar -----------------------------------------------------------
  ImGui::Button("Rescan");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(200);
  ImGui::InputTextWithHint("##search", "Search...", ui->search,
                           sizeof(ui->search));
  ImGui::SameLine();
  if (ImGui::Button("Clear"))
    ui->search[0] = '\0';

  ImGui::SameLine();
  ImGui::SetNextItemWidth(130);
  combo_scroll("##typefilter", &ui->typeFilter, kTypeNames, 8);

  ImGui::SameLine();
  ImGui::TextDisabled("|");
  ImGui::SameLine();
  filter_toggle("Unimported", &showUnimported, &showBroken);
  ImGui::SameLine();
  filter_toggle("Broken", &showBroken, &showUnimported);

  int visible = 0;
  for (int i = 0; i < g_mockFileCount; ++i)
    if (passes_filters(&g_mockFiles[i], ui->typeFilter, ui->search,
                       showUnimported, showBroken))
      ++visible;

  ImGui::SameLine();
  ImGui::TextDisabled("(%d/%d)", visible, g_mockFileCount);

  ImGui::Separator();

  // -- Two-column layout -------------------------------------------------
  ImGui::BeginChild("##filelist", ImVec2(320, 0), true);
  {
    for (int i = 0; i < g_mockFileCount; ++i) {
      MockFile* f = &g_mockFiles[i];
      if (!passes_filters(f, ui->typeFilter, ui->search, showUnimported,
                          showBroken))
        continue;

      ImGui::PushID(i);

      // State icon (geometric)
      draw_state_icon(f->state);
      ImGui::SameLine(0.0f, 8.0f);

      bool selected = (ui->selected == i);
      if (ImGui::Selectable(f->name, selected))
        ui->selected = i;

      // Stage badge for multi-file assets
      if (f->stageCount > 0) {
        char buf[64] = "[";
        for (int s = 0; s < f->stageCount; ++s) {
          if (s)
            strcat(buf, ", ");
          strcat(buf, f->stages[s]);
        }
        strcat(buf, "]");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", buf);
      }

      ImGui::PopID();
    }
  }
  ImGui::EndChild();

  ImGui::SameLine();

  ImGui::BeginChild("##config", ImVec2(0, 0), true);
  {
    if (ui->selected < 0) {
      ImGui::TextDisabled("Select a file to configure");
      ImGui::EndChild();
      ImGui::End();
      return;
    }

    MockFile* f = &g_mockFiles[ui->selected];

    // -- Header --------------------------------------------------------
    ImGui::Text("%s", f->name);
    ImGui::TextDisabled("%s", f->path);

    if (f->state == 1)
      ImGui::TextDisabled("Already imported - GUID 0x0000A1B2C3D4E5F6");
    else if (f->state == 2)
      ImGui::TextColored(ImVec4(0.95f, 0.4f, 0.4f, 1.0f), "Broken");
    else
      ImGui::TextDisabled("Not imported");

    ImGui::Separator();

    // -- Broken state: show issues instead of config -------------------
    if (f->state == 2) {
      ImGui::TextColored(ImVec4(0.95f, 0.6f, 0.4f, 1.0f), "Issues");
      ImGui::Spacing();
      if (f->brokenNote)
        ImGui::BulletText("%s", f->brokenNote);

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Button("Repair...", ImVec2(120, 0));
      ImGui::SameLine();
      ImGui::Button("Cancel", ImVec2(80, 0));

      ImGui::EndChild();
      ImGui::End();
      return;
    }

    // -- Type-specific config ------------------------------------------
    if (f->type == 1) {
      // -- GLTF -------------------------------------------------------
      if (ImGui::CollapsingHeader("Import Settings",
                                  ImGuiTreeNodeFlags_DefaultOpen)) {
        static int   grouping  = 1;
        static float scale     = 1.0f;
        static int   coordSys  = 0;
        static int   lodLevels = 0;

        static const char* kGroupings[] = {"Flat", "By Mesh", "By Primitive"};
        combo_scroll("Grouping", &grouping, kGroupings, 3);
        ImGui::DragFloat("Scale", &scale, 0.01f, 0.001f, 1000.0f, "%.3f");

        static const char* kCoords[] = {"Y-up (GLTF)", "Z-up (Blender)"};
        combo_scroll("Coordinate System", &coordSys, kCoords, 2);
        ImGui::SliderInt("LOD Levels", &lodLevels, 0, 5);
      }

      if (ImGui::CollapsingHeader("Material Mappings",
                                  ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextDisabled("Map source materials to engine materials");
        ImGui::Spacing();

        ImGui::Columns(2, "##mats", false);
        ImGui::TextDisabled("Source");
        ImGui::NextColumn();
        ImGui::TextDisabled("Engine Material");
        ImGui::NextColumn();
        ImGui::Separator();

        for (int i = 0; i < g_mockSlotCount; ++i) {
          ImGui::PushID(i);
          ImGui::AlignTextToFramePadding();
          ImGui::Text("%s", g_mockSlots[i].source);
          ImGui::NextColumn();

          bool missing = (strcmp(g_mockSlots[i].assigned, "(none)") == 0);

          ImGui::SetNextItemWidth(missing ? -28.0f : -1.0f);
          ImGui::Button(g_mockSlots[i].assigned, ImVec2(-1, 0));

          if (missing) {
            ImGui::SameLine(0.0f, 4.0f);
            draw_warning_icon();
          }

          ImGui::NextColumn();
          ImGui::PopID();
        }
        ImGui::Columns(1);
      }

      if (ImGui::CollapsingHeader("Contents")) {
        ImGui::Text("Meshes:     3");
        ImGui::Text("Primitives: 12");
        ImGui::Text("Images:     4");
      }

    } else if (f->type == 2) {
      // -- Shader (multi-file) ---------------------------------------
      if (ImGui::CollapsingHeader("Stage Files",
                                  ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Columns(2, "##stages", false);
        ImGui::TextDisabled("Stage");
        ImGui::NextColumn();
        ImGui::TextDisabled("File");
        ImGui::NextColumn();
        ImGui::Separator();

        for (int s = 0; s < f->stageCount; ++s) {
          ImGui::PushID(s);
          ImGui::AlignTextToFramePadding();

          const char* kind = "Vertex";
          if (strcmp(f->stages[s], "frag") == 0)
            kind = "Fragment";
          else if (strcmp(f->stages[s], "comp") == 0)
            kind = "Compute";

          ImGui::Text("%s", kind);
          ImGui::NextColumn();

          char fileBuf[128];
          snprintf(fileBuf, sizeof(fileBuf), "Assets/Shaders/%s.%s", f->name,
                   f->stages[s]);
          ImGui::Text("%s", fileBuf);
          ImGui::SameLine();
          ImGui::Button("replace");

          ImGui::NextColumn();
          ImGui::PopID();
        }

        ImGui::Columns(1);
        ImGui::Spacing();
        ImGui::Button("+ Add Stage");
      }

      if (ImGui::CollapsingHeader("Compilation",
                                  ImGuiTreeNodeFlags_DefaultOpen)) {
        static char defines[512] = "";
        ImGui::InputTextMultiline("Defines", defines, sizeof(defines),
                                  ImVec2(-1, 80));
      }

    } else if (f->type == 4) {
      // -- Texture -----------------------------------------------------
      static int         filter = 1, wrap = 0, compression = 0;
      static bool        mipmaps    = true;
      static const char* kFilters[] = {"Nearest", "Linear", "Trilinear"};
      static const char* kWraps[]   = {"Repeat", "Clamp", "Mirror"};
      static const char* kComp[]    = {"None", "BC1", "BC3", "BC7"};
      combo_scroll("Filter", &filter, kFilters, 3);
      combo_scroll("Wrap", &wrap, kWraps, 3);
      combo_scroll("Compression", &compression, kComp, 4);
      ImGui::Checkbox("Generate Mipmaps", &mipmaps);

    } else if (f->type == 5) {
      // -- Audio -------------------------------------------------------
      if (ImGui::CollapsingHeader("Routing", ImGuiTreeNodeFlags_DefaultOpen)) {
        static int         channel     = 0;
        static const char* kChannels[] = {"Master", "SFX", "Music",
                                          "Voice",  "UI",  "Ambient"};
        combo_scroll("Channel", &channel, kChannels, 6);
        ImGui::TextDisabled("Bus this clip is routed through at runtime.");
      }

      if (ImGui::CollapsingHeader("Playback", ImGuiTreeNodeFlags_DefaultOpen)) {
        static float volume    = 1.0f;
        static float pitch     = 1.0f;
        static bool  looping   = false;
        static bool  streaming = false;

        ImGui::SliderFloat("Volume", &volume, 0.0f, 2.0f, "%.2f");
        ImGui::SliderFloat("Pitch", &pitch, 0.5f, 2.0f, "%.2f");
        ImGui::Checkbox("Loop", &looping);
        ImGui::SameLine();
        ImGui::Checkbox("Stream", &streaming);
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("Decode on the fly instead of loading into RAM. "
                            "Use for long music tracks.");
      }

      if (ImGui::CollapsingHeader("Compression")) {
        static int         quality    = 1;
        static const char* kQuality[] = {"Low", "Normal", "High"};
        static bool        forceMono  = false;

        combo_scroll("Quality", &quality, kQuality, 3);
        ImGui::Checkbox("Force Mono", &forceMono);
      }

    } else {
      ImGui::TextDisabled("No configuration required for this type");
    }

    // -- Action row ----------------------------------------------------
    ImGui::Separator();

    const char* label = f->state == 1 ? "Re-import" : "Import";
    ImGui::Button(label, ImVec2(120, 0));
    ImGui::SameLine();
    ImGui::Button("Cancel", ImVec2(80, 0));
  }
  ImGui::EndChild();

  ImGui::End();
}
