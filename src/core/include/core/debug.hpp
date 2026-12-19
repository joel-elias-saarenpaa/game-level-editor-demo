#pragma once

#include <cstdio>
#include <cstring>
#include <vadefs.h>

// Base Colors
#define CLR_RESET "\033[0m"
#define CLR_RED "\033[0;31m"
#define CLR_YEL "\033[0;33m"
#define CLR_GRN "\033[0;32m"
#define CLR_CYN "\033[0;36m"
#define CLR_MAG "\033[0;35m"
#define CLR_BLU "\033[0;34m"
#define CLR_GRAY "\033[0;90m"

// Bold Variants
#define CLR_B_RED "\033[1;31m"
#define CLR_B_YEL "\033[1;33m"
#define CLR_B_GRN "\033[1;32m"
#define CLR_B_CYN "\033[1;36m"
#define CLR_B_MAG "\033[1;35m"
#define CLR_B_GRAY "\033[1;90m"

// Status Tags
#define LOG_TAG_ERR CLR_B_RED "[ERROR] " CLR_RESET
#define LOG_TAG_WARN CLR_B_YEL "[WARN] " CLR_RESET
#define LOG_TAG_INFO CLR_BLU "[INFO] " CLR_RESET
#define LOG_TAG_DEBUG CLR_B_CYN "[DEBUG] " CLR_RESET
#define LOG_TAG_VRB CLR_GRAY "[VERBOSE] " CLR_RESET
#define LOG_TAG_OK CLR_B_GRN "[OK] " CLR_RESET

extern const char* _log_last_func;
extern const char* _log_last_file;

#define _STRINGIFY(x) #x
#define _TOSTR(x) _STRINGIFY(x)

#ifdef DEBUG
#define _LOG(fmt, ...)                                                         \
  do {                                                                         \
    if (_log_last_func == NULL || strcmp(_log_last_func, __func__) != 0 ||     \
        strcmp(_log_last_file, __FILE__) != 0) {                               \
      _log_last_func = __func__;                                               \
      _log_last_file = __FILE__;                                               \
      printf("\n" CLR_CYN "%-8s[FUNCTION] " CLR_GRAY                           \
             "[%s] [ %s ]\n" CLR_RESET,                                        \
             "" _TOSTR(__LINE__) ":", __func__, __FILE__);                     \
    }                                                                          \
    printf(CLR_GRAY "%-8s" CLR_RESET fmt "\n", "" _TOSTR(__LINE__) ":",        \
           ##__VA_ARGS__);                                                     \
  } while (0)
#else
#define _LOG(fmt, ...) ((void)0)
#endif

#define LOG_ERR(fmt, ...) _LOG(LOG_TAG_ERR " " fmt, ##__VA_ARGS__)
#define LOG_WAR(fmt, ...) _LOG(LOG_TAG_WARN " " fmt, ##__VA_ARGS__)
#define LOG_INF(fmt, ...) _LOG(LOG_TAG_INFO " " fmt, ##__VA_ARGS__)

void error_fail(const char* expr,
                const char* file,
                int         line,
                const char* func,
                const char* fmt,
                ...);

#define ERROR_FAIL(...)                                                        \
  do {                                                                         \
    error_fail(NULL, __FILE__, __LINE__, __func__, __VA_ARGS__);               \
  } while (0)

void fail(const char* level,
          const char* expr,
          const char* file,
          int         line,
          const char* func,
          const char* fmt,
          va_list     args);

#if defined(_MSC_VER)
#define BREAK() __debugbreak()
#elif defined(__clang__) || defined(__GNUC__)
#define BREAK() __builtin_trap()
#else
#define BREAK() ((void)0)
#endif

#ifdef DEBUG
void assert_fail(const char* expr,
                 const char* file,
                 int         line,
                 const char* func,
                 const char* fmt,
                 ...);

#define ASSERT(expr, fmt, ...)                                                 \
  do {                                                                         \
    if (!(expr)) {                                                             \
      assert_fail(#expr, __FILE__, __LINE__, __func__, fmt, ##__VA_ARGS__);    \
    }                                                                          \
  } while (0)
#else
#define ASSERT(expr, fmt, ...) ((void)0)
#endif
