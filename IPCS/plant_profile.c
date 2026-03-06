#include "plant_profile.h"

#include <string.h>

static const PlantProfile DEFAULTS[] = {
    {
        .name = "Default",
        .temp_c   = { .min_v=18.0f, .max_v=28.0f },
        .humi_pct = { .min_v=40.0f, .max_v=70.0f },
        .soil     = { .min_v=350,   .max_v=750 },
        .light    = { .min_v=200,   .max_v=800 },
        .soil_invert = false,
        .cds_invert  = false,
    },
};

int plant_profile_default_count(void)
{
    return (int)(sizeof(DEFAULTS) / sizeof(DEFAULTS[0]));
}

const PlantProfile* plant_profile_default_get(int idx)
{
    int n = plant_profile_default_count();
    if (n <= 0) return NULL;
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    return &DEFAULTS[idx];
}

const PlantProfile* plant_profile_default_by_name(const char* name)
{
    if (!name || !name[0]) return &DEFAULTS[0];
    for (int i = 0; i < plant_profile_default_count(); ++i) {
        if (strcmp(DEFAULTS[i].name, name) == 0) return &DEFAULTS[i];
    }
    return NULL;
}
