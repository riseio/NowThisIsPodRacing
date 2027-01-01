#include "lighting_geometry.h"
#include "fatal.h"
#include "rt64_raster_lighting.h"

void *recomp_alloc(unsigned int size);
extern unsigned char *racer_scores, *racer_hangar;
extern const void *racer_course_sky_root;
#define RACE_SCENE_SLOTS 15u
void func_80037BF8(float *, const float *, const float *);

#define I(p,o) (*(unsigned int *)((unsigned char *)(p)+(o)))
#define GEOMETRY_VERTICES 98304u
#define GEOMETRY_TRIANGLES 196608u
#define GEOMETRY_TRANSFORMS 1024u
#define GEOMETRY_HASH 262144u
#define GEOMETRY_STACK 40u
#define GEOMETRY_DISPLAY_STACK 8u

enum { GEOMETRY_IDLE, GEOMETRY_WALKING, GEOMETRY_COMPLETE, GEOMETRY_FAILED };

typedef struct {
    const unsigned char *node;
    unsigned int child;
    unsigned int transform;
    unsigned int parent;
    unsigned int flags;
} GeometryFrame;

static RT64RasterGeometryV1 header;
static RT64RasterGeometryVertex *vertices;
static unsigned int *triangles;
static RT64RasterGeometryTransform *transforms;
static float (*affine)[12];
static float (*route)[3];
static unsigned int *hash_keys, *hash_values;
static unsigned int vertex_count, triangle_count, transform_count, revision_counter;
static int state = GEOMETRY_IDLE;
static const void *current_root;
static GeometryFrame stack[GEOMETRY_STACK];
static unsigned int depth;
static const unsigned char *mesh;
static unsigned int mesh_batch, mesh_transform, mesh_parent_transform, mesh_flags;
static const void *pending_roots[RACE_SCENE_SLOTS];
static unsigned int pending_count;
static unsigned int truncated;
static const unsigned int *display, *display_return[GEOMETRY_DISPLAY_STACK];
static unsigned int display_depth, display_commands, cache[128];
static int batch_active;
static unsigned int batches_seen, lists_seen, opcode_counts[256], skipped_loads, skipped_triangles, aborted_lists;

static int native_pointer(const void *p, unsigned int size) {
    unsigned int address = (unsigned int)p;
    return !(address & 3) && address >= 0x80000400u && size <= 0x1ffffc00u && address <= 0xA0000000u - size;
}

static int pod_root(const void *node);

static void multiply(float out[12], const float a[12], const float b[12]) {
    for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col)
        out[row * 3 + col] = a[row * 3 + 2] * b[6 + col] + (b[col] * a[row * 3] + b[3 + col] * a[row * 3 + 1]);
    for (int col = 0; col < 3; ++col) out[9 + col] = b[9 + col] + (b[col] * a[9] + b[3 + col] * a[10] + b[6 + col] * a[11]);
}

static int add_transform(const float matrix[12]) {
    if (transform_count >= GEOMETRY_TRANSFORMS) return -1;
    float *linear = transforms[transform_count].linear;
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) linear[j * 3 + i] = matrix[i * 3 + j];
    for (int i = 0; i < 12; ++i) affine[transform_count][i] = matrix[i];
    return (int)transform_count++;
}

static float lowest;
int racer_lighting_geometry_floor(float *height) {
    *height = lowest;
    return state == GEOMETRY_COMPLETE && !truncated;
}

void racer_lighting_geometry_reset(void) {
    lowest = 1e30f;
    state = GEOMETRY_IDLE;
    batches_seen = lists_seen = skipped_loads = skipped_triangles = aborted_lists = 0;
    for (unsigned int i = 0; i < 256; ++i) opcode_counts[i] = 0;
    current_root = 0;
    vertex_count = triangle_count = transform_count = 0;
    depth = 0;
    mesh = 0;
    batch_active = 0;
    pending_count = 0; truncated = 0;
}

const void *racer_lighting_geometry_catalogue(void) {
    return state == GEOMETRY_COMPLETE ? &header : 0;
}

static unsigned int occlusion_quality = 3;
void racer_lighting_geometry_set_quality(unsigned int quality) {
    if (quality < 1 || quality > 4 || quality == occlusion_quality) return;
    occlusion_quality = quality;
    if (state == GEOMETRY_COMPLETE) {
        header.occlusionQuality = quality;
        if (++revision_counter == 0) revision_counter = 1;
        header.revision = revision_counter;
    }
}

static int allocate(void) {
    if (vertices) return 1;
    vertices = recomp_alloc(GEOMETRY_VERTICES * sizeof(RT64RasterGeometryVertex));
    triangles = recomp_alloc(GEOMETRY_TRIANGLES * 3 * sizeof(unsigned int));
    transforms = recomp_alloc(GEOMETRY_TRANSFORMS * sizeof(RT64RasterGeometryTransform));
    affine = recomp_alloc(GEOMETRY_TRANSFORMS * sizeof(*affine));
    route = recomp_alloc(RT64_RASTER_GEOMETRY_VIEWS * sizeof(*route));
    hash_keys = recomp_alloc(GEOMETRY_HASH * sizeof(unsigned int));
    hash_values = recomp_alloc(GEOMETRY_HASH * sizeof(unsigned int));
    if (!vertices || !triangles || !transforms || !affine || !route || !hash_keys || !hash_values)
        racer_fatal("Out of memory while preparing the course lighting geometry.");
    return 1;
}

static void begin(const void *root) {
    allocate();
    racer_lighting_geometry_reset();
    for (unsigned int i = 0; i < GEOMETRY_HASH; ++i) hash_keys[i] = 0;
    static const float identity[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    add_transform(identity);
    current_root = root;
    stack[0].node = root;
    stack[0].child = 0xFFFFFFFFu;
    stack[0].transform = 0;
    stack[0].flags = 0;
    depth = 1;
    const void *const *slots = &racer_course_sky_root;
    for (unsigned int slot = 1; slot < RACE_SCENE_SLOTS; ++slot) {
        const void *other = slots[slot];
        if (!other || other == root || !native_pointer(other, 0x4C) || pod_root(other)) continue;
        pending_roots[pending_count++] = other;
    }
    state = GEOMETRY_WALKING;
}

#define POD_NODE_SLOTS 2048u
static const void *pod_nodes[POD_NODE_SLOTS];
static unsigned int pod_node_signature, pod_nodes_built;
static unsigned int pod_node_slot(const void *node) {
    return (((unsigned int)node >> 2) * 2654435761u) >> 21;
}
static void insert_pod_node(const void *node) {
    if (!node) return;
    unsigned int slot = pod_node_slot(node);
    for (unsigned int probe = 0; probe < POD_NODE_SLOTS; ++probe, slot = (slot + 1) & (POD_NODE_SLOTS - 1)) {
        if (pod_nodes[slot] == node) return;
        if (!pod_nodes[slot]) {pod_nodes[slot] = node; return;}
    }
}
static const unsigned char *field_pod(unsigned int i) {
    const unsigned char *pod = *(const unsigned char **)(racer_scores + i * 0x88 + 0x84);
    return native_pointer(pod, 0x34C) ? pod : 0;
}
static void refresh_pod_nodes(void) {
    unsigned int count = racer_hangar ? racer_hangar[0x71] : 0;
    if (count > 12) count = 12;
    if (!racer_scores) count = 0;
    unsigned int signature = count * 2654435761u + 1;
    for (unsigned int i = 0; i < count; ++i) {
        const unsigned char *pod = field_pod(i);
        signature = signature * 31u + (unsigned int)pod;
        if (pod) signature = signature * 31u + *(const unsigned int *)(pod + 0x344);
    }
    if (pod_nodes_built && signature == pod_node_signature) return;
    for (unsigned int i = 0; i < POD_NODE_SLOTS; ++i) pod_nodes[i] = 0;
    for (unsigned int i = 0; i < count; ++i) {
        const unsigned char *pod = field_pod(i);
        if (!pod) continue;
        insert_pod_node(*(const void *const *)(pod + 0x348));
        if (native_pointer(pod, 0x1998)) insert_pod_node(*(const void *const *)(pod + 0x1994));
        const void *const *parts = *(const void *const *const *)(pod + 0x344);
        if (native_pointer(parts, 0x104)) for (unsigned int part = 0; part < 0x41; ++part) insert_pod_node(parts[part]);
    }
    pod_node_signature = signature;
    pod_nodes_built = 1;
}
static int pod_root(const void *node) {
    if (!node) return 0;
    unsigned int slot = pod_node_slot(node);
    for (unsigned int probe = 0; probe < POD_NODE_SLOTS && pod_nodes[slot]; ++probe, slot = (slot + 1) & (POD_NODE_SLOTS - 1))
        if (pod_nodes[slot] == node) return 1;
    return 0;
}

static int vertex_index(unsigned int address, unsigned int transform) {
    if (!native_pointer((const void *)address, 16)) return -1;
    const short *native = (const short *)address;
    const float *m = affine[transform];
    float x = native[0], y = native[1], z = native[2];
    float height = m[11] + (m[2] * x + m[5] * y + m[8] * z);
    if (height < lowest) lowest = height;
    unsigned int slot = ((address >> 4) * 2654435761u) & (GEOMETRY_HASH - 1);
    while (hash_keys[slot]) {
        if (hash_keys[slot] == address) {
            if (vertices[hash_values[slot]].transform == transform) return (int)hash_values[slot];
            vertices[hash_values[slot]].flags |= RT64_RASTER_GEOMETRY_DYNAMIC;
            return -1;
        }
        slot = (slot + 1) & (GEOMETRY_HASH - 1);
    }
    if (vertex_count >= GEOMETRY_VERTICES) return -2;
    RT64RasterGeometryVertex *v = &vertices[vertex_count];
    v->vertexAddress = address;
    v->transform = transform;
    for (int j = 0; j < 3; ++j) v->position[j] = m[9 + j] + (m[j] * x + m[3 + j] * y + m[6 + j] * z);
    v->flags = mesh_flags;
    hash_keys[slot] = address;
    hash_values[slot] = vertex_count;
    return (int)vertex_count++;
}

static int add_triangle(unsigned int a, unsigned int b, unsigned int c) {
    a /= 2; b /= 2; c /= 2;
    if (a >= 128 || b >= 128 || c >= 128) return 1;
    unsigned int ia = cache[a], ib = cache[b], ic = cache[c];
    if (ia == 0xFFFFFFFFu || ib == 0xFFFFFFFFu || ic == 0xFFFFFFFFu) {++skipped_triangles; return 1;}
    if (ia == ib || ib == ic || ia == ic) return 1;
    if (triangle_count >= GEOMETRY_TRIANGLES) return 0;
    triangles[triangle_count * 3 + 0] = ia;
    triangles[triangle_count * 3 + 1] = ib;
    triangles[triangle_count * 3 + 2] = ic;
    ++triangle_count;
    return 1;
}

static int load_vertices(unsigned int address, unsigned int first, unsigned int count, unsigned int transform) {
    for (unsigned int k = 0; k < count; ++k) {
        if (first + k >= 128) return 1;
        int index = vertex_index(address + k * 16, transform);
        if (index == -2) return 0;
        if (index < 0) ++skipped_loads;
        cache[first + k] = index < 0 ? 0xFFFFFFFFu : (unsigned int)index;
    }
    return 1;
}

static int begin_batch(const unsigned char *batch) {
    for (unsigned int i = 0; i < 128; ++i) cache[i] = 0xFFFFFFFFu;
    display_depth = 0;
    display_commands = 0;
    display = 0;
    if (!native_pointer(batch, 0x40)) return 1;
    ++batches_seen;
    unsigned int list = I(batch, 0x30), seam = I(batch, 0x34);
    int seam_count = *(const short *)(batch + 0x3E);
    if (seam && seam_count > 0 && seam_count <= 64 && native_pointer((const void *)seam, (unsigned int)seam_count * 16)) {
        if (!load_vertices(seam, 0, (unsigned int)seam_count, mesh_parent_transform)) return 0;
    }
    if (native_pointer((const void *)list, 8)) {
        display = (const unsigned int *)list;
        batch_active = 1;
        ++lists_seen;
    }
    return 1;
}

static unsigned int step_batch(unsigned int budget) {
    unsigned int used = 0;
    while (batch_active && used < budget) {
        if (!native_pointer(display, 8) || ++display_commands > 16384) {batch_active = 0; ++aborted_lists; break;}
        unsigned int w0 = display[0], w1 = display[1];
        display += 2;
        ++used;
        ++opcode_counts[w0 >> 24];
        switch (w0 >> 24) {
        case 0x01: {
            unsigned int count = (w0 >> 12) & 0xFF, end = (w0 >> 1) & 0x7F;
            if (count <= end && !load_vertices(w1, end - count, count, mesh_transform)) return 0xFFFFFFFFu;
            break;
        }
        case 0x05:
            if (!add_triangle((w0 >> 16) & 0xFF, (w0 >> 8) & 0xFF, w0 & 0xFF)) return 0xFFFFFFFFu;
            break;
        case 0x06:
            if (!add_triangle((w0 >> 16) & 0xFF, (w0 >> 8) & 0xFF, w0 & 0xFF) ||
                !add_triangle((w1 >> 16) & 0xFF, (w1 >> 8) & 0xFF, w1 & 0xFF)) return 0xFFFFFFFFu;
            break;
        case 0x07:
            if (!add_triangle((w0 >> 16) & 0xFF, (w0 >> 8) & 0xFF, w0 & 0xFF) ||
                !add_triangle((w1 >> 16) & 0xFF, (w1 >> 8) & 0xFF, w1 & 0xFF)) return 0xFFFFFFFFu;
            break;
        case 0xDE:
            if (!(w0 & 0x00010000u)) {
                if (display_depth >= GEOMETRY_DISPLAY_STACK) {batch_active = 0; break;}
                display_return[display_depth++] = display;
            }
            display = (const unsigned int *)w1;
            break;
        case 0xDF:
            if (display_depth) display = display_return[--display_depth];
            else batch_active = 0;
            break;
        case 0xDA:
            batch_active = 0;
            ++aborted_lists;
            break;
        default:
            break;
        }
    }
    return used;
}

static void capacity_reached(void) {
    depth = 0; pending_count = 0; mesh = 0; batch_active = 0; truncated = 1;
}

static void step_nodes(unsigned int *budget) {
    while (*budget && !batch_active && state == GEOMETRY_WALKING) {
        --*budget;
        if (mesh) {
            unsigned int count = I(mesh, 0x14);
            const unsigned int *children = (const unsigned int *)I(mesh, 0x18);
            if (mesh_batch >= count || count > 8192 || !native_pointer(children, count * 4)) {mesh = 0; continue;}
            if (!begin_batch((const unsigned char *)children[mesh_batch++])) {capacity_reached(); continue;}
            continue;
        }
        if (!depth && pending_count) {
            stack[0].node = pending_roots[--pending_count];
            stack[0].child = 0xFFFFFFFFu;
            stack[0].transform = 0;
            stack[0].parent = 0;
            stack[0].flags = RT64_RASTER_GEOMETRY_DYNAMIC;
            depth = 1;
            continue;
        }
        if (!depth) {
            header.version = RT64_RASTER_GEOMETRY_VERSION;
            header.byteSize = sizeof(header);
            if (++revision_counter == 0) revision_counter = 1;
            header.revision = revision_counter;
            header.vertexAddress = (unsigned int)vertices;
            header.vertexCount = vertex_count;
            header.triangleAddress = (unsigned int)triangles;
            header.triangleCount = triangle_count;
            header.transformAddress = (unsigned int)transforms;
            header.transformCount = transform_count;
            header.occlusionQuality = occlusion_quality;
            header.viewAddress = (unsigned int)route;
            header.viewCount = racer_lighting_route(route, RT64_RASTER_GEOMETRY_VIEWS);
            state = triangle_count ? GEOMETRY_COMPLETE : GEOMETRY_FAILED;
            return;
        }
        GeometryFrame *frame = &stack[depth - 1];
        const unsigned char *node = frame->node;
        if (frame->child == 0xFFFFFFFFu) {
            frame->child = 0;
            if (!native_pointer(node, 0x4C)) {--depth; continue;}
            unsigned int kind = I(node, 0) & 0xFFFF;
            if (kind == 0x3064) {
                mesh = node;
                mesh_batch = 0;
                mesh_transform = frame->transform;
                mesh_parent_transform = frame->parent;
                mesh_flags = frame->flags;
                --depth;
                continue;
            }
            if (kind == 0xD066 || !(kind & 0x4000)) {--depth; continue;}
            if (kind == 0xD064 || kind == 0xD065) {
                float local[12], combined[12];
                const float *data = (const float *)(node + 0x1C);
                for (int i = 0; i < 12; ++i) local[i] = data[i];
                if (kind == 0xD065 && (*(const unsigned short *)(node + 0xC) & 0x10) && native_pointer(node, 0x58))
                    func_80037BF8(local, data, (const float *)(node + 0x4C));
                multiply(combined, local, affine[frame->transform]);
                int index = add_transform(combined);
                if (index < 0) {capacity_reached(); continue;}
                frame->parent = frame->transform;
                frame->transform = (unsigned int)index;
            }
        }
        unsigned int count = I(node, 0x14);
        const unsigned int *children = (const unsigned int *)I(node, 0x18);
        if (frame->child >= count || count > 8192 || !native_pointer(children, count * 4)) {--depth; continue;}
        unsigned int child = children[frame->child++];
        if (!child) continue;
        if (depth >= GEOMETRY_STACK) continue;
        if (pod_root((const void *)child)) continue;
        unsigned int kind = I(node, 0) & 0xFFFF, index = frame->child - 1;
        int selected = kind == 0x5065 && native_pointer(node, 0x20) ? *(const int *)(node + 0x1C) : -1;
        int alternative = (kind == 0x5065 && selected >= 0 && index != (unsigned int)selected) || (kind == 0x5066 && index != 0);
        stack[depth].node = (const unsigned char *)child;
        stack[depth].child = 0xFFFFFFFFu;
        stack[depth].transform = frame->transform;
        stack[depth].parent = frame->parent;
        stack[depth].flags = frame->flags | (alternative ? RT64_RASTER_GEOMETRY_DYNAMIC : 0);
        ++depth;
    }
}

void racer_lighting_geometry_step(const void *root, unsigned int command_budget) {
    if (!root) {if (state != GEOMETRY_IDLE) racer_lighting_geometry_reset(); return;}
    refresh_pod_nodes();
    if (state == GEOMETRY_IDLE || root != current_root) begin(root);
    while (command_budget && state == GEOMETRY_WALKING) {
        if (batch_active) {
            unsigned int used = step_batch(command_budget);
            if (used == 0xFFFFFFFFu) {capacity_reached(); continue;}
            command_budget = used >= command_budget ? 0 : command_budget - used;
            continue;
        }
        step_nodes(&command_budget);
    }
}
