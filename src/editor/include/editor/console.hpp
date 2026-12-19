#pragma once

#include <stdarg.h>

enum ConsoleLevel {
  CONSOLE_INFO = 0,
  CONSOLE_WARN,
  CONSOLE_ERROR,
};

void console_init();
void console_shutdown();

void console_log(ConsoleLevel level, const char* fmt, ...);
void console_info(const char* fmt, ...);
void console_warn(const char* fmt, ...);
void console_error(const char* fmt, ...);

void console_clear();
void console_set_visible(bool visible);
bool console_is_visible();
void console_toggle();
void console_set_opacity(float opacity);

// Mirror stdout (printf, std::cout, puts, ...) into the console.
// POSIX only — no-op on Windows.
void console_capture_stdout();
void console_release_stdout();

void render_console();
