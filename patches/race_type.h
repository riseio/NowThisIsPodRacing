#pragma once

enum RacerRaceType {RACER_RACE_TYPE_CIRCUIT=0};
static inline int racer_race_type_supported(unsigned int type) {
    return type==RACER_RACE_TYPE_CIRCUIT;
}
