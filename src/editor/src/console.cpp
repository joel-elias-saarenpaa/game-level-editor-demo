#include "editor/console.hpp"

#include <imgui.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#ifndef CONSOLE_MAX_LINES
#define CONSOLE_MAX_LINES 512
#endif
#ifndef CONSOLE_MAX_LINE_LEN
#define CONSOLE_MAX_LINE_LEN 1024
#endif

struct ConsoleLine {
  char         text[CONSOLE_MAX_LINE_LEN];
  double       t; // seconds since console_init()
  ConsoleLevel level;
};

struct ConsoleState {
  ConsoleLine lines[CONSOLE_MAX_LINES];
  int         head       = 0; // next write slot
  int         count      = 0; // valid lines (<= CONSOLE_MAX_LINES)
  bool        visible    = true;
  float       opacity    = 0.85f;
  float       width_em   = 46.0f;
  float       height_em  = 15.0f;
  double      start_time = 0.0;
  std::mutex  mtx;
};

static ConsoleState g_console;

static double now_seconds() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------------------
// logging
// ---------------------------------------------------------------------------

static void push_line_locked(ConsoleLevel level, const char* text) {
  ConsoleLine& l = g_console.lines[g_console.head];

  size_t n = strlen(text);
  if (n >= CONSOLE_MAX_LINE_LEN)
    n = CONSOLE_MAX_LINE_LEN - 1;
  memcpy(l.text, text, n);
  l.text[n] = '\0';
  l.t       = now_seconds() - g_console.start_time;
  l.level   = level;

  g_console.head = (g_console.head + 1) % CONSOLE_MAX_LINES;
  if (g_console.count < CONSOLE_MAX_LINES)
    ++g_console.count;
}

static void console_vlog(ConsoleLevel level, const char* fmt, va_list args) {
  char buf[CONSOLE_MAX_LINE_LEN];
  vsnprintf(buf, sizeof(buf), fmt, args);

  std::lock_guard<std::mutex> lock(g_console.mtx);

  // Split on newlines so multi-line printf output stays readable.
  const char* p = buf;
  for (;;) {
    const char* nl = strchr(p, '\n');
    if (!nl) {
      push_line_locked(level, p);
      break;
    }
    size_t len = (size_t)(nl - p);
    char   line[CONSOLE_MAX_LINE_LEN];
    if (len >= sizeof(line))
      len = sizeof(line) - 1;
    memcpy(line, p, len);
    line[len] = '\0';
    push_line_locked(level, line);
    p = nl + 1;
    if (*p == '\0')
      break;
  }
}

void console_log(ConsoleLevel level, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  console_vlog(level, fmt, args);
  va_end(args);
}

void console_info(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  console_vlog(CONSOLE_INFO, fmt, args);
  va_end(args);
}

void console_warn(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  console_vlog(CONSOLE_WARN, fmt, args);
  va_end(args);
}

void console_error(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  console_vlog(CONSOLE_ERROR, fmt, args);
  va_end(args);
}

// ---------------------------------------------------------------------------
// lifecycle / config
// ---------------------------------------------------------------------------

void console_init() {
  g_console.start_time = now_seconds();
}

void console_shutdown() {
  console_release_stdout();
}

void console_clear() {
  std::lock_guard<std::mutex> lock(g_console.mtx);
  g_console.head  = 0;
  g_console.count = 0;
}

void console_set_visible(bool visible) {
  g_console.visible = visible;
}
bool console_is_visible() {
  return g_console.visible;
}
void console_toggle() {
  g_console.visible = !g_console.visible;
}
void console_set_opacity(float o) {
  g_console.opacity = o;
}

// ---------------------------------------------------------------------------
// stdout capture (POSIX)
// ---------------------------------------------------------------------------

#if !defined(_WIN32)
#include <unistd.h>

static int         g_saved_stdout = -1;
static int         g_pipe_read    = -1;
static int         g_pipe_write   = -1;
static bool        g_capturing    = false;
static std::thread g_reader;

static void console_reader_thread() {
  char   buf[1024];
  char   line[CONSOLE_MAX_LINE_LEN];
  size_t line_len = 0;

  for (;;) {
    const ssize_t n = read(g_pipe_read, buf, sizeof(buf));
    if (n <= 0)
      break;

    for (ssize_t i = 0; i < n; ++i) {
      const char c = buf[i];
      if (c == '\n') {
        line[line_len] = '\0';
        console_log(CONSOLE_INFO, "%s", line);
        line_len = 0;
      } else if (line_len + 1 < CONSOLE_MAX_LINE_LEN) {
        line[line_len++] = c;
      }
    }
  }
}

void console_capture_stdout() {
  if (g_capturing)
    return;

  fflush(stdout);

  int fds[2];
  if (pipe(fds) != 0)
    return;
  g_pipe_read  = fds[0];
  g_pipe_write = fds[1];

  g_saved_stdout = dup(STDOUT_FILENO);
  if (g_saved_stdout < 0)
    return;

  dup2(g_pipe_write, STDOUT_FILENO);
  setvbuf(stdout, nullptr, _IONBF, 0);

  g_reader = std::thread(console_reader_thread);
  g_reader.detach();

  g_capturing = true;
}

void console_release_stdout() {
  if (!g_capturing)
    return;

  fflush(stdout);
  dup2(g_saved_stdout, STDOUT_FILENO);
  close(g_saved_stdout);
  close(g_pipe_write);

  g_saved_stdout = -1;
  g_pipe_read    = -1;
  g_pipe_write   = -1;
  g_capturing    = false;
}

#else // _WIN32

// ---------------------------------------------------------------------------
// stdout capture (Windows)
// ---------------------------------------------------------------------------

#include <fcntl.h>
#include <io.h>

static int         g_saved_stdout = -1;
static int         g_pipe_read    = -1;
static int         g_pipe_write   = -1;
static bool        g_capturing    = false;
static std::thread g_reader;

static void console_reader_thread() {
  char   buf[1024];
  char   line[CONSOLE_MAX_LINE_LEN];
  size_t line_len = 0;

  for (;;) {
    const int n = _read(g_pipe_read, buf, (unsigned)sizeof(buf));
    if (n <= 0)
      break; // pipe write-end closed → exit

    for (int i = 0; i < n; ++i) {
      const char c = buf[i];
      if (c == '\r')
        continue; // strip CR from CRLF
      if (c == '\n') {
        line[line_len] = '\0';
        console_log(CONSOLE_INFO, "%s", line);
        line_len = 0;
      } else if (line_len + 1 < CONSOLE_MAX_LINE_LEN) {
        line[line_len++] = c;
      }
    }
  }
}

void console_capture_stdout() {
  if (g_capturing)
    return;

  // If stdout has no valid fd (GUI-subsystem app launched without a console)
  // there's nothing to redirect — bail silently.
  const int stdout_fd = _fileno(stdout);
  if (stdout_fd < 0)
    return;

  fflush(stdout);

  int fds[2];
  // _O_BINARY keeps the pipe from doing any \n ↔ \r\n translation.
  if (_pipe(fds, 8192, _O_BINARY) != 0)
    return;
  g_pipe_read  = fds[0];
  g_pipe_write = fds[1];

  g_saved_stdout = _dup(stdout_fd);
  if (g_saved_stdout < 0) {
    _close(g_pipe_read);
    _close(g_pipe_write);
    g_pipe_read = g_pipe_write = -1;
    return;
  }

  _dup2(g_pipe_write, stdout_fd);
  setvbuf(stdout, nullptr, _IONBF, 0); // unbuffered so lines flush fast

  g_reader = std::thread(console_reader_thread);
  g_reader.detach();

  g_capturing = true;
}

void console_release_stdout() {
  if (!g_capturing)
    return;

  fflush(stdout);

  const int stdout_fd = _fileno(stdout);
  if (stdout_fd >= 0 && g_saved_stdout >= 0)
    _dup2(g_saved_stdout, stdout_fd);

  // Closing the write end makes the reader thread's _read() return 0,
  // so the thread exits on its own (we detached it).
  if (g_pipe_write >= 0)
    _close(g_pipe_write);
  if (g_saved_stdout >= 0)
    _close(g_saved_stdout);

  g_saved_stdout = -1;
  g_pipe_read    = -1;
  g_pipe_write   = -1;
  g_capturing    = false;
}

#endif

// ---------------------------------------------------------------------------
// render
// ---------------------------------------------------------------------------

void render_console() {
  if (!g_console.visible || g_console.count == 0)
    return;

  ImGuiIO& io = ImGui::GetIO();

  // One "em" at the current DPI / font scale. Text is always drawn at this
  // size — it is the ImGui default, so we never apply an extra font scale.
  const float em = ImGui::GetFontSize();

  // Keep the outer margin proportional to the text so the layout still looks
  // right at any DPI or font scale. (~12px at ImGui's default 13px font.)
  const float margin = em * 0.9f;

  const float w = g_console.width_em * em;
  // Span the whole window height, leaving only the outer margin top/bottom.
  const float h = io.DisplaySize.y - margin * 2.0f;

  ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
      ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoBackground;

  // Top-left corner, offset from the edge. Pivot (0, 0) anchors the
  // window's own top-left to the given screen position.
  ImGui::SetNextWindowPos(ImVec2(margin, margin), ImGuiCond_Always,
                          ImVec2(0.0f, 0.0f));
  ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4, 2));

  ImGui::Begin("##console", nullptr, flags);

  // Force the default text size, ignoring any window font scale that might
  // be in effect, so the console text never shrinks or grows on its own.
  ImGui::SetWindowFontScale(1.0f);

  ImGui::BeginChild("##console_scroll", ImVec2(0, 0), false,
                    ImGuiWindowFlags_NoBackground |
                        ImGuiWindowFlags_NoScrollbar);

  const bool at_bottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;

  std::lock_guard<std::mutex> lock(g_console.mtx);

  const int n = g_console.count;
  for (int i = 0; i < n; ++i) {
    const int idx =
        (g_console.head - n + i + CONSOLE_MAX_LINES * 2) % CONSOLE_MAX_LINES;
    const ConsoleLine& l = g_console.lines[idx];

    // Gentle fade — oldest lines dim out, like scrolling back in a chat.
    const float age   = (float)(n - 1 - i) / (float)(n > 1 ? n - 1 : 1);
    const float alpha = 1.0f - age * 0.40f;

    ImVec4 col;
    switch (l.level) {
    case CONSOLE_WARN:
      col = ImVec4(1.00f, 0.82f, 0.45f, alpha);
      break;
    case CONSOLE_ERROR:
      col = ImVec4(1.00f, 0.50f, 0.48f, alpha);
      break;
    default:
      col = ImVec4(0.88f, 0.90f, 0.94f, alpha);
      break;
    }

    ImGui::PushStyleColor(ImGuiCol_Text,
                          ImVec4(0.50f, 0.50f, 0.58f, 0.65f * alpha));
    ImGui::Text("[%6.1fs]", l.t);
    ImGui::PopStyleColor();

    ImGui::SameLine(0, 8);

    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::TextUnformatted(l.text);
    ImGui::PopStyleColor();
  }

  if (at_bottom)
    ImGui::SetScrollHereY(1.0f);

  ImGui::EndChild();
  ImGui::End();

  ImGui::PopStyleVar(4);
}
