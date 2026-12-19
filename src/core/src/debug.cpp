#include "core/debug.hpp"

#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#if defined(_WIN32) || defined(_WIN64)
#define WIN32_LEAN_AND_MEAN // Exclude rarely-used stuff from Windows headers
// clang-format off
#include <windows.h>
#include <dbghelp.h>
// clang-format on

// Automatically link dbghelp if using MSVC
#pragma comment(lib, "dbghelp.lib")
#else
#include <execinfo.h>
#endif

// Internal helper to print the backtrace lines directly into the open report
static void print_embedded_stack_trace(void) {

  fprintf(stderr, CLR_GRAY "Stack Trace:" CLR_RESET "\n");

#if defined(_WIN32) || defined(_WIN64)
  void *stack[64];
  HANDLE process = GetCurrentProcess();

  // Initialize symbol handler
  SymInitialize(process, NULL, TRUE);

  // Skip 3 frames to hide 'print_embedded_stack_trace', 'report', and 'fail'
  WORD frames = CaptureStackBackTrace(3, 64, stack, NULL);

  SYMBOL_INFO *symbol =
      (SYMBOL_INFO *)calloc(1, sizeof(SYMBOL_INFO) + 256 * sizeof(char));
  symbol->MaxNameLen = 255;
  symbol->SizeOfStruct = sizeof(SYMBOL_INFO);

  IMAGEHLP_LINE64 line;
  line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
  DWORD displacement;

  for (WORD i = 0; i < frames; i++) {
    DWORD64 address = (DWORD64)(stack[i]);
    SymFromAddr(process, address, 0, symbol);

    // Try to get file name and line number
    if (SymGetLineFromAddr64(process, address, &displacement, &line)) {
      fprintf(stderr, "    [%d] %s (%s:%lu)\n", i, symbol->Name, line.FileName,
              line.LineNumber);
    } else {
      fprintf(stderr, "    [%d] %s (0x%I64x)\n", i, symbol->Name,
              symbol->Address);
    }
  }
  free(symbol);
#else
  // POSIX Implementation (Linux / macOS)
  void *array[64];
  int size = backtrace(array, 64);
  char **strings = backtrace_symbols(array, size);

  // Start from index 3 to skip internal assertion logging layers
  for (int i = 3; i < size; i++) {
    fprintf(stderr, "    %s\n", strings[i]);
  }
  free(strings);
#endif
}

static void write_timestamp(FILE *out) {
  time_t now = time(NULL);
  struct tm tm_buf;

#if defined(_WIN32)
  localtime_s(&tm_buf, &now);
#else
  localtime_r(&now, &tm_buf);
#endif

  // Timestamp in gray to keep focus on the error
  fprintf(out, CLR_GRAY "%04d-%02d-%02d %02d:%02d:%02d" CLR_RESET,
          tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday,
          tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
}

static void report(const char *level, const char *expr, const char *file,
                   int line, const char *func, const char *fmt, va_list args) {

  // Header with Red background/bold for maximum visibility
  fprintf(stderr, "\n" CLR_B_RED "--- %s FAILURE ---" CLR_RESET " ", level);
  write_timestamp(stderr);
  fprintf(stderr, "\n");

  if (expr) {
    fprintf(stderr, CLR_GRAY "Expression: " CLR_RESET "%s\n", expr);
  }

  fprintf(stderr, CLR_GRAY "File:       " CLR_RESET "%s\n", file);
  fprintf(stderr, CLR_GRAY "Line:       " CLR_RESET "%d\n", line);
  fprintf(stderr, CLR_GRAY "Function:   " CLR_RESET "%s\n", func);

  if (fmt && *fmt != '\0') {
    fprintf(stderr, CLR_GRAY "Message:    " CLR_B_RED); // Message in Bold Red
    vfprintf(stderr, fmt, args);
    fprintf(stderr, CLR_RESET "\n");
  }

  // Insert the trace smoothly inside the reporting boundaries
  print_embedded_stack_trace();

  fprintf(stderr, CLR_B_RED "--------------------------" CLR_RESET "\n\n");
  fflush(stderr);
}

void fail(const char *level, const char *expr, const char *file, int line,
          const char *func, const char *fmt, va_list args) {
  report(level, expr, file, line, func, fmt, args);
  BREAK();
  abort();
}

const char *_log_last_func = NULL;
const char *_log_last_file = NULL;

void assert_fail(const char *expr, const char *file, int line, const char *func,
                 const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  fail("ASSERT", expr, file, line, func, fmt, args);
  va_end(args);
}

void error_fail(const char *expr, const char *file, int line, const char *func,
                const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  fail("ERROR", expr, file, line, func, fmt, args);
  va_end(args);
}
