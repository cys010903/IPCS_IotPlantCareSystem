#ifndef ALERT_MONITOR_H
#define ALERT_MONITOR_H
#include <stdint.h>
#include "reading.h"
#include "plant_profile.h"
#include "event_log.h"

typedef enum { ST_OK=0, ST_LOW=1, ST_HIGH=2 } BoundState;

typedef struct {
    BoundState st[4];
    uint64_t   last_evt_ms[4];

    // warmup(초기 튐 방지)
    uint64_t   warmup_start_ms; // 첫 샘플 ts
    uint32_t   warmup_seen;     // 받은 샘플 수
    uint8_t    armed;           // 1이면 이벤트 발생 허용
} AlertMonitor;

typedef struct {
    float hyst_temp;
    float hyst_humi;
    int   hyst_soil;
    int   hyst_light;
    uint32_t cooldown_ms;

    // 추가: 초기 튐 무시
    uint32_t warmup_samples; // 예: 5
    uint32_t warmup_ms;      // 예: 2000 (2초). 둘 중 하나만 써도 됨
} AlertConfig;

void alertmon_init(AlertMonitor* m);

int alertmon_update(AlertMonitor* m,
                    const AlertConfig* cfg,
                    const PlantProfile* prof,
                    const Reading* r,
                    EventLog* log);
                    
void alertmon_reset(AlertMonitor* m);

#endif
