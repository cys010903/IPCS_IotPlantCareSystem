// plant_profile.h
#ifndef READING_H
#define READING_H
#include <stdint.h>

typedef struct {
    uint64_t ts_ms;
    float    temp_c;
    float    humi_pct;
    int      soil_raw;
    int      cds_raw;
} Reading;

#endif
