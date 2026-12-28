#pragma once
#if defined(__mips__)
void recomp_error(const char *message) __attribute__((noreturn));
#define racer_fatal(message) recomp_error(message)
#else
#define racer_fatal(message) __builtin_trap()
#endif
