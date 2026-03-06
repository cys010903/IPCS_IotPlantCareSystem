// ui.h
#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include "reading.h"
#include "plant_profile.h"
#include "event_log.h"
#include "alert_monitor.h"

typedef struct {
    const char* dev;
    int  prof_idx;
    bool show_events;
    bool quit;
} UiState;

void ui_init(UiState* s, const char* dev, int prof_idx);
void ui_shutdown(void);

void ui_draw(const UiState* s,
             const PlantProfile* prof,
             const Reading* last, bool has_last,
             const AlertMonitor* mon,
             const EventLog* elog);

void ui_handle_key(UiState* s, char key);

#endif
