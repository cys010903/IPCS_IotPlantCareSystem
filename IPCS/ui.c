// ui.c
#include "ui.h"
#include <stdio.h>

static void ui_clear(void){
    fputs("\033[2J\033[H", stdout);
    fflush(stdout);
}
static void ui_hide_cursor(bool hide){ fputs(hide ? "\033[?25l" : "\033[?25h", stdout); }

static const char* st_str(BoundState s)
{
    switch (s) {
    case ST_OK:   return "OK";
    case ST_LOW:  return "LOW";
    case ST_HIGH: return "HIGH";
    default: return "?";
    }
}

void ui_init(UiState* s, const char* dev, int prof_idx)
{
    if (!s) return;
    s->dev = dev;
    s->prof_idx = prof_idx;
    s->show_events = true;
    s->quit = false;
    ui_hide_cursor(true);
}

void ui_shutdown(void)
{
    ui_hide_cursor(false);
}

void ui_handle_key(UiState* s, char key)
{
    if (!s) return;
    if (key == 'q') s->quit = true;
    else if (key == 'e') s->show_events = !s->show_events;
    else if (key == 'p') s->prof_idx += 1; // main에서 modulo 처리
}

void ui_draw(const UiState* s,
             const PlantProfile* prof,
             const Reading* last, bool has_last,
             const AlertMonitor* mon,
             const EventLog* elog)
{
    ui_clear();
    printf("=== Plant Monitor (Serial %s, 9600) ===\n", s->dev);
    printf("[q] quit  [p] next plant  [e] toggle events  [r] reload ini  [w] save ini  [n] new preset  [m] edit preset  [x] delete preset\n");
    printf("Plant #%d: %s\n\n", s->prof_idx, prof ? prof->name : "(none)");

    if (!has_last) {
        puts("Waiting data...");
        return;
    }

    printf("Now ts_ms=%llu\n", (unsigned long long)last->ts_ms);
    printf("TEMP  %.1f C   (%.1f..%.1f)\n", last->temp_c, prof->temp_c.min_v, prof->temp_c.max_v);
    printf("HUMI  %.1f %%   (%.1f..%.1f)\n", last->humi_pct, prof->humi_pct.min_v, prof->humi_pct.max_v);
    printf("SOIL  %d raw   (norm %d..%d)%s\n", last->soil_raw, prof->soil.min_v, prof->soil.max_v,
           prof->soil_invert ? " [invert]" : "");
    printf("LIGHT %d raw   (norm %d..%d)%s\n", last->cds_raw, prof->light.min_v, prof->light.max_v,
           prof->cds_invert ? " [invert]" : "");

    puts("\n--- Status ---");
    printf("TEMP  : %s\n", st_str(mon->st[MET_TEMP]));
    printf("HUMI  : %s\n", st_str(mon->st[MET_HUMI]));
    printf("SOIL  : %s\n", st_str(mon->st[MET_SOIL]));
    printf("LIGHT : %s\n", st_str(mon->st[MET_LIGHT]));

    printf("\nEvents saved (ring): %zu\n", elog->n);

    if (s->show_events) {
        puts("\n--- Recent Events (latest 5) ---");
        size_t k = (elog->n < 5) ? elog->n : 5;
        for (size_t i=0; i<k; i++) {
            Event e;
            if (eventlog_get_recent(elog, i, &e) == 0) {
                printf("%llu  %-5s %-5s  T=%.1f H=%.1f soil=%d cds=%d\n",
                       (unsigned long long)e.ts_ms,
                       metric_str(e.metric),
                       kind_str(e.kind),
                       e.temp_c, e.humi_pct, e.soil_raw, e.cds_raw);
            }
        }
    }
}
