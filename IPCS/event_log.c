#include "event_log.h"
#include <stdlib.h>
#include <string.h>

static void pop_oldest(EventLog* l)
{
    if (!l || !l->head) return;

    EventNode* old = l->head;
    EventNode* nh  = old->next;

    if (nh) nh->prev = NULL;
    l->head = nh;

    if (l->tail == old) l->tail = nh; // 요소 1개였던 경우
    free(old);

    if (l->n) l->n--;
}

int eventlog_init(EventLog* l, size_t cap)
{
    if (!l) return -1;
    memset(l, 0, sizeof(*l));
    l->cap = (cap == 0) ? 512u : cap;
    return 0;
}

void eventlog_free(EventLog* l)
{
    if (!l) return;
    while (l->head) pop_oldest(l);
    memset(l, 0, sizeof(*l));
}

void eventlog_push(EventLog* l, const Event* e)
{
    if (!l || !e) return;

    // cap 초과면 oldest 제거
    if (l->cap > 0 && l->n >= l->cap) pop_oldest(l);

    EventNode* node = (EventNode*)malloc(sizeof(EventNode));
    if (!node) return;

    node->e = *e;
    node->next = NULL;
    node->prev = l->tail;

    if (!l->head) {
        l->head = l->tail = node;
    } else {
        l->tail->next = node;
        l->tail = node;
    }
    l->n++;
}

int eventlog_get_recent(const EventLog* l, size_t i, Event* out)
{
    if (!l || !out) return -1;
    if (i >= l->n) return -1;

    const EventNode* p = l->tail; // newest
    for (size_t k = 0; k < i; ++k) p = p->prev;

    *out = p->e;
    return 0;
}

const char* metric_str(Metric m)
{
    switch (m) {
    case MET_TEMP:  return "TEMP";
    case MET_HUMI:  return "HUMI";
    case MET_SOIL:  return "SOIL";
    case MET_LIGHT: return "LIGHT";
    default:        return "?";
    }
}

const char* kind_str(EventKind k)
{
    return (k == EV_ENTER) ? "ENTER" : "EXIT";
}
