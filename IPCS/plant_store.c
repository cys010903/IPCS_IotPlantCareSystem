#include "plant_store.h"

#include "ini.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void safe_name(char out[64], const char* in)
{
    if (!in) { out[0] = 0; return; }
    snprintf(out, 64, "%s", in);
}

static bool parse_bool(const char* s, bool* out)
{
    if (!s || !out) return false;
    while (*s && isspace((unsigned char)*s)) s++;
    if (strcmp(s, "1") == 0 || strcasecmp(s, "true") == 0 || strcasecmp(s, "yes") == 0 || strcasecmp(s, "on") == 0) {
        *out = true; return true;
    }
    if (strcmp(s, "0") == 0 || strcasecmp(s, "false") == 0 || strcasecmp(s, "no") == 0 || strcasecmp(s, "off") == 0) {
        *out = false; return true;
    }
    return false;
}

static bool parse_int(const char* s, int* out)
{
    if (!s || !out) return false;
    char* end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return false;
    *out = (int)v;
    return true;
}

static bool parse_float(const char* s, float* out)
{
    if (!s || !out) return false;
    char* end = NULL;
    float v = strtof(s, &end);
    if (end == s) return false;
    *out = v;
    return true;
}

static void apply_kv(PlantProfile* p, const char* key, const char* val)
{
    if (!p || !key || !val) return;

    if (strcmp(key, "temp_min") == 0)  (void)parse_float(val, &p->temp_c.min_v);
    if (strcmp(key, "temp_max") == 0)  (void)parse_float(val, &p->temp_c.max_v);
    if (strcmp(key, "humi_min") == 0)  (void)parse_float(val, &p->humi_pct.min_v);
    if (strcmp(key, "humi_max") == 0)  (void)parse_float(val, &p->humi_pct.max_v);
    if (strcmp(key, "soil_min") == 0)  (void)parse_int(val, &p->soil.min_v);
    if (strcmp(key, "soil_max") == 0)  (void)parse_int(val, &p->soil.max_v);
    if (strcmp(key, "light_min") == 0) (void)parse_int(val, &p->light.min_v);
    if (strcmp(key, "light_max") == 0) (void)parse_int(val, &p->light.max_v);
    if (strcmp(key, "soil_invert") == 0) (void)parse_bool(val, &p->soil_invert);
    if (strcmp(key, "cds_invert") == 0)  (void)parse_bool(val, &p->cds_invert);
}

void plant_store_init(PlantStore* s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->active_idx = -1;

    // load hardcoded defaults first
    int n = plant_profile_default_count();
    for (int i = 0; i < n && i < (int)(sizeof(s->items)/sizeof(s->items[0])); ++i) {
        s->items[i] = *plant_profile_default_get(i);
    }
    s->count = (n < 64) ? n : 64;
    if (s->count > 0) s->active_idx = 0;
}

int plant_store_count(const PlantStore* s) { return s ? s->count : 0; }

const PlantProfile* plant_store_get(const PlantStore* s, int idx)
{
    if (!s || s->count <= 0) return NULL;
    if (idx < 0) idx = 0;
    if (idx >= s->count) idx = s->count - 1;
    return &s->items[idx];
}

int plant_store_find(const PlantStore* s, const char* name)
{
    if (!s || !name || !name[0]) return -1;
    for (int i = 0; i < s->count; ++i) {
        if (strcmp(s->items[i].name, name) == 0) return i;
    }
    return -1;
}

bool plant_store_upsert(PlantStore* s, const PlantProfile* p)
{
    if (!s || !p || !p->name[0]) return false;
    int idx = plant_store_find(s, p->name);
    if (idx >= 0) {
        s->items[idx] = *p;
        return true;
    }
    if (s->count >= 64) return false;
    s->items[s->count++] = *p;
    if (s->active_idx < 0) s->active_idx = 0;
    return true;
}

bool plant_store_remove(PlantStore* s, const char* name)
{
    if (!s || !name || !name[0]) return false;
    int idx = plant_store_find(s, name);
    if (idx < 0) return false;

    for (int i = idx; i < s->count - 1; ++i) s->items[i] = s->items[i + 1];
    s->count--;

    if (s->count <= 0) { s->active_idx = -1; return true; }
    if (s->active_idx == idx) s->active_idx = 0;
    if (s->active_idx > idx)  s->active_idx--;
    return true;
}

bool plant_store_set_active(PlantStore* s, const char* name)
{
    if (!s || !name) return false;
    int idx = plant_store_find(s, name);
    if (idx < 0) return false;
    s->active_idx = idx;
    return true;
}

const PlantProfile* plant_store_active(const PlantStore* s)
{
    if (!s) return NULL;
    if (s->active_idx < 0 || s->active_idx >= s->count) return NULL;
    return &s->items[s->active_idx];
}

static void profile_to_ini(IniDoc* doc, const PlantProfile* p)
{
    char buf[64];

    snprintf(buf, sizeof(buf), "%.2f", p->temp_c.min_v);   ini_set(doc, p->name, "temp_min", buf);
    snprintf(buf, sizeof(buf), "%.2f", p->temp_c.max_v);   ini_set(doc, p->name, "temp_max", buf);
    snprintf(buf, sizeof(buf), "%.2f", p->humi_pct.min_v); ini_set(doc, p->name, "humi_min", buf);
    snprintf(buf, sizeof(buf), "%.2f", p->humi_pct.max_v); ini_set(doc, p->name, "humi_max", buf);

    snprintf(buf, sizeof(buf), "%d", p->soil.min_v);       ini_set(doc, p->name, "soil_min", buf);
    snprintf(buf, sizeof(buf), "%d", p->soil.max_v);       ini_set(doc, p->name, "soil_max", buf);
    snprintf(buf, sizeof(buf), "%d", p->light.min_v);      ini_set(doc, p->name, "light_min", buf);
    snprintf(buf, sizeof(buf), "%d", p->light.max_v);      ini_set(doc, p->name, "light_max", buf);

    ini_set(doc, p->name, "soil_invert", p->soil_invert ? "1" : "0");
    ini_set(doc, p->name, "cds_invert",  p->cds_invert  ? "1" : "0");
}

bool plant_store_save_ini(const PlantStore* s, const char* path)
{
    if (!s || !path) return false;
    IniDoc doc; ini_doc_init(&doc);

    // Optional: save active selection
    if (s->active_idx >= 0 && s->active_idx < s->count)
        ini_set(&doc, "__meta__", "active", s->items[s->active_idx].name);

    for (int i = 0; i < s->count; ++i) profile_to_ini(&doc, &s->items[i]);
    int ok = ini_save_file(&doc, path);
    ini_doc_free(&doc);
    return ok == 0;
}

bool plant_store_load_ini(PlantStore* s, const char* path)
{
    if (!s || !path) return false;

    IniDoc doc; ini_doc_init(&doc);
    if (ini_load_file(&doc, path) != 0) { ini_doc_free(&doc); return false; }

    // Start from defaults
    plant_store_init(s);

    // Apply meta
    const char* active = ini_get(&doc, "__meta__", "active");

    // For each KV, upsert profile as we go.
    for (size_t i = 0; i < doc.count; ++i) {
        const IniKV* kv = &doc.items[i];
        if (strcmp(kv->section, "__meta__") == 0) continue;

        int idx = plant_store_find(s, kv->section);
        PlantProfile p;
        if (idx >= 0) {
            p = s->items[idx];
        } else {
            // New section: start from Default preset
            const PlantProfile* d = plant_profile_default_by_name("Default");
            p = d ? *d : (PlantProfile){0};
            safe_name(p.name, kv->section);
        }

        apply_kv(&p, kv->key, kv->value);
        (void)plant_store_upsert(s, &p);
    }

    if (active) (void)plant_store_set_active(s, active);

    ini_doc_free(&doc);
    return true;
}

bool plant_store_set_kv(PlantStore* s, const char* name, const char* key, const char* value)
{
    if (!s || !name || !key || !value) return false;

    int idx = plant_store_find(s, name);
    PlantProfile p;
    if (idx >= 0) {
        p = s->items[idx];
    } else {
        const PlantProfile* d = plant_profile_default_by_name("Default");
        p = d ? *d : (PlantProfile){0};
        safe_name(p.name, name);
    }

    const char* allowed[] = {
        "temp_min","temp_max","humi_min","humi_max",
        "soil_min","soil_max","light_min","light_max",
        "soil_invert","cds_invert",
    };
    bool ok_key = false;
    for (size_t i = 0; i < sizeof(allowed)/sizeof(allowed[0]); ++i) {
        if (strcmp(key, allowed[i]) == 0) { ok_key = true; break; }
    }
    if (!ok_key) return false;

    apply_kv(&p, key, value);
    return plant_store_upsert(s, &p);
}
