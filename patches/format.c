#include "format.h"

typedef void *(*PrintfOutput)(void *, const char *, unsigned int);
int _Printf(PrintfOutput, void *, const char *, __builtin_va_list);
typedef struct { char *buffer; unsigned int capacity, written; } TextBuffer;

static void *append_text(void *destination, const char *text, unsigned int length) {
    TextBuffer *out = destination;
    for (unsigned int i = 0; i < length; ++i) {
        if (out->written + 1 < out->capacity) out->buffer[out->written++] = text[i];
    }
    return destination;
}

int racer_format(char *buffer, unsigned int capacity, const char *format, ...) {
    TextBuffer out = {buffer, capacity, 0};
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = _Printf(append_text, &out, format, args);
    __builtin_va_end(args);
    if (capacity) buffer[out.written] = 0;
    return result;
}

void racer_plain_name(char *buffer, unsigned int capacity, const char *first, const char *last) {
    unsigned int length=0;
    const char *parts[2]={first,last};
    if(!capacity) return;
    for(int part=0;part<2;++part) {
        const char *p=parts[part];
        if(p && p[0]=='~' && p[1]=='~') p+=2;
        if(part && p && *p && length && length+1<capacity) buffer[length++]=' ';
        while(p && *p && length+1<capacity) {
            unsigned char character=(unsigned char)*p++;
            buffer[length++]=character<32 || character==127 ? ' ':character;
        }
    }
    buffer[length]=0;
}
