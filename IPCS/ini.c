#include "ini.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void str_trim(char* s)
{
    if (!s) return;
    // left
    size_t i = 0;
    while (s[i] && isspace((unsigned char)s[i])) i++;
    if (i) memmove(s, s + i, strlen(s + i) + 1);
    // right
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

static void strip_comment(char* s)
{
    if (!s) return;
    for (size_t i = 0; s[i]; ++i) {
        if (s[i] == ';' || s[i] == '#') { s[i] = '\0'; return; }
    }
}

void ini_doc_init(IniDoc* doc)
{
    if (!doc) return;
    doc->items = NULL;
    doc->count = 0;
    doc->cap   = 0;
}

void ini_doc_free(IniDoc* doc)
{
    if (!doc) return;
    free(doc->items);
    ini_doc_init(doc);
}

static int ensure_cap(IniDoc* doc, size_t need)
{
    if (doc->cap >= need) return 0;
    size_t ncap = (doc->cap == 0) ? 32 : doc->cap * 2;
    while (ncap < need) ncap *= 2;
    IniKV* p = (IniKV*)realloc(doc->items, ncap * sizeof(IniKV));
    if (!p) return -1;
    doc->items = p;
    doc->cap   = ncap;
    return 0;
}

static int kv_match(const IniKV* kv, const char* section, const char* key)
{
    return (strcmp(kv->section, section) == 0) && (strcmp(kv->key, key) == 0);
}

const char* ini_get(const IniDoc* doc, const char* section, const char* key)
{
    if (!doc || !section || !key) return NULL;
    for (size_t i = 0; i < doc->count; ++i) {
        if (kv_match(&doc->items[i], section, key)) return doc->items[i].value;
    }
    return NULL;
}

int ini_set(IniDoc* doc, const char* section, const char* key, const char* value)
{
    if (!doc || !section || !key || !value) return -1;
    for (size_t i = 0; i < doc->count; ++i) {
        if (kv_match(&doc->items[i], section, key)) {
            snprintf(doc->items[i].value, sizeof(doc->items[i].value), "%s", value);
            return 0;
        }
    }
    if (ensure_cap(doc, doc->count + 1) != 0) return -1;
    IniKV* kv = &doc->items[doc->count++];
    snprintf(kv->section, sizeof(kv->section), "%s", section);
    snprintf(kv->key,     sizeof(kv->key),     "%s", key);
    snprintf(kv->value,   sizeof(kv->value),   "%s", value);
    return 0;
}

int ini_load_file(IniDoc* doc, const char* path)
{
    if (!doc || !path) return -1;

    FILE* fp = fopen(path, "r");
    if (!fp) return -1;

    char line[256];
    char cur_section[64] = "Default";

    while (fgets(line, (int)sizeof(line), fp)) {
        strip_comment(line);
        str_trim(line);
        if (!line[0]) continue;

        if (line[0] == '[') {
            char* end = strchr(line, ']');
            if (!end) continue;
            *end = '\0';
            // bounded copy
            strncpy(cur_section, line + 1, sizeof(cur_section) - 1);
            cur_section[sizeof(cur_section) - 1] = '\0';
            str_trim(cur_section);
            if (!cur_section[0]) snprintf(cur_section, sizeof(cur_section), "Default");
            continue;
        }

        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char* k = line;
        char* v = eq + 1;
        str_trim(k);
        str_trim(v);
        if (!k[0]) continue;
        if (ini_set(doc, cur_section, k, v) != 0) { fclose(fp); return -1; }
    }

    fclose(fp);
    return 0;
}

static int cmp_section_key(const void* a, const void* b)
{
    const IniKV* A = (const IniKV*)a;
    const IniKV* B = (const IniKV*)b;
    int s = strcmp(A->section, B->section);
    if (s != 0) return s;
    return strcmp(A->key, B->key);
}

int ini_save_file(const IniDoc* doc, const char* path)
{
    if (!doc || !path) return -1;

    // Make a sorted copy for stable output.
    IniKV* tmp = NULL;
    if (doc->count) {
        tmp = (IniKV*)malloc(doc->count * sizeof(IniKV));
        if (!tmp) return -1;
        memcpy(tmp, doc->items, doc->count * sizeof(IniKV));
        qsort(tmp, doc->count, sizeof(IniKV), cmp_section_key);
    }

    FILE* fp = fopen(path, "w");
    if (!fp) { free(tmp); return -1; }

    char last_section[64] = "";
    for (size_t i = 0; i < doc->count; ++i) {
        const IniKV* kv = tmp ? &tmp[i] : &doc->items[i];
        if (strcmp(last_section, kv->section) != 0) {
            if (i != 0) fputc('\n', fp);
            fprintf(fp, "[%s]\n", kv->section);
            snprintf(last_section, sizeof(last_section), "%s", kv->section);
        }
        fprintf(fp, "%s=%s\n", kv->key, kv->value);
    }

    fclose(fp);
    free(tmp);
    return 0;
}
