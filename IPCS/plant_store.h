// pc_app/reading_store.h
#pragma once
#pragma once

#include "plant_profile.h"

#include <stdbool.h>

typedef struct {
    PlantProfile items[64];
    int count;
    int active_idx; // -1 if none
} PlantStore;

void  plant_store_init(PlantStore* s);
bool  plant_store_load_ini(PlantStore* s, const char* path);  // merges with defaults
bool  plant_store_save_ini(const PlantStore* s, const char* path);

int   plant_store_count(const PlantStore* s);
int   plant_store_find(const PlantStore* s, const char* name); // -1 if not found
bool  plant_store_upsert(PlantStore* s, const PlantProfile* p);
bool  plant_store_remove(PlantStore* s, const char* name);

bool  plant_store_set_active(PlantStore* s, const char* name);
const PlantProfile* plant_store_active(const PlantStore* s);
const PlantProfile* plant_store_get(const PlantStore* s, int idx);

// Key-based update (for CLI). key examples: temp_min, soil_max, soil_invert ...
bool  plant_store_set_kv(PlantStore* s, const char* name, const char* key, const char* value);
