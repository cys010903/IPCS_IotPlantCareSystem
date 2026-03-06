#pragma once

#include <stdbool.h>

typedef struct { float min_v, max_v; } RangeF;
typedef struct { int   min_v, max_v; } RangeI;

typedef struct {
    char  name[64];
    RangeF temp_c;     // Celsius
    RangeF humi_pct;   // %
    RangeI soil;       // raw ADC
    RangeI light;      // raw ADC
    bool soil_invert;
    bool cds_invert;
} PlantProfile;

// Hardcoded fallback preset(s)
int                 plant_profile_default_count(void);
const PlantProfile* plant_profile_default_get(int idx);
const PlantProfile* plant_profile_default_by_name(const char* name);
