#ifndef EVENT_LOG_H
#define EVENT_LOG_H

#include <stdint.h>
#include <stddef.h>

typedef enum { MET_TEMP=0, MET_HUMI=1, MET_SOIL=2, MET_LIGHT=3 } Metric;
typedef enum { EV_ENTER=0, EV_EXIT=1 } EventKind;

typedef struct {
    uint64_t ts_ms;
    Metric metric;
    EventKind kind;

    float temp_c;
    float humi_pct;
    int   soil_raw;
    int   cds_raw;

    float fmin, fmax;
    int   imin, imax;
} Event;

typedef struct EventNode {
    Event e;
    struct EventNode* next;
    struct EventNode* prev;
} EventNode;

typedef struct {
    EventNode* head; // oldest
    EventNode* tail; // newest
    size_t cap;      // max keep
    size_t n;        // current count
} EventLog;

int  eventlog_init(EventLog* l, size_t cap); // cap==0이면 512
void eventlog_free(EventLog* l);
void eventlog_push(EventLog* l, const Event* e);
int  eventlog_get_recent(const EventLog* l, size_t i, Event* out); // 0=최신

const char* metric_str(Metric m);
const char* kind_str(EventKind k);

#endif
