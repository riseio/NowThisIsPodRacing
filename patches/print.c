#include "patches.h"

typedef void *(*PrintfOutput)(void *, const char *, unsigned int);
int _Printf(PrintfOutput output, void *destination, const char *format, __builtin_va_list arguments);
void recomp_puts(const char *text, unsigned int length);

static void *write_output(void *destination, const char *text, unsigned int length) {
    (void)destination;
    recomp_puts(text, length);
    return (void *)1;
}

RECOMP_EXPORT int recomp_printf(const char *format, ...) {
    __builtin_va_list arguments;
    __builtin_va_start(arguments, format);
    int result = _Printf(write_output, (void *)0, format, arguments);
    __builtin_va_end(arguments);
    return result;
}
