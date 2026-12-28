#include "graphics.h"
#include "mod_api.h"

void *recomp_alloc(unsigned int size);
void recomp_free(void *pointer);
int func_80051FF4(void);

RECOMP_DECLARE_EVENT(racer_on_frame(unsigned int frame));
RECOMP_DECLARE_EVENT(racer_on_graphics_begin(unsigned int frame));
RECOMP_DECLARE_EVENT(racer_on_arena_release(unsigned int first_free));

#define EXTENSION_TYPES 128u
static unsigned int extension_sizes[EXTENSION_TYPES], extension_count;
typedef struct NodeExtension {
    struct NodeExtension *next;
    RacerNode *node;
    unsigned int type;
    unsigned int alignment;
    unsigned char bytes[];
} NodeExtension;
static NodeExtension *extensions[1024];

RACER_IMPORT unsigned int racer_get_api_version(void) { return RACER_API_VERSION; }

RACER_IMPORT void racer_get_frame_info(RacerFrameInfo *out) {
    if (!out) return;
    out->frame = racer_graphics_frame_number;
    out->width = racer_video_dimensions[0];
    out->height = racer_video_dimensions[1];
    out->players = func_80051FF4();
}

RACER_IMPORT RacerExtension racer_register_node_extension(unsigned int size) {
    if (!size || size > 1024u * 1024u || extension_count == EXTENSION_TYPES) return 0;
    extension_sizes[extension_count++] = size;
    return extension_count;
}

static NodeExtension **find_extension(RacerExtension type, RacerNode *node) {
    unsigned int bucket = (((unsigned int)node >> 3) * 16777619u ^ type) & 1023;
    NodeExtension **entry = &extensions[bucket];
    while (*entry && ((*entry)->node != node || (*entry)->type != type))
        entry = &(*entry)->next;
    return entry;
}

RACER_IMPORT void *racer_get_node_extension(RacerExtension type, RacerNode *node) {
    if (!node || !type || type > extension_count) return (void *)0;
    NodeExtension **slot = find_extension(type, node);
    if (!*slot) {
        unsigned int size = extension_sizes[type - 1];
        NodeExtension *entry = recomp_alloc(sizeof(*entry) + size);
        if (!entry) return (void *)0;
        entry->next = (void *)0;
        entry->node = node;
        entry->type = type;
        for (unsigned int i = 0; i < size; ++i) entry->bytes[i] = 0;
        *slot = entry;
    }
    return (*slot)->bytes;
}

RACER_IMPORT void racer_release_node_extension(RacerExtension type, RacerNode *node) {
    if (!node || !type || type > extension_count) return;
    NodeExtension **slot = find_extension(type, node);
    if (*slot) {
        NodeExtension *entry = *slot;
        *slot = entry->next;
        recomp_free(entry);
    }
}

void racer_retire_node_extensions(unsigned int first_free) {
    racer_on_arena_release(first_free);
    for (unsigned int i = 0; i < 1024; ++i) {
        NodeExtension **slot = &extensions[i];
        while (*slot) {
            NodeExtension *entry = *slot;
            unsigned int address = (unsigned int)entry->node;
            if (address >= first_free && address < RACER_BASE_RDRAM_END) {
                *slot = entry->next;
                recomp_free(entry);
            } else slot = &entry->next;
        }
    }
}
