#include "projection_math.h"

int racer_factor_view_projection(const float m[16], float view[16], float projection[16]) {
    float horizontal = __builtin_sqrtf(m[0]*m[0] + m[4]*m[4] + m[8]*m[8]);
    float vertical = __builtin_sqrtf(m[1]*m[1] + m[5]*m[5] + m[9]*m[9]);
    float forward = -__builtin_sqrtf(m[3]*m[3] + m[7]*m[7] + m[11]*m[11]);
    if (!(horizontal > 0.000001f) || !(vertical > 0.000001f) || !(forward < -0.000001f))
        return 0;
    int row = 0;
    if (__builtin_fabsf(m[7]) > __builtin_fabsf(m[3])) row = 1;
    if (__builtin_fabsf(m[11]) > __builtin_fabsf(m[row*4 + 3])) row = 2;
    float depth = m[row*4 + 2] / (m[row*4 + 3] / forward);
    for (int i = 0; i < 16; ++i) view[i] = projection[i] = 0.0f;
    for (int i = 0; i < 4; ++i) {
        view[i*4] = m[i*4] / horizontal;
        view[i*4 + 1] = m[i*4 + 1] / vertical;
        view[i*4 + 2] = m[i*4 + 3] / forward;
        if (i < 3 && __builtin_fabsf(view[i*4 + 2]*depth - m[i*4 + 2]) >
                0.00001f * (1.0f + __builtin_fabsf(m[i*4 + 2]))) return 0;
    }
    view[15] = 1.0f;
    projection[0] = horizontal;
    projection[5] = vertical;
    projection[10] = depth;
    projection[11] = forward;
    projection[14] = m[14] - view[14]*depth;
    return 1;
}
