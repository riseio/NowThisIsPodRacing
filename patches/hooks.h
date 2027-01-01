#pragma once

typedef struct {
    int r[32];
    float f[32];
} RacerRegisters;

enum {REG_AT=1,REG_V0,REG_V1,REG_A0,REG_A1,REG_A2,REG_A3,REG_T0,REG_T1,REG_T2,REG_T3,REG_T4,REG_T5,REG_T6,REG_T7,
    REG_S0,REG_S1,REG_S2,REG_S3,REG_S4,REG_S5,REG_S6,REG_S7,REG_T8,REG_T9,REG_SP=29,REG_S8};

#define HOOK_FLOAT(h,n) ((h)->f[(n)^1])
#define HOOK_DOUBLE(h,n) (*(double *)&(h)->f[n])
#define HOOK_STACK(h,type,offset) (*(type *)((h)->r[REG_SP]+(offset)))
