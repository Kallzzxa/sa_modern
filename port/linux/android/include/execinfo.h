// bionic declares backtrace() only from API 33: the port's crash report goes without one on Android
#pragma once
static inline int backtrace(void **, int) { return 0; }
static inline void backtrace_symbols_fd(void *const *, int, int) {}
static inline char **backtrace_symbols(void *const *, int) { return 0; }
