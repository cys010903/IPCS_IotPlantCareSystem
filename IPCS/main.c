// main.c
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <termios.h>
#include <sys/select.h>
#include <time.h>

#include "reading.h"
#include "plant_profile.h"
#include "plant_store.h"
#include "ini.h"
#include "event_log.h"
#include "alert_monitor.h"
#include "ui.h"

#define MODEMDEVICE "/dev/ttyACM0"
#define BAUDRATE B9600

static int g_prompt_mode = 0; // 1이면 프롬프트 입력 중

static uint64_t epoch_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec*1000ull + (uint64_t)(ts.tv_nsec/1000000ull);
}

static int serial_open_nonblock(const char* dev)
{
    int fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;

    struct termios tio;
    if (tcgetattr(fd, &tio) != 0) { close(fd); return -1; }

    tio.c_iflag &= ~(IGNBRK|BRKINT|PARMRK|ISTRIP|INLCR|IGNCR|ICRNL|IXON);
    tio.c_oflag &= ~OPOST;
    tio.c_lflag &= ~(ECHO|ECHONL|ICANON|ISIG|IEXTEN);
    tio.c_cflag |= (CLOCAL|CREAD);
#ifdef CRTSCTS
    tio.c_cflag &= ~CRTSCTS;
#endif
    tio.c_cflag &= ~CSTOPB;
    tio.c_cflag &= ~PARENB;
    tio.c_cflag &= ~CSIZE;
    tio.c_cflag |= CS8;

    cfsetispeed(&tio, BAUDRATE);
    cfsetospeed(&tio, BAUDRATE);
    tio.c_cc[VMIN]=0; tio.c_cc[VTIME]=0;

    if (tcsetattr(fd, TCSANOW, &tio) != 0) { close(fd); return -1; }
    tcflush(fd, TCIOFLUSH);
    return fd;
}

// 파일명: YYYY-MM-DD_HHMMSS.csv
static void make_events_filename(char* out, size_t cap)
{
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);

    snprintf(out, cap, "%04d-%02d-%02d_%02d%02d%02d.csv",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);

    if (cap) out[cap - 1] = '\0';
}

// ISO: YYYY-MM-DD HH:MM:SS
static void format_now_iso(char* out, size_t cap)
{
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    int n = snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);

    if (n < 0 || (size_t)n >= cap) {
        if (cap) out[cap - 1] = '\0';
    }
}

static int serial_readline_nonblock(int fd, char* out, size_t cap)
{
    static char acc[512];
    static size_t alen = 0;

    char tmp[128];
    for (;;) {
        ssize_t r = read(fd, tmp, sizeof(tmp));
        if (r > 0) {
            for (ssize_t i=0;i<r;i++) {
                char c = tmp[i];
                if (c=='\r') continue;
                if (alen < sizeof(acc)-1) acc[alen++] = c;
                if (c=='\n') {
                    acc[alen]=0;
                    size_t n = (alen < cap-1) ? alen : (cap-1);
                    memcpy(out, acc, n);
                    out[n]=0;
                    size_t L = strlen(out);
                    if (L && out[L-1]=='\n') out[L-1]=0;
                    alen=0;
                    return 1;
                }
            }
            continue;
        }
        if (r==0) return 0;
        if (errno==EAGAIN || errno==EWOULDBLOCK) return 0;
        return -1;
    }
}

// Arduino: "temp,humi,soil,cds" 또는 "ts,temp,humi,soil,cds"
static bool parse_line(const char* line, Reading* out)
{
    if (!line || !out) return false;

    unsigned long long ts=0;
    float t=0, h=0;
    int soil=0, cds=0;

    if (sscanf(line, " %llu , %f , %f , %d , %d", &ts, &t, &h, &soil, &cds) == 5) {
        out->ts_ms = (uint64_t)ts;
        out->temp_c = t;
        out->humi_pct = h;
        out->soil_raw = soil;
        out->cds_raw  = cds;
        return true;
    }
    if (sscanf(line, " %f , %f , %d , %d", &t, &h, &soil, &cds) == 4) {
        out->ts_ms = epoch_ms();
        out->temp_c = t;
        out->humi_pct = h;
        out->soil_raw = soil;
        out->cds_raw  = cds;
        return true;
    }
    return false;
}

static void stdin_set_nonblock(bool nb)
{
    int fl = fcntl(0, F_GETFL, 0);
    if (fl < 0) return;
    if (nb) (void)fcntl(0, F_SETFL, fl | O_NONBLOCK);
    else    (void)fcntl(0, F_SETFL, fl & ~O_NONBLOCK);
}

static struct termios g_stdin_saved;
static int g_stdin_saved_ok = 0;

static void stdin_set_canonical(bool on)
{
    struct termios t;
    if (tcgetattr(0, &t) != 0) return;

    if (on) {
        if (!g_stdin_saved_ok) {
            g_stdin_saved = t;
            g_stdin_saved_ok = 1;
        }
        t.c_lflag |= (ICANON | ECHO);
        t.c_cc[VMIN]  = 1;
        t.c_cc[VTIME] = 0;
    } else {
        if (g_stdin_saved_ok) {
            t = g_stdin_saved;
        }
    }
    tcsetattr(0, TCSANOW, &t);
}

/* -------------------- NEW: 프롬프트 도움말 -------------------- */
static void print_preset_edit_keys(void)
{
    puts("Editable keys:");
    puts("  temp_min   temp_max");
    puts("  humi_min   humi_max");
    puts("  soil_min   soil_max");
    puts("  light_min  light_max");
    puts("  soil_invert (0/1)");
    puts("  cds_invert  (0/1)");
    puts("  name        (rename)");
    puts("");
}

typedef void (*PromptHelpFn)(void);

static bool prompt_line_ex(const char* msg, char* out, size_t cap, PromptHelpFn help)
{
    if (!out || cap == 0) return false;

    g_prompt_mode = 1;

    // 프롬프트 화면
    fputs("\033[2J\033[H", stdout);
    printf("=== Plant Monitor ===\n");
    printf("(prompt mode: UI paused)\n\n");
    if (help) help();
    printf("%s", msg ? msg : "");
    fflush(stdout);

    // canonical 모드 ON
    stdin_set_canonical(true);
    stdin_set_nonblock(false);

    char* p = fgets(out, (int)cap, stdin);

    // 다시 raw 모드
    stdin_set_canonical(false);
    stdin_set_nonblock(true);

    g_prompt_mode = 0;

    if (!p) return false;

    size_t L = strlen(out);
    while (L && (out[L-1]=='\n' || out[L-1]=='\r')) out[--L] = 0;

    return (L > 0);
}

static bool prompt_line(const char* msg, char* out, size_t cap)
{
    return prompt_line_ex(msg, out, cap, NULL);
}

static bool prompt_yesno(const char* msg)
{
    char buf[32];
    if (!prompt_line(msg, buf, sizeof(buf))) return false;
    return (buf[0] == 'y' || buf[0] == 'Y');
}
/* ------------------------------------------------------------ */

static void append_event_csv(FILE* fp, const Event* e)
{
    fprintf(fp, "%llu,%s,%s,%.1f,%.1f,%d,%d,%.2f,%.2f,%d,%d\n",
            (unsigned long long)e->ts_ms,
            metric_str(e->metric),
            kind_str(e->kind),
            e->temp_c, e->humi_pct, e->soil_raw, e->cds_raw,
            e->fmin, e->fmax, e->imin, e->imax);
}

static const PlantProfile* pick_profile(const PlantStore* store, int idx)
{
    int n = plant_store_count(store);
    if (n <= 0) return NULL;
    if (idx < 0) idx = 0;
    idx %= n;
    return plant_store_get(store, idx);
}

static void stdin_drain_pending(void)
{
    char tmp[64];
    for (;;) {
        ssize_t r = read(0, tmp, sizeof(tmp));
        if (r > 0) continue;
        break;
    }
}

int main(int argc, char** argv)
{
    time_t start_sec = time(NULL);
    setvbuf(stdout, NULL, _IONBF, 0);

    const char* dev      = (argc>=2) ? argv[1] : MODEMDEVICE;
    const char* ini_path = (argc>=3) ? argv[2] : "profiles.ini";

    int fd = serial_open_nonblock(dev);
    if (fd < 0) { perror(dev); return 1; }

    char evname[64];
    make_events_filename(evname, sizeof(evname));

    FILE* evfp = fopen(evname, "a");
    if (!evfp) { perror(evname); close(fd); return 1; }

    fseek(evfp, 0, SEEK_END);
    if (ftell(evfp) == 0) {
        fprintf(evfp, "ts_ms,metric,kind,tempC,humi,soil_raw,cds_raw,fmin,fmax,imin,imax\n");
        fflush(evfp);
    }

    // stdin non-block
    int fl = fcntl(0, F_GETFL, 0);
    fcntl(0, F_SETFL, fl | O_NONBLOCK);

    AlertConfig cfg = {
      .hyst_temp=0.5f, .hyst_humi=2.0f, .hyst_soil=20, .hyst_light=20,
      .cooldown_ms=3000,
      .warmup_samples=5,
      .warmup_ms=2000
    };
    AlertMonitor mon; alertmon_init(&mon);

    EventLog elog;
    if (eventlog_init(&elog, 512) != 0) {
        fprintf(stderr, "eventlog_init failed\n");
        fclose(evfp);
        close(fd);
        return 1;
    }

    // profiles.ini 로딩
    PlantStore store;
    plant_store_init(&store);
    (void)plant_store_load_ini(&store, ini_path);

    UiState ui;
    ui_init(&ui, dev, 0);

    const PlantProfile* prof = pick_profile(&store, ui.prof_idx);

    Reading last = {0};
    bool has_last = false;

    char line[256];
    uint64_t last_draw = 0;

    printf("log file: %s\n", evname);
    printf("ini file: %s\n", ini_path);

    while (!ui.quit) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        FD_SET(0, &rfds);
        int maxfd = (fd > 0) ? fd : 0;

        struct timeval tv = { .tv_sec=0, .tv_usec=50*1000 };
        int sr = select(maxfd+1, &rfds, 0, 0, &tv);
        if (sr < 0) break;

        // 키 입력
        if (FD_ISSET(0, &rfds)) {
            char c;
            if (read(0, &c, 1) == 1) {
                if (c == 'r') {
                    (void)plant_store_load_ini(&store, ini_path);
                } else if (c == 'w') {
                    (void)plant_store_save_ini(&store, ini_path);
                } else if (c == 'n') {
                    stdin_drain_pending();
                    char new_name[64];
                    const PlantProfile* cur = plant_store_get(&store, ui.prof_idx);
                    if (!cur) {
                        printf("\n(no current preset)\n");
                    } else if (!prompt_line("New preset name: ", new_name, sizeof(new_name))) {
                        printf("\n(cancel)\n");
                    } else {
                        PlantProfile copy = *cur;
                        strncpy(copy.name, new_name, sizeof(copy.name));
                        copy.name[sizeof(copy.name) - 1] = 0;

                        plant_store_upsert(&store, &copy);

                        int idx = plant_store_find(&store, copy.name);
                        if (idx >= 0) ui.prof_idx = idx;

                        printf("\n(new preset: %s)\n", copy.name);
                    }
                } else if (c == 'm') {
                    stdin_drain_pending();

                    char key[64], val[64];
                    const PlantProfile* cur = plant_store_get(&store, ui.prof_idx);
                    if (!cur) {
                        printf("\n(no current preset)\n");
                    } else if (!prompt_line_ex("Key to edit: ", key, sizeof(key), print_preset_edit_keys)) {
                        printf("\n(cancel)\n");
                    } else if (strcmp(key, "name") == 0) {
                        char new_name[64];
                        if (!prompt_line("New name: ", new_name, sizeof(new_name))) {
                            printf("\n(cancel)\n");
                        } else {
                            PlantProfile copy = *cur;
                            strncpy(copy.name, new_name, sizeof(copy.name));
                            copy.name[sizeof(copy.name) - 1] = 0;

                            plant_store_upsert(&store, &copy);

                            // 기존 이름 삭제(원치 않으면 이 줄 제거)
                            plant_store_remove(&store, cur->name);

                            int idx = plant_store_find(&store, copy.name);
                            if (idx >= 0) ui.prof_idx = idx;

                            printf("\n(renamed to: %s)\n", copy.name);
                        }
                    } else if (!prompt_line("Value: ", val, sizeof(val))) {
                        printf("\n(cancel)\n");
                    } else {
                        int ok = plant_store_set_kv(&store, cur->name, key, val);
                        if (!ok) printf("\n(invalid key/value)\n");
                        else     printf("\n(updated)\n");
                    }
                    alertmon_reset(&mon);
                } else if (c == 'x') {
                    stdin_drain_pending();
                    const PlantProfile* cur = plant_store_get(&store, ui.prof_idx);
                    if (!cur) {
                        printf("\n(no current preset)\n");
                    } else {
                        char msg[128];
                        snprintf(msg, sizeof(msg), "Delete preset '%s'? (y/N): ", cur->name);
                        if (prompt_yesno(msg)) {
                            plant_store_remove(&store, cur->name);
                            if (ui.prof_idx >= plant_store_count(&store)) ui.prof_idx = 0;
                            printf("\n(deleted)\n");
                        } else {
                            printf("\n(cancel)\n");
                        }
                    }
                } else {
                    ui_handle_key(&ui, c);
                }

                // prof 갱신
                int n = plant_store_count(&store);
                ui.prof_idx = (n > 0) ? (ui.prof_idx % n) : 0;
                prof = pick_profile(&store, ui.prof_idx);
                
            }
        }

        // 시리얼 입력
        if (FD_ISSET(fd, &rfds)) {
            int got = serial_readline_nonblock(fd, line, sizeof(line));
            if (got == 1) {
                Reading r;
                if (parse_line(line, &r)) {
                    last = r;
                    has_last = true;

                    int newev = alertmon_update(&mon, &cfg, prof, &r, &elog);
                    for (int i=0; i<newev; i++) {
                        Event e;
                        if (eventlog_get_recent(&elog, (size_t)i, &e) == 0) {
                            append_event_csv(evfp, &e);
                        }
                    }
                    if (newev > 0) fflush(evfp);
                }
            }
        }

        // 화면 갱신(200ms)
        uint64_t now = epoch_ms();
        if (!g_prompt_mode && now - last_draw >= 200) {
            last_draw = now;
            ui_draw(&ui, prof, &last, has_last, &mon, &elog);
        }
    }

    ui_shutdown();
    eventlog_free(&elog);

    time_t end_sec = time(NULL);
    long run_sec = (long)difftime(end_sec, start_sec);
    char iso[64];
    format_now_iso(iso, sizeof(iso));
    fprintf(evfp, "EXIT,,,,,,,,,,%s,run_sec=%ld\n", iso, run_sec);
    fflush(evfp);
    fclose(evfp);
    close(fd);
    return 0;
}
