#pragma once

#include <stddef.h>

typedef struct IniKV {
    char section[64];
    char key[64];
    char value[128];
} IniKV;

typedef struct IniDoc {
    IniKV*  items;
    size_t  count;
    size_t  cap;
} IniDoc;

void   ini_doc_init(IniDoc* doc);
void   ini_doc_free(IniDoc* doc);
int    ini_load_file(IniDoc* doc, const char* path);          // 0 ok
int    ini_save_file(const IniDoc* doc, const char* path);    // 0 ok

// Query helpers (returns NULL if not found)
const char* ini_get(const IniDoc* doc, const char* section, const char* key);

// Upsert (adds or overwrites)
int   ini_set(IniDoc* doc, const char* section, const char* key, const char* value);
