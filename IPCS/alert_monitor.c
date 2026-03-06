#include "alert_monitor.h"
#include <string.h>

static int cooldown_ok(uint64_t now, uint64_t last, uint32_t cd)
{
    if (cd == 0) return 1;
    if (last == 0) return 1;
    return (now >= last) && ((now - last) >= (uint64_t)cd);
}

static int norm10(int inv, int raw)
{
    int v = raw;
    if (v < 0) v = 0;
    if (v > 1023) v = 1023;
    return inv ? (1023 - v) : v;
}

static void push_evt(EventLog* log, const PlantProfile* p, const Reading* r,
                     Metric metric, EventKind kind)
{
    Event e;
    memset(&e, 0, sizeof(e));
    e.ts_ms   = r->ts_ms;
    e.metric  = metric;
    e.kind    = kind;

    e.temp_c   = r->temp_c;
    e.humi_pct = r->humi_pct;
    e.soil_raw = r->soil_raw;
    e.cds_raw  = r->cds_raw;

    if (metric == MET_TEMP)  { e.fmin = p->temp_c.min_v;   e.fmax = p->temp_c.max_v; }
    if (metric == MET_HUMI)  { e.fmin = p->humi_pct.min_v; e.fmax = p->humi_pct.max_v; }
    if (metric == MET_SOIL)  { e.imin = p->soil.min_v;     e.imax = p->soil.max_v; }
    if (metric == MET_LIGHT) { e.imin = p->light.min_v;    e.imax = p->light.max_v; }

    eventlog_push(log, &e);
}

void alertmon_init(AlertMonitor* m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    for (int i=0;i<4;i++) m->st[i] = ST_OK;
    m->armed = 0;
}

static int upd_f(AlertMonitor* m, const AlertConfig* cfg, const PlantProfile* p,
                 const Reading* r, EventLog* log, Metric metric,
                 float v, float minv, float maxv, float hyst)
{
    BoundState prev = m->st[metric], cur = prev;

    if (prev == ST_OK) {
        if (v < minv) cur = ST_LOW;
        else if (v > maxv) cur = ST_HIGH;
    } else if (prev == ST_LOW) {
        if (v >= (minv + hyst)) cur = ST_OK;
    } else {
        if (v <= (maxv - hyst)) cur = ST_OK;
    }

    if (cur != prev && cooldown_ok(r->ts_ms, m->last_evt_ms[metric], cfg->cooldown_ms)) {
        m->last_evt_ms[metric] = r->ts_ms;
        m->st[metric] = cur;
        push_evt(log, p, r, metric, (cur==ST_OK) ? EV_EXIT : EV_ENTER);
        return 1;
    }
    m->st[metric] = cur;
    return 0;
}

static int upd_i(AlertMonitor* m, const AlertConfig* cfg, const PlantProfile* p,
                 const Reading* r, EventLog* log, Metric metric,
                 int v, int minv, int maxv, int hyst)
{
    BoundState prev = m->st[metric], cur = prev;

    if (prev == ST_OK) {
        if (v < minv) cur = ST_LOW;
        else if (v > maxv) cur = ST_HIGH;
    } else if (prev == ST_LOW) {
        if (v >= (minv + hyst)) cur = ST_OK;
    } else {
        if (v <= (maxv - hyst)) cur = ST_OK;
    }

    if (cur != prev && cooldown_ok(r->ts_ms, m->last_evt_ms[metric], cfg->cooldown_ms)) {
        m->last_evt_ms[metric] = r->ts_ms;
        m->st[metric] = cur;
        push_evt(log, p, r, metric, (cur==ST_OK) ? EV_EXIT : EV_ENTER);
        return 1;
    }
    m->st[metric] = cur;
    return 0;
}

static int warmup_done(AlertMonitor* m, const AlertConfig* cfg, const Reading* r)
{
    if (!cfg) return 1;

    if (m->warmup_start_ms == 0) m->warmup_start_ms = r->ts_ms;
    m->warmup_seen++;

    const uint32_t need_n  = cfg->warmup_samples;
    const uint32_t need_ms = cfg->warmup_ms;

    int ok_n  = (need_n  == 0) ? 1 : (m->warmup_seen >= need_n);
    int ok_ms = (need_ms == 0) ? 1 : ((r->ts_ms - m->warmup_start_ms) >= (uint64_t)need_ms);

    return ok_n && ok_ms;
}

int alertmon_update(AlertMonitor* m,
                    const AlertConfig* cfg,
                    const PlantProfile* prof,
                    const Reading* r,
                    EventLog* log)
{
    if (!m || !cfg || !prof || !r || !log) return 0;

    // 초기 튐 구간: 상태만 OK로 유지하고 이벤트는 발생시키지 않음
    if (!m->armed) {
        if (!warmup_done(m, cfg, r)) {
            for (int i=0;i<4;i++) m->st[i] = ST_OK;
            return 0;
        }
        m->armed = 1;
    }

    int n = 0;
    n += upd_f(m, cfg, prof, r, log, MET_TEMP, r->temp_c,
               prof->temp_c.min_v, prof->temp_c.max_v, cfg->hyst_temp);
    n += upd_f(m, cfg, prof, r, log, MET_HUMI, r->humi_pct,
               prof->humi_pct.min_v, prof->humi_pct.max_v, cfg->hyst_humi);

    int soil  = norm10(prof->soil_invert, r->soil_raw);
    int light = norm10(prof->cds_invert,  r->cds_raw);

    n += upd_i(m, cfg, prof, r, log, MET_SOIL,  soil,
               prof->soil.min_v,  prof->soil.max_v,  cfg->hyst_soil);
    n += upd_i(m, cfg, prof, r, log, MET_LIGHT, light,
               prof->light.min_v, prof->light.max_v, cfg->hyst_light);
    return n;
}

// alert_monitor.c
void alertmon_reset(AlertMonitor* m)
{
    if (!m) return;
    for (int i=0;i<4;i++) {
        m->st[i] = ST_OK;
        m->last_evt_ms[i] = 0;
    }
    m->warmup_start_ms = 0;
    m->warmup_seen = 0;
    m->armed = 0; // 다음 몇 샘플/몇 ms 동안 이벤트 발생 금지(웜업 재적용)
}
