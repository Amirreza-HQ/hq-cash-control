#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>

#include "version.h"
#include "cash_ctrl.h"
#include "cave_find.h"
#include "repeater.h"
#include "screen_detect.h"
#include "prompts.h"
#include "ime_keypad.h"
#include "klock.h"
#include "pad_hook_cave.h"
#include "sysui_hook_cave.h"
#include "own_loader_cave.h"

int sceKernelSendNotificationRequest(int device, void *req, size_t size, int blocking);

static FILE *g_log = NULL;
static pthread_mutex_t g_log_mx = PTHREAD_MUTEX_INITIALIZER;
static int   g_lock_sock = -1;
static volatile int g_http_srv = -1;
static pid_t g_pid = -1;
static int   g_mvfg_loader = 0;
static int   g_mvfg_auto = 0;
static int   g_fgng = 0;
static uint64_t g_own_rva = 0;
static int   g_own_ready = 0;

static uint64_t cash_own_base(void) {
    return g_own_ready ? (CASH_GAME_BASE + g_own_rva) : 0ULL;
}

static uint64_t cash_ctrl_addr(void) {
    return g_own_ready ? (CASH_GAME_BASE + g_own_rva + CASH_OWN_CTRL_OFF) : 0ULL;
}

struct live_status {
    int      pid;
    int      active;
    int      screen;
    int      mvfg_loader;
    int      mvfg_auto;
    int      fgng;
    int      ime_ready;
    uint64_t own_rva;
    uint64_t calls;
    uint64_t pulses;
    char     last_reject[160];
};

static struct live_status g_stat;
static pthread_mutex_t g_stat_mx = PTHREAD_MUTEX_INITIALIZER;

static void update_status(int pid, int active, int screen, int mv_ldr, int mv_auto, int fgng,
                          int ime_ready, uint64_t own_rva, uint64_t calls, uint64_t pulses,
                          const char *reject) {
    pthread_mutex_lock(&g_stat_mx);
    g_stat.pid         = pid;
    g_stat.active      = active;
    g_stat.screen      = screen;
    g_stat.mvfg_loader = mv_ldr;
    g_stat.mvfg_auto   = mv_auto;
    g_stat.fgng        = fgng;
    g_stat.ime_ready   = ime_ready;
    g_stat.own_rva     = own_rva;
    g_stat.calls       = calls;
    g_stat.pulses      = pulses;
    if (reject)
        snprintf(g_stat.last_reject, sizeof g_stat.last_reject, "%s", reject);
    pthread_mutex_unlock(&g_stat_mx);
}

static void L(const char *fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&g_log_mx);
    if (g_log) {
        fprintf(g_log, "%ld %s\n", (long)time(NULL), msg);
        fflush(g_log);
    }
    pthread_mutex_unlock(&g_log_mx);
}

static uint64_t now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)(tv.tv_usec / 1000);
}

static void ps5_notice(const char *head, const char *second) {
    struct {
        char pad[45];
        char message[3075];
    } req;
    memset(&req, 0, sizeof req);
    snprintf(req.message, sizeof req.message, second && second[0] ? "%s\n%s" : "%s%s",
             head ? head : "", second ? second : "");
    sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}

static void log_rotate_open(void) {
    struct stat st;
    if (stat(CASH_LOG, &st) == 0 && st.st_size > 0) {
        (void)unlink(CASH_PREV_LOG);
        (void)rename(CASH_LOG, CASH_PREV_LOG);
    }
    g_log = fopen(CASH_LOG, "w");
}

static void *http_thread(void *arg) {
    (void)arg;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) return NULL;
    int yes = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family      = AF_INET;
    sa.sin_port        = htons(CASH_HTTP_PORT);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    int bound = 0;
    for (int i = 0; i < 20; i++) {
        if (bind(srv, (struct sockaddr *)&sa, sizeof sa) == 0 && listen(srv, 4) == 0) {
            bound = 1;
            break;
        }
        usleep(150000);
    }
    if (!bound) {
        close(srv);
        return NULL;
    }
    g_http_srv = srv;

    static char body[36u * 1024u];
    static char reqbuf[1024];
    for (;;) {
        if (g_http_srv < 0) break;
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) {
            usleep(100000);
            continue;
        }
        (void)recv(cli, reqbuf, sizeof reqbuf - 1, 0);

        struct live_status st;
        pthread_mutex_lock(&g_stat_mx);
        st = g_stat;
        pthread_mutex_unlock(&g_stat_mx);

        const char *sname = st.screen == SCREEN_ATM ? "ATM"
                          : st.screen == SCREEN_BUCKME ? "BuckMe"
                          : st.screen == SCREEN_STASH ? "Stash" : "idle";
        const char *rstr  = st.last_reject[0] ? st.last_reject : "none";
        int off = snprintf(body, sizeof body,
            "HTTP/1.0 200 OK\r\n"
            "Content-Type: text/plain; charset=utf-8\r\n"
            "Connection: close\r\n\r\n"
            "version=%s pid=%d own_rva=0x%llx active=%d screen=%s mvfg_ldr=%d mvfg_auto=%d fgng=%d ime=%d calls=%llu pulses=%llu reject=%s\n---\n",
            CASH_VERSION, st.pid, (unsigned long long)st.own_rva, st.active, sname,
            st.mvfg_loader, st.mvfg_auto, st.fgng, st.ime_ready,
            (unsigned long long)st.calls, (unsigned long long)st.pulses, rstr);
        if (off < 0) off = 0;

        pthread_mutex_lock(&g_log_mx);
        FILE *f = fopen(CASH_LOG, "r");
        if (f && (size_t)off < sizeof body - 1) {
            size_t avail = (sizeof body - 1) - (size_t)off;
            if (avail > 32768u) avail = 32768u;
            size_t n = fread(body + off, 1, avail, f);
            off += (int)n;
        }
        if (f) fclose(f);
        pthread_mutex_unlock(&g_log_mx);

        size_t sent = 0;
        while (sent < (size_t)off) {
            ssize_t w = send(cli, body + sent, (size_t)off - sent, 0);
            if (w <= 0) break;
            sent += (size_t)w;
        }
        close(cli);
    }
    return NULL;
}

static int acquire_single_instance(void) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family      = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port        = htons(CASH_LOCK_PORT);

    g_lock_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_lock_sock < 0) return 0;

    for (int i = 0; i < 40; i++) {
        if (bind(g_lock_sock, (struct sockaddr *)&a, sizeof a) == 0)
            return 1;
        int c = socket(AF_INET, SOCK_DGRAM, 0);
        if (c >= 0) {
            (void)sendto(c, "stop", 4, 0, (struct sockaddr *)&a, sizeof a);
            close(c);
        }
        usleep(100000);
    }
    close(g_lock_sock);
    g_lock_sock = -1;
    return 0;
}

static int poll_stop_request(void) {
    if (g_lock_sock < 0) return 0;
    char buf[32];
    ssize_t n = recvfrom(g_lock_sock, buf, sizeof buf - 1, MSG_DONTWAIT, NULL, NULL);
    if (n <= 0) return 0;
    buf[n] = 0;
    return strncmp(buf, "stop", 4) == 0;
}

static int rd(uint64_t addr, void *out, size_t len) {
    return g_pid > 0 && kx_mdbg_copyout(g_pid, (intptr_t)addr, out, len) == 0;
}

static int wr(uint64_t addr, const void *in, size_t len) {
    return g_pid > 0 && (kx_mdbg_copyin(g_pid, in, (intptr_t)addr, len) == 0 ||
                         kx_proc_copyin(g_pid, in, (intptr_t)addr, len) == 0);
}

static int wr_prot(uint64_t addr, const void *in, size_t len) {
    uint64_t start = addr & ~0x3FFFULL;
    uint64_t end   = (addr + len + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kx_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0) cur = PROT_READ | PROT_EXEC;
    if (!(cur & PROT_WRITE)) {
        int rc = kx_mprotect(g_pid, (intptr_t)start, end - start, cur | PROT_WRITE);
        if (rc != 0) {
            L("mem: page 0x%llx mprotect failed (cur=%x, rc=%d)", (unsigned long long)start, cur, rc);
            return 0;
        }
    }
    int ok = wr(addr, in, len);
    if (!(cur & PROT_WRITE))
        (void)kx_mprotect(g_pid, (intptr_t)start, end - start, cur);
    return ok;
}

static pid_t find_game_pid(int *mvfg_loader_out, int *mvfg_auto_out, int *fgng_out) {
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC };
    size_t size = 0;
    if (mvfg_loader_out) *mvfg_loader_out = 0;
    if (mvfg_auto_out)   *mvfg_auto_out   = 0;
    if (fgng_out)        *fgng_out        = 0;
    if (sysctl(mib, 3, NULL, &size, NULL, 0) != 0 || size == 0) return -1;
    size += size / 4;
    unsigned char *buf = malloc(size);
    if (!buf) return -1;
    pid_t pid = -1;
    if (sysctl(mib, 3, buf, &size, NULL, 0) == 0) {
        size_t stride = (size_t)((const struct kinfo_proc *)buf)->ki_structsize;
        for (size_t at = 0; stride && at + stride <= size; at += stride) {
            const struct kinfo_proc *p = (const struct kinfo_proc *)(buf + at);
            if (pid < 0 && strncmp(p->ki_comm, "eboot.bin", COMMLEN) == 0)
                pid = p->ki_pid;
            if (mvfg_auto_out && strstr(p->ki_comm, "auto-ps5-mvfg") != NULL)
                *mvfg_auto_out = 1;
            else if (mvfg_loader_out && strstr(p->ki_comm, "ps5-mvfg") != NULL)
                *mvfg_loader_out = 1;
            if (fgng_out && (strstr(p->ki_comm, "fg-ng") != NULL || strstr(p->ki_comm, "ps5-fg") != NULL))
                *fgng_out = 1;
        }
    }
    free(buf);
    return pid;
}

static int fgng_status_settled(time_t attach_sec) {
    struct stat st;
    if (stat("/data/ps5-fg-ng/status.txt", &st) != 0)
        return 0;
    if (attach_sec > 0 && st.st_mtime < attach_sec - 2)
        return 0;
    FILE *f = fopen("/data/ps5-fg-ng/status.txt", "r");
    if (!f) return 0;
    char buf[8192];
    int has_running = 0, has_pad = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof buf - 1, f)) > 0) {
        buf[n] = 0;
        if (strstr(buf, "state=running") != NULL) has_running = 1;
        if (strstr(buf, "game_pad=") != NULL)     has_pad = 1;
        if (has_running && has_pad) break;
    }
    fclose(f);
    return has_running && has_pad;
}

static int load_or_create_cfg(struct cash_cfg *cfg, time_t *seen_mtime, int force_log) {
    struct stat st;
    if (stat(CASH_CONF, &st) != 0) {
        cash_cfg_defaults(cfg);
        char text[1024];
        int n = cash_cfg_format(text, sizeof text, cfg);
        FILE *f = fopen(CASH_CONF, "w");
        if (f && n > 0) {
            fwrite(text, 1, (size_t)n, f);
            fclose(f);
            chmod(CASH_CONF, 0666);
        } else if (f) {
            fclose(f);
        }
        *seen_mtime = (stat(CASH_CONF, &st) == 0) ? st.st_mtime : 0;
        L("cfg: created default %s", CASH_CONF);
        return 1;
    }

    if (!force_log && st.st_mtime == *seen_mtime) return 0;
    *seen_mtime = st.st_mtime;

    char buf[2048];
    memset(buf, 0, sizeof buf);
    FILE *f = fopen(CASH_CONF, "r");
    if (f) {
        size_t r = fread(buf, 1, sizeof buf - 1, f);
        buf[r] = 0;
        fclose(f);
    }
    cash_cfg_parse(cfg, buf);
    L("cfg: atm=%d/%d/%d buckme=%d/%d/%d hold=%dms repeat=%dms lstick=%d prompts=%d keypad=%d",
      (int)cfg->atm_fine, (int)cfg->atm_med, (int)cfg->atm_large,
      (int)cfg->buckme_fine, (int)cfg->buckme_med, (int)cfg->buckme_large,
      (int)cfg->hold_delay_ms, (int)cfg->repeat_ms, (int)cfg->lock_lstick,
      (int)cfg->show_prompts, (int)cfg->enable_keypad);
    return 1;
}

struct prompt_slot {
    uint64_t    obj_addr;
    uint64_t    buf_rva;
    size_t      buf_cap;
    const char *expect_prefix;
    const char *vanilla_text;
    uint64_t    orig_str;
    int         ready;
    int         patched;
};

enum {
    PSLOT_ATM_W = 0,
    PSLOT_ATM_D,
    PSLOT_STASH_MIN_W,
    PSLOT_STASH_MIN_G,
    PSLOT_BM_K,
    PSLOT_BM_M,
    PSLOT_BM_DM,
    PSLOT_BM_ALL,
    PSLOT_ADJ_1,
    PSLOT_ADJ_2,
    PSLOT_COUNT
};

struct prompt_mgr {
    struct prompt_slot    slots[PSLOT_COUNT];
    int                   bank_ok;
    enum cash_screen_kind adj_kind;
    int                   adj_show_type;
    int                   stash_active;
    int                   stash_show_type;
};

static void prompt_write_slot(struct prompt_slot *s, const char *text) {
    if (!s->ready || !text || !text[0]) return;
    size_t n = strlen(text);
    if (n >= s->buf_cap) n = s->buf_cap - 1;
    char tmp[CASH_PROMPT_CAP];
    if (n >= sizeof tmp) n = sizeof tmp - 1;
    memcpy(tmp, text, n);
    tmp[n] = 0;
    uint64_t dst = CASH_GAME_BASE + s->buf_rva;
    if (wr(dst, tmp, n + 1) && wr(s->obj_addr + 8ULL, &dst, 8))
        s->patched = 1;
}

static void prompt_restore_slot(struct prompt_slot *s) {
    if (!s->ready || !s->patched) return;
    if (s->orig_str != 0) {
        if (wr(s->obj_addr + 8ULL, &s->orig_str, 8))
            s->patched = 0;
    } else if (s->vanilla_text != NULL) {
        size_t n = strlen(s->vanilla_text);
        uint64_t dst = CASH_GAME_BASE + s->buf_rva;
        if (n < s->buf_cap && wr(dst, s->vanilla_text, n + 1) && wr(s->obj_addr + 8ULL, &dst, 8))
            s->patched = 0;
    }
}

static void prompts_init(struct prompt_mgr *pm) {
    memset(pm, 0, sizeof *pm);
    pm->adj_kind = SCREEN_NONE;
    uint64_t base_rva = g_own_rva;
    pm->slots[PSLOT_ATM_W]       = (struct prompt_slot){ GXT_OBJ_ATM_WITHDRAW, base_rva + CASH_OWN_PROMPT_ATM_W_OFF,       CASH_PROMPT_ATM_CAP,   "Choose how much",  NULL,                  0, 0, 0 };
    pm->slots[PSLOT_ATM_D]       = (struct prompt_slot){ GXT_OBJ_ATM_DEPOSIT,  base_rva + CASH_OWN_PROMPT_ATM_D_OFF,       CASH_PROMPT_ATM_CAP,   "Choose how much",  NULL,                  0, 0, 0 };
    pm->slots[PSLOT_STASH_MIN_W] = (struct prompt_slot){ GXT_OBJ_STASH_MIN_W,  base_rva + CASH_OWN_PROMPT_STASH_MIN_W_OFF, CASH_PROMPT_STASH_CAP, "~COLOR_WHITE~Min", "~COLOR_WHITE~Min~s~", 0, 0, 0 };
    pm->slots[PSLOT_STASH_MIN_G] = (struct prompt_slot){ GXT_OBJ_STASH_MIN_G,  base_rva + CASH_OWN_PROMPT_STASH_MIN_G_OFF, CASH_PROMPT_STASH_CAP, "~COLOR_GREY~Min",  "~COLOR_GREY~Min~s~",  0, 0, 0 };
    pm->slots[PSLOT_BM_K]        = (struct prompt_slot){ GXT_OBJ_BM_GOAL_K,    base_rva + CASH_OWN_PROMPT_BM_K_OFF,        CASH_PROMPT_BM_CAP,  "Goal ",            NULL,                  0, 0, 0 };
    pm->slots[PSLOT_BM_M]        = (struct prompt_slot){ GXT_OBJ_BM_GOAL_M,    base_rva + CASH_OWN_PROMPT_BM_M_OFF,        CASH_PROMPT_BM_CAP,  "Goal ",            NULL,                  0, 0, 0 };
    pm->slots[PSLOT_BM_DM]       = (struct prompt_slot){ GXT_OBJ_BM_GOAL_DM,   base_rva + CASH_OWN_PROMPT_BM_DM_OFF,       CASH_PROMPT_BM_CAP,  "Goal ",            NULL,                  0, 0, 0 };
    pm->slots[PSLOT_BM_ALL]      = (struct prompt_slot){ GXT_OBJ_BM_GOAL_ALL,  base_rva + CASH_OWN_PROMPT_BM_ALL_OFF,      CASH_PROMPT_BM_CAP,  "All goals",        NULL,                  0, 0, 0 };
    pm->slots[PSLOT_ADJ_1]       = (struct prompt_slot){ GXT_OBJ_ADJUST_1,     base_rva + CASH_OWN_PROMPT_ADJ_OFF,         CASH_PROMPT_ADJ_CAP, "Adjust",           "Adjust",              0, 0, 0 };
    pm->slots[PSLOT_ADJ_2]       = (struct prompt_slot){ GXT_OBJ_ADJUST_2,     base_rva + CASH_OWN_PROMPT_ADJ_OFF,         CASH_PROMPT_ADJ_CAP, "Adjust",           "Adjust",              0, 0, 0 };

    uint64_t vt = 0;
    if (!rd(GXT_BANK_BASE, &vt, 8) || vt != GXT_BANK_VTABLE) {
        L("prompts: gxt bank not found (vt=0x%llx); prompts disabled", (unsigned long long)vt);
        return;
    }
    pm->bank_ok = 1;

    uint64_t own_p_lo = cash_own_base() + CASH_OWN_PROMPT_BM_K_OFF;
    uint64_t own_p_hi = cash_own_base() + CASH_OWN_PROMPT_END_OFF;
    int atm_ok = 0, stash_ok = 0, bm_ok = 0, adj_ok = 0;
    for (int i = 0; i < PSLOT_COUNT; i++) {
        struct prompt_slot *s = &pm->slots[i];
        uint64_t pair[2] = { 0, 0 };
        if (!rd(s->obj_addr, pair, sizeof pair) || pair[0] != GXT_TXT_CLASS || pair[1] == 0)
            continue;
        int in_own    = (g_own_ready && pair[1] >= own_p_lo && pair[1] < own_p_hi);
        int in_legacy = (pair[1] >= CASH_GAME_BASE + 0xE7C5880ULL && pair[1] < CASH_GAME_BASE + 0xE7C6000ULL);
        if (in_own || in_legacy) {
            /* Left pointing to our own-block or legacy buffer from a prior session: keep ready, leave orig_str=0. */
            s->ready    = 1;
            s->patched  = 1;
            s->orig_str = 0;
        } else {
            char cur[48];
            memset(cur, 0, sizeof cur);
            size_t plen = strlen(s->expect_prefix);
            if (!rd(pair[1], cur, sizeof cur - 1) || strncmp(cur, s->expect_prefix, plen) != 0)
                continue;
            s->orig_str = pair[1];
            s->ready    = 1;
            s->patched  = 0;
        }
        if (i <= PSLOT_ATM_D) atm_ok++;
        else if (i <= PSLOT_STASH_MIN_G) stash_ok++;
        else if (i <= PSLOT_BM_ALL) bm_ok++;
        else adj_ok++;
    }
    L("prompts: ready (atm=%d/2 stash=%d/2 buckme=%d/4 adjust=%d/2)", atm_ok, stash_ok, bm_ok, adj_ok);
}

static void prompts_set_stash(struct prompt_mgr *pm, int active, const struct cash_cfg *cfg, int show_type) {
    if (!pm->bank_ok) return;
    if (!cfg || !cfg->show_prompts) active = 0;
    active = active ? 1 : 0;
    show_type = show_type ? 1 : 0;
    if (active == pm->stash_active && (!active || show_type == pm->stash_show_type)) return;

    if (!active) {
        prompt_restore_slot(&pm->slots[PSLOT_STASH_MIN_W]);
        prompt_restore_slot(&pm->slots[PSLOT_STASH_MIN_G]);
        pm->stash_active = 0;
        pm->stash_show_type = 0;
        return;
    }

    char buf[CASH_PROMPT_STASH_CAP];
    if (cash_prompt_stash_min_ex(buf, sizeof buf, 0, cfg, show_type) > 0)
        prompt_write_slot(&pm->slots[PSLOT_STASH_MIN_W], buf);
    if (cash_prompt_stash_min_ex(buf, sizeof buf, 1, cfg, show_type) > 0)
        prompt_write_slot(&pm->slots[PSLOT_STASH_MIN_G], buf);
    pm->stash_active = 1;
    pm->stash_show_type = show_type;
}

static void prompts_apply_static(struct prompt_mgr *pm, const struct cash_cfg *cfg, int show_type) {
    if (!pm->bank_ok) return;
    if (!cfg->show_prompts) {
        for (int i = 0; i < PSLOT_COUNT; i++)
            prompt_restore_slot(&pm->slots[i]);
        pm->adj_kind = SCREEN_NONE;
        pm->adj_show_type = 0;
        pm->stash_active = 0;
        return;
    }
    char buf[CASH_PROMPT_CAP];
    if (cash_prompt_atm_subtitle_ex(buf, sizeof buf, 0, cfg, show_type) > 0)
        prompt_write_slot(&pm->slots[PSLOT_ATM_W], buf);
    if (cash_prompt_atm_subtitle_ex(buf, sizeof buf, 1, cfg, show_type) > 0)
        prompt_write_slot(&pm->slots[PSLOT_ATM_D], buf);
    prompt_restore_slot(&pm->slots[PSLOT_STASH_MIN_W]);
    prompt_restore_slot(&pm->slots[PSLOT_STASH_MIN_G]);
    pm->stash_active = 0;
    pm->stash_show_type = 0;
    if (cash_prompt_buckme_goal(buf, sizeof buf, "Goal ~1$~K", cfg) > 0)
        prompt_write_slot(&pm->slots[PSLOT_BM_K], buf);
    if (cash_prompt_buckme_goal(buf, sizeof buf, "Goal ~1$~M", cfg) > 0)
        prompt_write_slot(&pm->slots[PSLOT_BM_M], buf);
    if (cash_prompt_buckme_goal(buf, sizeof buf, "Goal ~1$~.~2~M", cfg) > 0)
        prompt_write_slot(&pm->slots[PSLOT_BM_DM], buf);
    if (cash_prompt_buckme_goal(buf, sizeof buf, "All goals reached!", cfg) > 0)
        prompt_write_slot(&pm->slots[PSLOT_BM_ALL], buf);
    pm->adj_kind = SCREEN_NONE;
    pm->adj_show_type = 0;
}

static void prompts_set_adjust(struct prompt_mgr *pm, enum cash_screen_kind kind,
                               const struct cash_cfg *cfg, int show_type) {
    if (!pm->bank_ok) return;
    if (kind != SCREEN_ATM && kind != SCREEN_BUCKME)
        kind = SCREEN_NONE;
    if (!cfg->show_prompts)
        kind = SCREEN_NONE;
    if (kind != SCREEN_ATM)
        show_type = 0;
    if (kind == pm->adj_kind && show_type == pm->adj_show_type)
        return;

    if (kind == SCREEN_NONE) {
        prompt_restore_slot(&pm->slots[PSLOT_ADJ_1]);
        prompt_restore_slot(&pm->slots[PSLOT_ADJ_2]);
        pm->adj_kind = SCREEN_NONE;
        pm->adj_show_type = 0;
        return;
    }

    char buf[CASH_PROMPT_ADJ_CAP];
    if (cash_prompt_adjust_ex(buf, sizeof buf, kind, cfg, show_type) <= 0) return;

    uint64_t dst = cash_own_base() + CASH_OWN_PROMPT_ADJ_OFF;
    if (!wr(dst, buf, strlen(buf) + 1)) return;
    for (int i = PSLOT_ADJ_1; i <= PSLOT_ADJ_2; i++) {
        struct prompt_slot *s = &pm->slots[i];
        if (s->ready && wr(s->obj_addr + 8ULL, &dst, 8))
            s->patched = 1;
    }
    pm->adj_kind = kind;
    pm->adj_show_type = show_type;
}

static void prompts_restore_all(struct prompt_mgr *pm) {
    if (!pm->bank_ok) return;
    for (int i = 0; i < PSLOT_COUNT; i++)
        prompt_restore_slot(&pm->slots[i]);
    pm->adj_kind = SCREEN_NONE;
    pm->adj_show_type = 0;
    pm->stash_active = 0;
    pm->stash_show_type = 0;
}

static void set_ctrl_active(int active, uint32_t mask_buttons, uint8_t mask_lstick) {
    uint64_t ca = cash_ctrl_addr();
    if (!ca) return;
    struct cash_ctrl c;
    if (!rd(ca, &c, sizeof c) || c.magic != CASH_MAGIC)
        return;
    c.active         = active ? 1u : 0u;
    c.mask_buttons   = mask_buttons ? mask_buttons : BTN_MASK_DEFAULT;
    c.mask_lstick    = mask_lstick ? 1u : 0u;
    c.raw_buttons    = 0u;
    c.raw_l2         = 0u;
    c.raw_r2         = 0u;
    c.primary_handle = -1;
    c.pulse_left     = 0u;
    c.pulse_ack      = c.pulse_req;
    c.rpc_state      = CASH_RPC_IDLE;
    c.clear_sysui    = 0u;
    (void)wr(ca, &c, sizeof c);
}

static void set_ctrl_clear_sysui(uint32_t v) {
    uint64_t ca = cash_ctrl_addr();
    if (!ca) return;
    (void)wr(ca + offsetof(struct cash_ctrl, clear_sysui), &v, 4);
}

static void set_ctrl_mask(uint32_t mask_buttons, uint8_t mask_lstick) {
    uint64_t ca = cash_ctrl_addr();
    if (!ca) return;
    uint32_t m = mask_buttons ? mask_buttons : BTN_MASK_DEFAULT;
    uint8_t  l = mask_lstick ? 1u : 0u;
    (void)wr(ca + offsetof(struct cash_ctrl, mask_buttons), &m, 4);
    (void)wr(ca + offsetof(struct cash_ctrl, mask_lstick), &l, 1);
}

static void set_ctrl_pulse_reads(uint32_t reads) {
    uint64_t ca = cash_ctrl_addr();
    if (!ca) return;
    if (reads < 1u) reads = 1u;
    (void)wr(ca + offsetof(struct cash_ctrl, pulse_reads), &reads, 4);
}

static uint32_t active_mask_for_screen(enum cash_screen_kind kind, int keypad_on) {
    if (kind == SCREEN_STASH)
        return keypad_on ? BTN_MASK_STASH_KEYPAD : BTN_MASK_STASH;
    if (kind == SCREEN_ATM)
        return keypad_on ? BTN_MASK_ATM : BTN_MASK_DEFAULT;
    return BTN_MASK_DEFAULT;
}

struct ime_ctx {
    uint64_t remote_mem;
    int32_t  user_id;
    int      has_user;
    uint64_t fn_init;
    uint64_t fn_get_status;
    uint64_t fn_get_result;
    uint64_t fn_term;
    uint64_t fn_abort;
    int      ready;
};

static int game_rpc(uint64_t fn, uint64_t arg0, uint64_t arg1, int64_t *ret_out) {
    const uint64_t ctrl_addr = cash_ctrl_addr();
    if (!ctrl_addr) return 0;
    struct cash_ctrl c;
    if (!rd(ctrl_addr, &c, sizeof c) || c.magic != CASH_MAGIC) return 0;
    if (c.rpc_state == CASH_RPC_REQ || c.rpc_state == CASH_RPC_BUSY) return 0;

    struct {
        uint64_t fn;
        uint64_t arg0;
        uint64_t arg1;
        int64_t  ret;
    } args = { fn, arg0, arg1, 0 };
    if (!wr(ctrl_addr + offsetof(struct cash_ctrl, rpc_fn), &args, sizeof args)) return 0;

    uint32_t req = CASH_RPC_REQ;
    if (!wr(ctrl_addr + offsetof(struct cash_ctrl, rpc_state), &req, 4)) return 0;

    for (int i = 0; i < 500; i++) {
        uint32_t st = 0;
        if (rd(ctrl_addr + offsetof(struct cash_ctrl, rpc_state), &st, 4) && st == CASH_RPC_DONE) {
            int64_t ret = 0;
            (void)rd(ctrl_addr + offsetof(struct cash_ctrl, rpc_ret), &ret, 8);
            uint32_t idle = CASH_RPC_IDLE;
            (void)wr(ctrl_addr + offsetof(struct cash_ctrl, rpc_state), &idle, 4);
            if (ret_out) *ret_out = ret;
            return 1;
        }
        usleep(2000);
    }

    uint32_t st = 0;
    if (rd(ctrl_addr + offsetof(struct cash_ctrl, rpc_state), &st, 4)) {
        uint32_t idle = CASH_RPC_IDLE;
        if (st == CASH_RPC_REQ) {
            uint64_t zero = 0ULL;
            (void)wr(ctrl_addr + offsetof(struct cash_ctrl, rpc_fn), &zero, 8);
            (void)wr(ctrl_addr + offsetof(struct cash_ctrl, rpc_state), &idle, 4);
        } else if (st == CASH_RPC_DONE) {
            (void)wr(ctrl_addr + offsetof(struct cash_ctrl, rpc_state), &idle, 4);
        }
    }
    return 0;
}

static uint64_t sym_in_game(const char *const *libs, int n, const char *name) {
    for (int i = 0; i < n; i++) {
        uint32_t h = 0;
        intptr_t p = 0;
        if (!kx_dynlib_handle(g_pid, libs[i], &h) && h && (p = kx_dynlib_dlsym(g_pid, h, name)))
            return (uint64_t)p;
    }
    return 0;
}

static void ime_resolve_syms(struct ime_ctx *ime) {
    static const char *const imedlg_libs[] = { "libSceImeDialog.sprx" };
    ime->fn_init       = sym_in_game(imedlg_libs, 1, "sceImeDialogInit");
    ime->fn_get_status = sym_in_game(imedlg_libs, 1, "sceImeDialogGetStatus");
    ime->fn_get_result = sym_in_game(imedlg_libs, 1, "sceImeDialogGetResult");
    ime->fn_term       = sym_in_game(imedlg_libs, 1, "sceImeDialogTerm");
    ime->fn_abort      = sym_in_game(imedlg_libs, 1, "sceImeDialogAbort");
}

static int ime_setup(struct ime_ctx *ime, int log_fail) {
    if (ime->ready) return 1;
    static const char *const libc_libs[]   = { "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    static const char *const user_libs[]   = { "libSceUserService.sprx" };
    static const char *const cdlg_libs[]   = { "libSceCommonDialog.sprx" };
    static const char *const sysmod_libs[] = { "libSceSysmodule.sprx" };

    if (!ime->remote_mem) {
        uint64_t fn_malloc = sym_in_game(libc_libs, 3, "malloc");
        if (!fn_malloc) {
            if (log_fail) L("ime: disabled (malloc missing)");
            return 0;
        }
        int64_t mem_ptr = 0;
        if (!game_rpc(fn_malloc, 4096ULL, 0ULL, &mem_ptr) || (uint64_t)mem_ptr < 0x10000ULL) {
            if (log_fail) L("ime: disabled (malloc rpc failed, ret=0x%llx)", (unsigned long long)mem_ptr);
            return 0;
        }
        ime->remote_mem = (uint64_t)mem_ptr;
    }

    if (!ime->has_user) {
        uint64_t fn_user = sym_in_game(user_libs, 1, "sceUserServiceGetInitialUser");
        if (!fn_user) fn_user = sym_in_game(user_libs, 1, "sceUserServiceGetForegroundUser");
        if (!fn_user) {
            if (log_fail) L("ime: disabled (UserService symbol missing)");
            return 0;
        }
        int64_t urc = -1;
        int32_t uid = 0;
        if (!game_rpc(fn_user, ime->remote_mem + offsetof(struct cash_ime_mem, user_id), 0ULL, &urc) ||
            !rd(ime->remote_mem + offsetof(struct cash_ime_mem, user_id), &uid, 4) ||
            (int32_t)urc != 0) {
            if (log_fail) L("ime: disabled (get user failed rc=0x%x uid=0x%x)", (unsigned)(uint32_t)urc, (unsigned)uid);
            return 0;
        }
        ime->user_id = uid;
        ime->has_user = 1;
    }

    uint64_t fn_cdlg = sym_in_game(cdlg_libs, 1, "sceCommonDialogInitialize");
    if (fn_cdlg) {
        int64_t crc = 0;
        if (game_rpc(fn_cdlg, 0ULL, 0ULL, &crc) && crc != 0 &&
            (uint32_t)crc != 0x80B80002u && (uint32_t)crc != 0x80B80004u)
            L("ime: sceCommonDialogInitialize returned 0x%x", (unsigned)(uint32_t)crc);
    }

    ime_resolve_syms(ime);
    if (!ime->fn_init || !ime->fn_get_status || !ime->fn_get_result || !ime->fn_term) {
        uint64_t fn_sysmod = sym_in_game(sysmod_libs, 1, "sceSysmoduleLoadModule");
        if (fn_sysmod) {
            int64_t lrc = -1;
            (void)game_rpc(fn_sysmod, (uint64_t)CASH_SYSMOD_IME_DIALOG, 0ULL, &lrc);
            L("ime: sceSysmoduleLoadModule(0x%04x) -> 0x%x", CASH_SYSMOD_IME_DIALOG, (unsigned)(uint32_t)lrc);
            ime_resolve_syms(ime);
        }
    }

    if (!ime->fn_init || !ime->fn_get_status || !ime->fn_get_result || !ime->fn_term) {
        if (log_fail) {
            L("ime: disabled (init=%llx status=%llx result=%llx term=%llx)",
              (unsigned long long)ime->fn_init, (unsigned long long)ime->fn_get_status,
              (unsigned long long)ime->fn_get_result, (unsigned long long)ime->fn_term);
        }
        return 0;
    }

    ime->ready = 1;
    L("ime: ready (user=0x%x mem=0x%llx)", (unsigned)ime->user_id, (unsigned long long)ime->remote_mem);
    return 1;
}

static void apply_amount_delta(const struct cash_screen *live, struct cash_ctrl *ctrl,
                               int32_t delta, int *pulse_was_busy) {
    if (!live || !ctrl || delta == 0) return;
    if ((delta < 0 && !live->can_dec) || (delta > 0 && !live->can_inc)) return;

    int32_t target = 0, pre = 0;
    int need_write = 0;
    uint32_t dir_btn = 0;
    if (!cash_calc_nudge(live->amount, delta, live->min_val, live->max_val, live->base_unit,
                        &target, &pre, &need_write, &dir_btn))
        return;

    int32_t zero_acc = 0;
    if (live->accel_addr)
        (void)wr(live->accel_addr, &zero_acc, 4);

    int write_ok = 1;
    if (need_write) {
        write_ok = 0;
        for (int attempt = 0; attempt < 5; attempt++) {
            if (!wr(live->amt_addr1, &pre, 4) ||
                (live->amt_addr2 && !wr(live->amt_addr2, &pre, 4)))
                break;
            int32_t v1 = -1, v2 = pre;
            if (rd(live->amt_addr1, &v1, 4) &&
                (!live->amt_addr2 || rd(live->amt_addr2, &v2, 4)) &&
                v1 == pre && v2 == pre) {
                if (attempt > 0)
                    L("sync: pre=%d stabilized on try %d", (int)pre, attempt + 1);
                write_ok = 1;
                break;
            }
            usleep(2000);
        }
        if (!write_ok)
            L("sync: pre=%d failed verify (cur=%d)", (int)pre, (int)live->amount);
    }
    if (write_ok) {
        uint64_t ctrl_addr = cash_ctrl_addr();
        if (!ctrl_addr) return;
        ctrl->inject_btn = dir_btn;
        ctrl->pulse_req++;
        if (wr(ctrl_addr + offsetof(struct cash_ctrl, inject_btn),
               &ctrl->inject_btn, 8)) {
            if (pulse_was_busy) *pulse_was_busy = 1;
        }
    }
}

/* Uses kx_mdbg_copyout + kx_get_vmem_protection (never kx_proc_copyout on unmapped slots). */
static int own_is_mapped_at(uint64_t rva) {
    uint64_t blk = CASH_GAME_BASE + rva;
    for (uint32_t off = 0; off < CASH_OWN_SZ; off += 0x4000u) {
        uint8_t b = 0;
        if (kx_mdbg_copyout(g_pid, (intptr_t)(blk + off), &b, 1) != 0)
            return 0;
        if (kx_get_vmem_protection(g_pid, (intptr_t)(blk + off), 0x4000u) < 0)
            return 0;
    }
    return 1;
}

static uint64_t find_zero_bss_range(uint64_t lo, uint64_t hi, size_t need) {
    if (hi <= lo || (hi - lo) < need) return 0;
    size_t span = (size_t)(hi - lo);
    uint8_t *buf = (uint8_t *)malloc(span);
    if (!buf) return 0;
    uint64_t found = 0;
    if (rd(CASH_GAME_BASE + lo, buf, span)) {
        for (size_t off = 0; off + need <= span; off += 16u) {
            int ok = 1;
            for (size_t i = 0; i < need; i++) {
                if (buf[off + i] != 0) { ok = 0; break; }
            }
            if (ok) { found = lo + (uint64_t)off; break; }
        }
    }
    free(buf);
    return found;
}

static uint64_t find_free_tmp_bss(size_t need) {
    uint64_t r = find_zero_bss_range(CASH_TMP_BSS_LO, CASH_TMP_BSS_HI, need);
    if (r) return r;
    return find_zero_bss_range(CASH_TMP_BSS_WIDE_LO, CASH_TMP_BSS_WIDE_HI, need);
}

/* Executes fn(map_addr, map_sz, prot, map_flags, -1, 0) once on GTA VI's pad thread
 * via a tiny temporary trampoline chained onto scePadReadState GOT. */
static int own_call_on_pad_thread(uint64_t target_rva, uint64_t fn, uint32_t prot, uint64_t *res_out) {
    const uint64_t got_addr = CASH_GAME_BASE + CASH_PAD_GOT_RVA;
    uint64_t orig_pad = 0;
    if (!rd(got_addr, &orig_pad, 8) || !cash_is_pad_got_resolved(orig_pad)) {
        L("own: scePadReadState GOT not resolved (0x%llx)", (unsigned long long)orig_pad);
        return 0;
    }

    uint64_t req_rva = find_free_tmp_bss(sizeof(struct cash_own_req));
    if (!req_rva) {
        L("own: no free %u-byte temporary .bss slot", (unsigned)sizeof(struct cash_own_req));
        return 0;
    }

    unsigned char area[CASH_CA_SPAN];
    if (!rd(CASH_GAME_BASE + CASH_CA_LO, area, sizeof area)) {
        L("own: .text padding unreadable");
        return 0;
    }
    uint64_t loader_rva = cash_find_free_cave(area, OWN_LOADER_LEN, 0, 16);
    if (!loader_rva) loader_rva = cash_find_free_cave(area, OWN_LOADER_LEN, 0, 8);
    if (!loader_rva) {
        L("own: no free .text slot for own_loader (%u bytes)", (unsigned)OWN_LOADER_LEN);
        return 0;
    }

    uint64_t req_addr    = CASH_GAME_BASE + req_rva;
    uint64_t loader_addr = CASH_GAME_BASE + loader_rva;
    unsigned char patched[256], verify[256];
    if (OWN_LOADER_LEN > sizeof patched ||
        !cash_patch_cave(patched, OWN_LOADER_CAVE, OWN_LOADER_LEN,
                         OWN_LOADER_REL_OFF, OWN_LOADER_REL_ADDEND,
                         loader_addr, req_addr) ||
        !wr_prot(loader_addr, patched, OWN_LOADER_LEN) ||
        !rd(loader_addr, verify, OWN_LOADER_LEN) ||
        memcmp(patched, verify, OWN_LOADER_LEN) != 0) {
        L("own: loader cave write/verify failed @ 0x%llx", (unsigned long long)loader_addr);
        return 0;
    }

    struct cash_own_req req;
    memset(&req, 0, sizeof req);
    req.orig_pad  = orig_pad;
    req.fn_call   = fn;
    req.map_addr  = CASH_GAME_BASE + target_rva;
    req.map_res   = 0;
    req.req       = 1u;
    req.prot      = prot;
    req.map_sz    = (uint32_t)CASH_OWN_SZ;
    req.map_flags = 0x5012u; /* MAP_PRIVATE | MAP_FIXED | MAP_ANON | MAP_EXCL */
    if (!wr(req_addr, &req, sizeof req)) {
        L("own: temp req write failed @ 0x%llx", (unsigned long long)req_addr);
        return 0;
    }

    if (!wr_prot(got_addr, &loader_addr, 8)) {
        L("own: failed to chain temporary own_loader onto GOT");
        uint8_t z[256];
        memset(z, 0, sizeof z);
        (void)wr(req_addr, z, sizeof req);
        (void)wr_prot(loader_addr, z, OWN_LOADER_LEN);
        return 0;
    }

    uint64_t t0 = now_ms();
    uint32_t state = 0;
    while (now_ms() - t0 < 5000ULL) {
        if (poll_stop_request()) break;
        if (rd(req_addr + offsetof(struct cash_own_req, req), &state, 4) && state == 2u)
            break;
        usleep(5000);
    }

    uint64_t map_res = 0;
    (void)rd(req_addr + offsetof(struct cash_own_req, map_res), &map_res, 8);

    uint64_t cur_got = 0;
    if (rd(got_addr, &cur_got, 8) && cur_got == loader_addr) {
        (void)wr_prot(got_addr, &orig_pad, 8);
        usleep(100000);
        uint8_t z[256];
        memset(z, 0, sizeof z);
        (void)wr_prot(loader_addr, z, OWN_LOADER_LEN);
        (void)wr(req_addr, z, sizeof req);
    } else {
        L("own: another mod chained onto loader_addr=0x%llx; keeping passthrough intact",
          (unsigned long long)loader_addr);
    }

    L("own: pad thread fn=0x%llx target=0x%llx prot=%u -> state=%u res=0x%llx (%llu ms)",
      (unsigned long long)fn, (unsigned long long)(CASH_GAME_BASE + target_rva),
      (unsigned)prot, (unsigned)state, (unsigned long long)map_res,
      (unsigned long long)(now_ms() - t0));

    if (state != 2u) return 0;
    if (res_out) *res_out = map_res;
    return 1;
}

static int ensure_own_block(void) {
    /* Start at 0xEA00000 so HQ Quick Nav naturally takes 0xE900000. */
    static const uint64_t OWN_CANDIDATES[] = {
        0xEA00000ULL, 0xEB00000ULL, 0xEC00000ULL, 0xED00000ULL, 0xEE00000ULL,
        0xEF00000ULL, 0xF000000ULL, 0xF100000ULL, 0xF200000ULL, 0xE900000ULL
    };
    const size_t n_cands = sizeof(OWN_CANDIDATES) / sizeof(OWN_CANDIDATES[0]);
    g_own_ready = 0;

    /* Pass 1: instant hot-reload reattach to any existing block carrying CASH_MAGIC. */
    for (size_t i = 0; i < n_cands; i++) {
        uint64_t rva = OWN_CANDIDATES[i];
        if (!own_is_mapped_at(rva)) continue;
        uint32_t magic = 0;
        if (kx_mdbg_copyout(g_pid, (intptr_t)(CASH_GAME_BASE + rva + CASH_OWN_CTRL_OFF), &magic, 4) == 0 &&
            magic == CASH_MAGIC) {
            uint64_t blk = CASH_GAME_BASE + rva;
            int mp = kx_mprotect(g_pid, (intptr_t)blk, CASH_OWN_SZ, PROT_READ | PROT_WRITE | PROT_EXEC);
            g_own_rva = rva;
            g_own_ready = 1;
            L("own: reattached 64 KiB RWX block @ 0x%llx (RVA 0x%llx, mprotect=%d)",
              (unsigned long long)blk, (unsigned long long)rva, mp);
            return 1;
        }
    }

    static const char *const libs[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx" };
    uint64_t mm = sym_in_game(libs, 3, "mmap");
    if (!mm || (int64_t)mm < 0) {
        L("own: libkernel mmap not found yet; will retry");
        return 0;
    }

    static uint8_t zpage[0x4000];
    memset(zpage, 0, sizeof zpage);
    /* mov $CASH_MAGIC (0x48534143), %eax; ret */
    static const uint8_t stub[6] = { 0xB8u, 0x43u, 0x41u, 0x53u, 0x48u, 0xC3u };

    for (size_t i = 0; i < n_cands; i++) {
        uint64_t rva = OWN_CANDIDATES[i];
        uint64_t blk = CASH_GAME_BASE + rva;
        if (own_is_mapped_at(rva)) {
            L("own: candidate RVA 0x%llx already mapped by another mod; skipping", (unsigned long long)rva);
            continue;
        }

        uint64_t r = (uint64_t)-1;
        if (!own_call_on_pad_thread(rva, mm, PROT_READ | PROT_WRITE | PROT_EXEC, &r) || r != blk) {
            r = (uint64_t)-1;
            if (!own_call_on_pad_thread(rva, mm, PROT_READ | PROT_WRITE, &r) || r != blk) {
                L("own: candidate RVA 0x%llx mmap failed (res=0x%llx); trying next",
                  (unsigned long long)rva, (unsigned long long)r);
                continue;
            }
        }

        int mp = kx_mprotect(g_pid, (intptr_t)blk, CASH_OWN_SZ, PROT_READ | PROT_WRITE | PROT_EXEC);
        if (mp != 0) {
            L("own: candidate RVA 0x%llx mprotect RWX failed (rc=%d)", (unsigned long long)rva, mp);
            return 0;
        }

        int zero_ok = 1;
        for (uint32_t off = 0; off < CASH_OWN_SZ; off += 0x4000u) {
            if (kx_proc_copyin(g_pid, zpage, (intptr_t)(blk + off), sizeof zpage) != 0) {
                L("own: page zero failed at RVA 0x%llx off=0x%x", (unsigned long long)rva, (unsigned)off);
                zero_ok = 0;
                break;
            }
        }
        if (!zero_ok) continue;

        uint32_t head = 1u, tail = 1u;
        if (kx_mdbg_copyout(g_pid, (intptr_t)blk, &head, 4) != 0 ||
            kx_mdbg_copyout(g_pid, (intptr_t)(blk + CASH_OWN_SZ - 4u), &tail, 4) != 0 ||
            head != 0u || tail != 0u) {
            L("own: head/tail verify failed at RVA 0x%llx (head=0x%x tail=0x%x)",
              (unsigned long long)rva, (unsigned)head, (unsigned)tail);
            continue;
        }

        uint64_t exec_addr = blk + CASH_OWN_EXEC_OFF;
        if (!wr(exec_addr, stub, sizeof stub)) {
            L("own: exec test stub write failed at RVA 0x%llx", (unsigned long long)rva);
            continue;
        }
        uint64_t tr = 0;
        int eok = own_call_on_pad_thread(rva, exec_addr, 0u, &tr);
        uint8_t sz6[6] = { 0 };
        (void)wr(exec_addr, sz6, sizeof sz6);
        if (!eok || (uint32_t)tr != CASH_MAGIC) {
            L("own: exec test FAILED at RVA 0x%llx (ok=%d res=0x%llx)",
              (unsigned long long)rva, eok, (unsigned long long)tr);
            return 0;
        }

        g_own_rva = rva;
        g_own_ready = 1;
        L("own: 64 KiB RWX block ready @ 0x%llx (RVA 0x%llx, exec test PASS)",
          (unsigned long long)blk, (unsigned long long)rva);
        return 1;
    }

    L("own: all %zu candidate own-block slots exhausted", n_cands);
    return 0;
}

/* Waits until scePadReadState GOT is resolved (rejecting cold-boot PLT lazy stubs)
   and lets fgng / ps5-mvfg finish installing their startup hooks before we chain on top. */
static int wait_for_game_and_mvfg(time_t attach_sec) {
    int got_ready = 0;
    for (int i = 0; i < 600; i++) {
        if (poll_stop_request()) return 0;
        int mv_l = 0, mv_a = 0, fg = 0;
        if (find_game_pid(&mv_l, &mv_a, &fg) != g_pid) return 0;
        if (mv_l) g_mvfg_loader = 1;
        if (mv_a) g_mvfg_auto = 1;
        if (fg)   g_fgng = 1;
        uint64_t got = 0;
        if (rd(CASH_GAME_BASE + CASH_PAD_GOT_RVA, &got, 8) && cash_is_pad_got_resolved(got)) {
            L("attach: scePadReadState GOT resolved at 0x%llx", (unsigned long long)got);
            got_ready = 1;
            break;
        }
        usleep(100000);
    }
    if (!got_ready) {
        L("attach: timed out waiting for scePadReadState GOT resolution");
        return 0;
    }

    if (g_fgng) {
        uint64_t got = 0;
        if (rd(CASH_GAME_BASE + CASH_PAD_GOT_RVA, &got, 8) &&
            got >= 0x800000000ULL && got < 0x801000000ULL &&
            !fgng_status_settled(attach_sec)) {
            L("attach: ps5-fg-ng detected; waiting up to 18s for its pad hook/startup...");
            for (int i = 0; i < 180; i++) {
                if (poll_stop_request()) return 0;
                int mv_l = 0, mv_a = 0, fg = 0;
                if (find_game_pid(&mv_l, &mv_a, &fg) != g_pid) return 0;
                uint64_t cur = 0;
                if (rd(CASH_GAME_BASE + CASH_PAD_GOT_RVA, &cur, 8) &&
                    cash_is_pad_got_resolved(cur) &&
                    (cur < 0x800000000ULL || cur >= 0x801000000ULL)) {
                    L("attach: ps5-fg-ng pad hook settled at 0x%llx; pausing 1.0s", (unsigned long long)cur);
                    break;
                }
                if (fgng_status_settled(attach_sec)) {
                    L("attach: ps5-fg-ng status settled; pausing 1.0s");
                    break;
                }
                usleep(100000);
            }
            for (int w = 0; w < 10; w++) {
                if (poll_stop_request()) return 0;
                usleep(100000);
            }
        }
    }

    if (!g_mvfg_loader && !g_mvfg_auto)
        return 1;

    L("attach: ps5-mvfg detected (loader=%d auto=%d); waiting up to 5 min for its init...",
      g_mvfg_loader, g_mvfg_auto);
    uint64_t start_ms       = now_ms();
    uint64_t loader_done_at = 0;
    int      saw_loader     = g_mvfg_loader;

    for (int i = 0; i < 3000; i++) {
        if (poll_stop_request()) return 0;

        int mv_ldr = 0, mv_auto = 0, fg = 0;
        if (find_game_pid(&mv_ldr, &mv_auto, &fg) != g_pid) return 0;
        if (mv_ldr) saw_loader = 1;

        uint64_t as_magic = 0, as_run = 1, as_called = 0, got = 0;
        rd(CASH_GAME_BASE + MVFG_AS_RVA, &as_magic, 8);
        rd(CASH_GAME_BASE + MVFG_AS_RVA + MVFG_AS_RUN_OFF, &as_run, 8);
        rd(CASH_GAME_BASE + MVFG_AS_RVA + MVFG_AS_CALLED_OFF, &as_called, 8);
        rd(CASH_GAME_BASE + CASH_PAD_GOT_RVA, &got, 8);

        if (as_magic == MVFG_AS_MAGIC && as_called == 1 && as_run == 0) {
            if (loader_done_at == 0) loader_done_at = now_ms();
            if (cash_is_pad_got_resolved(got) && (got < 0x800000000ULL || got >= 0x801000000ULL)) {
                L("attach: ps5-mvfg pad hook settled at 0x%llx", (unsigned long long)got);
                return 1;
            }
            if (now_ms() - loader_done_at >= 3000ULL) {
                L("attach: proceeding 3s after ps5-mvfg loader (got=0x%llx)", (unsigned long long)got);
                return 1;
            }
        } else if (saw_loader && !mv_ldr && as_called != 1) {
            /* Loader exited without activating module (disabled or refused); wait 2s and proceed. */
            if (now_ms() - start_ms >= 2000ULL) {
                L("attach: ps5-mvfg loader exited without module (as_magic=0x%llx); proceeding",
                  (unsigned long long)as_magic);
                return 1;
            }
        } else if (!saw_loader && mv_auto && as_magic == 0 && (now_ms() - start_ms >= 12000ULL)) {
            L("attach: auto-ps5-mvfg only and no loader active after 12s; proceeding");
            return 1;
        }
        usleep(100000);
    }
    L("attach: mvfg wait timeout (5 min); proceeding carefully");
    return 1;
}

static int install_pad_hook(const struct cash_cfg *cfg) {
    if (!g_own_ready) return 0;
    const uint64_t got_addr  = CASH_GAME_BASE + CASH_PAD_GOT_RVA;
    const uint64_t ctrl_addr = cash_ctrl_addr();
    const uint64_t cave_rva  = g_own_rva + CASH_OWN_PAD_OFF;
    const uint64_t cave_addr = CASH_GAME_BASE + cave_rva;

    uint64_t cur_got = 0;
    if (!rd(got_addr, &cur_got, 8) || !cash_is_pad_got_resolved(cur_got)) {
        L("hook: scePadReadState GOT not resolved (0x%llx)", (unsigned long long)cur_got);
        return 0;
    }

    struct cash_ctrl ctrl;
    memset(&ctrl, 0, sizeof ctrl);
    (void)rd(ctrl_addr, &ctrl, sizeof ctrl);
    uint64_t prev_orig_sysui = (ctrl.magic == CASH_MAGIC) ? ctrl.orig_sysui : 0ULL;
    uint32_t prev_sysui_got_rva = (ctrl.magic == CASH_MAGIC) ? ctrl.sysui_got_rva : 0u;

    int need_got_write = 1;
    uint64_t next_orig_pad = cur_got;
    if (ctrl.magic == CASH_MAGIC && ctrl.cave_rva == (uint32_t)cave_rva) {
        unsigned char existing[512];
        int got_points_to_cave = (cur_got == cave_addr);
        int chained_behind_sibling = (!got_points_to_cave && cur_got < 0x800000000ULL &&
                                      cash_is_pad_got_resolved(ctrl.orig_pad));
        if (PAD_HOOK_LEN <= sizeof existing &&
            rd(cave_addr, existing, PAD_HOOK_LEN) &&
            cash_cave_matches(existing, PAD_HOOK_CAVE, PAD_HOOK_LEN,
                              PAD_HOOK_REL_OFF, PAD_HOOK_REL_ADDEND,
                              cave_addr, ctrl_addr)) {
            if (got_points_to_cave) {
                L("hook: reattached existing own-block cave at 0x%llx (orig_pad=0x%llx)",
                  (unsigned long long)cave_addr, (unsigned long long)ctrl.orig_pad);
            } else if (chained_behind_sibling) {
                /* Another mod is already chained ahead of us; keep orig_pad & GOT untouched to prevent cycles. */
                L("hook: reattached own-block cave at 0x%llx (chained behind 0x%llx, orig_pad=0x%llx)",
                  (unsigned long long)cave_addr, (unsigned long long)cur_got,
                  (unsigned long long)ctrl.orig_pad);
            } else {
                if (!wr(ctrl_addr + offsetof(struct cash_ctrl, orig_pad), &cur_got, 8) ||
                    !wr_prot(got_addr, &cave_addr, 8)) {
                    L("hook: failed re-chaining raw .sprx GOT 0x%llx -> 0x%llx",
                      (unsigned long long)cur_got, (unsigned long long)cave_addr);
                    return 0;
                }
                L("hook: reattached own-block cave at 0x%llx and re-chained raw .sprx GOT (orig=0x%llx)",
                  (unsigned long long)cave_addr, (unsigned long long)cur_got);
            }
            set_ctrl_active(0, BTN_MASK_DEFAULT, (uint8_t)cfg->lock_lstick);
            return 1;
        }
        if (got_points_to_cave && cash_is_pad_got_resolved(ctrl.orig_pad)) {
            L("hook: updating stale own-block cave by restoring orig_pad 0x%llx first",
              (unsigned long long)ctrl.orig_pad);
            if (!wr_prot(got_addr, &ctrl.orig_pad, 8)) return 0;
            cur_got = ctrl.orig_pad;
            next_orig_pad = cur_got;
            usleep(50000);
        } else if (chained_behind_sibling) {
            need_got_write = 0;
            next_orig_pad = ctrl.orig_pad;
            L("hook: updating stale own-block cave in-place (chained behind 0x%llx, orig_pad=0x%llx)",
              (unsigned long long)cur_got, (unsigned long long)ctrl.orig_pad);
        }
    }

    unsigned char patched[512], verify[512];
    if (!cash_patch_cave(patched, PAD_HOOK_CAVE, PAD_HOOK_LEN,
                         PAD_HOOK_REL_OFF, PAD_HOOK_REL_ADDEND,
                         cave_addr, ctrl_addr)) {
        L("hook: cave relocation out of range");
        return 0;
    }

    if (!wr(cave_addr, patched, PAD_HOOK_LEN) ||
        !rd(cave_addr, verify, PAD_HOOK_LEN) ||
        memcmp(patched, verify, PAD_HOOK_LEN) != 0) {
        L("hook: own-block cave write/verify failed at 0x%llx", (unsigned long long)cave_addr);
        return 0;
    }

    memset(&ctrl, 0, sizeof ctrl);
    ctrl.magic          = CASH_MAGIC;
    ctrl.active         = 0u;
    ctrl.orig_pad       = next_orig_pad;
    ctrl.cave_rva       = (uint32_t)cave_rva;
    ctrl.mask_buttons   = BTN_MASK_DEFAULT;
    ctrl.mask_lstick    = cfg->lock_lstick ? 1u : 0u;
    ctrl.primary_handle = -1;
    ctrl.pulse_reads    = 1u;
    ctrl.sysui_got_rva  = prev_sysui_got_rva;
    ctrl.orig_sysui     = prev_orig_sysui;

    if (!wr(ctrl_addr, &ctrl, sizeof ctrl)) {
        L("hook: failed writing cash_ctrl at 0x%llx", (unsigned long long)ctrl_addr);
        return 0;
    }

    if (need_got_write && !wr_prot(got_addr, &cave_addr, 8)) {
        L("hook: failed patching scePadReadState GOT");
        return 0;
    }

    L("hook: installed in own-block at 0x%llx (%u bytes), ctrl=0x%llx, orig_pad=0x%llx%s",
      (unsigned long long)cave_addr, (unsigned)PAD_HOOK_LEN,
      (unsigned long long)ctrl_addr, (unsigned long long)next_orig_pad,
      need_got_write ? "" : " (kept sibling GOT chain)");
    return 1;
}

static int sysui_cave_matches_cb(uint64_t cave_addr, void *ctx) {
    unsigned char existing[512];
    if (SYSUI_HOOK_LEN > sizeof existing) return 0;
    if (!rd(cave_addr, existing, SYSUI_HOOK_LEN)) return 0;
    return cash_cave_matches(existing, SYSUI_HOOK_CAVE, SYSUI_HOOK_LEN,
                             SYSUI_HOOK_REL_OFF, SYSUI_HOOK_REL_ADDEND,
                             cave_addr, *(const uint64_t *)ctx);
}

static int install_sysui_hook(int quiet) {
    if (!g_own_ready) return 0;
    static const char *const sys_libs[] = { "libSceSystemService.sprx" };
    uint64_t orig = sym_in_game(sys_libs, 1, "sceSystemServiceGetStatus");
    if (!orig) {
        if (!quiet) L("sysui: sceSystemServiceGetStatus not resolved yet (will retry)");
        return 0;
    }

    uint64_t ctrl_addr = cash_ctrl_addr();
    const uint64_t cave_addr = cash_own_base() + CASH_OWN_SYSUI_OFF;
    struct cash_ctrl ctrl;
    memset(&ctrl, 0, sizeof ctrl);
    if (!rd(ctrl_addr, &ctrl, sizeof ctrl) || ctrl.magic != CASH_MAGIC)
        return 0;

    static uint64_t got_buf[CASH_GOT_SCAN_LEN / 8u];
    if (!rd(CASH_GAME_BASE + CASH_GOT_SCAN_RVA, got_buf, sizeof got_buf)) {
        if (!quiet) L("sysui: GOT scan unreadable");
        return 0;
    }

    uint64_t slot_rva = 0, existing_cave = 0;
    enum cash_sysui_got_action act = cash_sysui_find_got_ex(
        got_buf, sizeof got_buf / sizeof got_buf[0],
        CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
        cave_addr,
        orig, ctrl.orig_sysui, ctrl.sysui_got_rva,
        SYSUI_HOOK_LEN, sysui_cave_matches_cb, &ctrl_addr,
        &slot_rva, &existing_cave);

    if (act == CASH_SYSUI_NOT_FOUND) {
        if (!quiet) L("sysui: GOT slot not found for 0x%llx", (unsigned long long)orig);
        return 0;
    }

    uint64_t got_addr = CASH_GAME_BASE + slot_rva;
    uint32_t got_rva32 = (uint32_t)slot_rva;
    if (act == CASH_SYSUI_REATTACH) {
        (void)wr(ctrl_addr + offsetof(struct cash_ctrl, orig_sysui), &orig, 8);
        (void)wr(ctrl_addr + offsetof(struct cash_ctrl, sysui_got_rva), &got_rva32, 4);
        set_ctrl_clear_sysui(0u);
        L("sysui: reattached existing cave at 0x%llx (got=0x%llx orig=0x%llx)",
          (unsigned long long)existing_cave, (unsigned long long)got_addr, (unsigned long long)orig);
        return 1;
    }
    if (act == CASH_SYSUI_RESTORE) {
        L("sysui: updating stale cave at got=0x%llx by restoring orig_sysui 0x%llx",
          (unsigned long long)got_addr, (unsigned long long)orig);
        if (!wr_prot(got_addr, &orig, 8)) return 0;
        usleep(50000);
    }

    unsigned char patched[512], verify[512];
    if (!cash_patch_cave(patched, SYSUI_HOOK_CAVE, SYSUI_HOOK_LEN,
                         SYSUI_HOOK_REL_OFF, SYSUI_HOOK_REL_ADDEND,
                         cave_addr, ctrl_addr)) {
        L("sysui: cave relocation out of range");
        return 0;
    }
    if (!wr(cave_addr, patched, SYSUI_HOOK_LEN) ||
        !rd(cave_addr, verify, SYSUI_HOOK_LEN) ||
        memcmp(patched, verify, SYSUI_HOOK_LEN) != 0) {
        L("sysui: own-block cave write/verify failed at 0x%llx", (unsigned long long)cave_addr);
        return 0;
    }

    set_ctrl_clear_sysui(0u);
    if (!wr(ctrl_addr + offsetof(struct cash_ctrl, orig_sysui), &orig, 8) ||
        !wr(ctrl_addr + offsetof(struct cash_ctrl, sysui_got_rva), &got_rva32, 4) ||
        !wr_prot(got_addr, &cave_addr, 8)) {
        L("sysui: failed patching GOT at 0x%llx", (unsigned long long)got_addr);
        return 0;
    }

    L("sysui: installed in own-block at 0x%llx (%u bytes), got=0x%llx, orig=0x%llx",
      (unsigned long long)cave_addr, (unsigned)SYSUI_HOOK_LEN,
      (unsigned long long)got_addr, (unsigned long long)orig);
    return 1;
}

struct class_addrs {
    uint64_t vm_heap;
    uint64_t vm_size;
    uint64_t atm_ctrl;
    uint64_t atm_step;
    uint64_t bm_ctrl;
    uint64_t bm_step;
    uint64_t stash_ctrl;
};

static int check_class_hash(uint64_t addr, uint64_t h1, uint64_t h2) {
    uint64_t got[2] = { 0, 0 };
    return addr != 0 && rd(addr + 0x10ULL, got, sizeof got) && got[0] == h1 && got[1] == h2;
}

static int check_4_classes(uint64_t mod_base, struct class_addrs *out) {
    if (check_class_hash(mod_base + CLS_OFF_ATM_CTRL, HASH1_ATM_CTRL, HASH2_ATM_CTRL) &&
        check_class_hash(mod_base + CLS_OFF_ATM_STEP, HASH1_ATM_STEP, HASH2_ATM_STEP) &&
        check_class_hash(mod_base + CLS_OFF_BM_CTRL,  HASH1_BM_CTRL,  HASH2_BM_CTRL) &&
        check_class_hash(mod_base + CLS_OFF_BM_STEP,  HASH1_BM_STEP,  HASH2_BM_STEP)) {
        out->atm_ctrl = mod_base + CLS_OFF_ATM_CTRL;
        out->atm_step = mod_base + CLS_OFF_ATM_STEP;
        out->bm_ctrl  = mod_base + CLS_OFF_BM_CTRL;
        out->bm_step  = mod_base + CLS_OFF_BM_STEP;
        return 1;
    }
    return 0;
}

static int scan_mod_chunks(uint64_t mod_base, struct class_addrs *out) {
    unsigned char buf[32u + 16384u];
    memset(buf, 0, sizeof buf);
    int prev_valid = 0;

    for (size_t off = 0; off < BC_MOD_SIZE; off += 16384u) {
        size_t n = (BC_MOD_SIZE - off < 16384u) ? (BC_MOD_SIZE - off) : 16384u;
        if (!rd(mod_base + off, buf + 32u, n)) {
            prev_valid = 0;
            continue;
        }
        const unsigned char *scan = prev_valid ? buf : (buf + 32u);
        size_t scan_len = prev_valid ? (32u + n) : n;
        uint64_t scan_base = prev_valid ? (mod_base + off - 32u) : (mod_base + off);

        if (!out->atm_ctrl) out->atm_ctrl = cash_find_class_in_blob(scan, scan_len, scan_base, HASH1_ATM_CTRL, HASH2_ATM_CTRL);
        if (!out->atm_step) out->atm_step = cash_find_class_in_blob(scan, scan_len, scan_base, HASH1_ATM_STEP, HASH2_ATM_STEP);
        if (!out->bm_ctrl)  out->bm_ctrl  = cash_find_class_in_blob(scan, scan_len, scan_base, HASH1_BM_CTRL,  HASH2_BM_CTRL);
        if (!out->bm_step)  out->bm_step  = cash_find_class_in_blob(scan, scan_len, scan_base, HASH1_BM_STEP,  HASH2_BM_STEP);
        if (out->atm_ctrl && out->atm_step && out->bm_ctrl && out->bm_step)
            return 1;

        if (n >= 32u) {
            memcpy(buf, buf + n, 32u);
            prev_valid = 1;
        } else {
            prev_valid = 0;
        }
    }
    return 0;
}

static int resolve_classes(struct class_addrs *out, int log_diag) {
    memset(out, 0, sizeof *out);
    if (!rd(CASH_GAME_BASE + VM_HEAP_PTR_RVA, &out->vm_heap, 8) || out->vm_heap < 0x10000000ULL)
        return 0;
    if (!rd(CASH_GAME_BASE + VM_HEAP_SIZE_RVA, &out->vm_size, 8) ||
        out->vm_size < 0x100000ULL || out->vm_size > 0x4000000ULL)
        out->vm_size = VM_HEAP_DEFAULT_SIZE;

    int ui_ok = check_4_classes(BC_MOD_DEFAULT_BASE, out);
    uint64_t ui_mod = ui_ok ? BC_MOD_DEFAULT_BASE : 0;

    /* Deduplicated 16 KiB page scan across vm_heap to locate ASLR UI + Stash bytecode modules. */
    static unsigned char page[16384u];
    static uint64_t seen_p[2048];
    uint64_t seen_cand[32];
    int n_cand = 0;
    memset(seen_p, 0, sizeof seen_p);
    memset(seen_cand, 0, sizeof seen_cand);

    uint64_t pages_ok = 0, uniq_p = 0, sample_p = 0, sample_meta = 0;
    for (uint64_t off = 0; off < out->vm_size && !(ui_ok && out->stash_ctrl); off += sizeof page) {
        size_t todo = (size_t)((out->vm_size - off < sizeof page) ? (out->vm_size - off) : sizeof page);
        if (!rd(out->vm_heap + off, page, todo)) continue;
        pages_ok++;

        for (size_t i = 0; i + 8 <= todo && !(ui_ok && out->stash_ctrl); i += 8) {
            uint64_t p = cash_rd_u64(page, i);
            if (p < 0x080000000000ULL || p >= 0x090000000000ULL || (p & 7ULL) != 0)
                continue;

            uint32_t h = (uint32_t)((p >> 3) * 0x9E3779B9u) & 2047u;
            int seen = 0;
            for (uint32_t s = 0; s < 32u; s++) {
                uint32_t idx = (h + s) & 2047u;
                if (seen_p[idx] == p) { seen = 1; break; }
                if (seen_p[idx] == 0) { seen_p[idx] = p; break; }
            }
            if (seen) continue;
            uniq_p++;
            if (!sample_p) sample_p = p;

            uint64_t hdr[6];
            if (!rd(p, hdr, sizeof hdr)) continue;
            if (!out->stash_ctrl && hdr[2] == HASH1_STASH && hdr[3] == HASH2_STASH)
                out->stash_ctrl = p;

            uint64_t meta = hdr[5];
            if (!sample_meta && meta) sample_meta = meta;
            if (!out->stash_ctrl && meta > p && meta - p < WORLD_MOD_SIZE) {
                uint64_t wc = meta - WORLD_MOD_META_OFF;
                if ((wc & 0xFFFFULL) == 0 &&
                    check_class_hash(wc + CLS_OFF_STASH, HASH1_STASH, HASH2_STASH)) {
                    out->stash_ctrl = wc + CLS_OFF_STASH;
                }
            }
            if (!ui_ok && meta > p && meta - p < BC_MOD_SIZE) {
                uint64_t cand = meta - BC_MOD_META_OFF;
                if ((cand & 0xFFFFULL) == 0) {
                    int cand_seen = 0;
                    for (int k = 0; k < n_cand; k++) {
                        if (seen_cand[k] == cand) { cand_seen = 1; break; }
                    }
                    if (!cand_seen) {
                        if (n_cand < 32) seen_cand[n_cand++] = cand;
                        if (check_4_classes(cand, out) || scan_mod_chunks(cand, out)) {
                            ui_ok = 1;
                            ui_mod = cand;
                        }
                    }
                }
            }
        }
    }

    if (ui_ok) {
        L("vm: resolved classes @ 0x%llx (stash=0x%llx heap=0x%llx pages=%llu uniq=%llu)",
          (unsigned long long)ui_mod, (unsigned long long)out->stash_ctrl,
          (unsigned long long)out->vm_heap, (unsigned long long)pages_ok, (unsigned long long)uniq_p);
        return 1;
    }

    if (log_diag) {
        L("vm: resolve failed (heap=0x%llx size=0x%llx pages_ok=%llu uniq_p=%llu sample_p=0x%llx sample_meta=0x%llx)",
          (unsigned long long)out->vm_heap, (unsigned long long)out->vm_size,
          (unsigned long long)pages_ok, (unsigned long long)uniq_p,
          (unsigned long long)sample_p, (unsigned long long)sample_meta);
    }
    return 0;
}

static int try_read_screen_at(const struct class_addrs *ca, enum cash_screen_kind kind,
                              uint64_t ctrl_addr, uint64_t step_addr, int allow_skew,
                              struct cash_screen *out, char *rej, size_t rej_cap) {
    unsigned char cbuf[BM_CTRL_READ_LEN];
    unsigned char sbuf[ATM_STEP_READ_LEN];
    if (kind == SCREEN_ATM) {
        if (!rd(ctrl_addr, cbuf, ATM_CTRL_READ_LEN)) return 0;
        if (step_addr == 0) step_addr = cash_rd_u64(cbuf, 0x48);
        if (step_addr < ca->vm_heap || step_addr >= ca->vm_heap + ca->vm_size) return 0;
        if (!rd(step_addr, sbuf, ATM_STEP_READ_LEN)) return 0;
        if (cash_parse_atm_ex(ctrl_addr, cbuf, step_addr, sbuf, ca->atm_ctrl, ca->atm_step, allow_skew, out))
            return 1;
        if (rej && rej_cap) {
            snprintf(rej, rej_cap, "atm(mode=%u,amt=%d,s30=%d,s38=%d,f80=%x,s20=%x)",
                     cash_rd_u32(cbuf, 0x64), cash_rd_i32(cbuf, 0x68),
                     cash_rd_i32(sbuf, 0x30), cash_rd_i32(sbuf, 0x38),
                     cash_rd_u32(cbuf, 0x80), cash_rd_u32(sbuf, 0x20));
        }
        return 0;
    }
    if (kind == SCREEN_BUCKME) {
        if (!rd(ctrl_addr, cbuf, BM_CTRL_READ_LEN)) return 0;
        if (!rd(step_addr, sbuf, BM_STEP_READ_LEN)) return 0;
        if (cash_parse_buckme_ex(ctrl_addr, cbuf, step_addr, sbuf, ca->bm_ctrl, ca->bm_step, allow_skew, out))
            return 1;
        if (rej && rej_cap) {
            snprintf(rej, rej_cap, "bm(amt1=%d,amt2=%d,e0=%u,1e8=%u,1fc=%x,dc=%u)",
                     cash_rd_i32(cbuf, 0x1CC), cash_rd_i32(sbuf, 0x008),
                     cash_rd_u32(cbuf, 0x0E0), cash_rd_u32(cbuf, 0x1E8),
                     cash_rd_u32(cbuf, 0x1FC), cash_rd_u32(cbuf, 0x0DC));
        }
        return 0;
    }
    if (kind == SCREEN_STASH) {
        uint64_t cls_word = 0;
        if (!rd(ctrl_addr, &cls_word, 8)) return 0;
        if (!rd(ctrl_addr + STASH_TAIL_OFF, cbuf, STASH_TAIL_LEN)) return 0;
        if (cash_parse_stash(ctrl_addr, cls_word, cbuf, ca->stash_ctrl, out))
            return 1;
        if (rej && rej_cap) {
            snprintf(rej, rej_cap, "stash(s838=%u,s8a8=%u,s890=%u,amt=%d)",
                     cash_rd_u32(cbuf, 0x08u), cash_rd_u32(cbuf, 0x78u),
                     cash_rd_u32(cbuf, 0x60u), cash_rd_i32(cbuf, 0x64u));
        }
        return 0;
    }
    return 0;
}

static int scan_for_screen(const struct class_addrs *ca, struct cash_screen *out,
                           enum cash_screen_kind *prearm_out, int *stash_present_out,
                           char *rej, size_t rej_cap) {
    static unsigned char page[16384u];
    uint64_t atm_c[8];
    uint64_t bm_c[16];
    uint64_t bm_s[16];
    uint64_t stash_c[64];
    int n_atmc = 0, n_bmc = 0, n_bms = 0, n_stashc = 0;

    if (rej && rej_cap) rej[0] = 0;
    if (prearm_out) *prearm_out = SCREEN_NONE;
    if (stash_present_out) *stash_present_out = 0;

    for (uint64_t off = 0; off < ca->vm_size; off += sizeof page) {
        size_t todo = (size_t)((ca->vm_size - off < sizeof page) ? (ca->vm_size - off) : sizeof page);
        if (!rd(ca->vm_heap + off, page, todo)) continue;
        for (size_t i = 0; i + 8 <= todo; i += 8) {
            uint64_t v = cash_rd_u64(page, i);
            uint64_t addr = ca->vm_heap + off + (uint64_t)i;
            if (v == ca->atm_ctrl) {
                if (n_atmc < 8) atm_c[n_atmc++] = addr;
            } else if (v == ca->bm_ctrl) {
                if (n_bmc < 16) bm_c[n_bmc++] = addr;
            } else if (v == ca->bm_step) {
                if (n_bms < 16) bm_s[n_bms++] = addr;
            } else if (ca->stash_ctrl && v == ca->stash_ctrl) {
                if (n_stashc < 64) {
                    stash_c[n_stashc++] = addr;
                } else {
                    memmove(stash_c, stash_c + 1, 63 * sizeof stash_c[0]);
                    stash_c[63] = addr;
                }
            }
        }
    }

    if (prearm_out) {
        if (n_bmc > 0) *prearm_out = SCREEN_BUCKME;
        else if (n_atmc > 0) *prearm_out = SCREEN_ATM;
    }
    if (stash_present_out) {
        *stash_present_out = (n_stashc > 0) ? 1 : 0;
    }

    for (int i = n_atmc - 1; i >= 0; i--) {
        char *rb = (rej && !rej[0]) ? rej : NULL;
        if (try_read_screen_at(ca, SCREEN_ATM, atm_c[i], 0, 0, out, rb, rb ? rej_cap : 0))
            return 1;
    }
    for (int i = n_bmc - 1; i >= 0; i--) {
        for (int j = n_bms - 1; j >= 0; j--) {
            char *rb = (rej && !rej[0]) ? rej : NULL;
            if (try_read_screen_at(ca, SCREEN_BUCKME, bm_c[i], bm_s[j], 0, out, rb, rb ? rej_cap : 0))
                return 1;
        }
    }
    for (int i = n_stashc - 1; i >= 0; i--) {
        char *rb = (rej && !rej[0]) ? rej : NULL;
        if (try_read_screen_at(ca, SCREEN_STASH, stash_c[i], 0, 0, out, rb, rb ? rej_cap : 0))
            return 1;
    }
    if (rej && rej_cap && !rej[0] && (n_atmc || n_bmc || n_bms || n_stashc)) {
        snprintf(rej, rej_cap, "seen(atmc=%d,bmc=%d,bms=%d,stash=%d)", n_atmc, n_bmc, n_bms, n_stashc);
    }
    return 0;
}

int main(void) {
    (void)syscall(SYS_thr_set_name, -1, "hq-cash-control");
    mkdir(CASH_DATA, 0777);
    if (!acquire_single_instance()) return 1;

    log_rotate_open();
    L("HQ Cash Control " CASH_VERSION " started (http port %d)", CASH_HTTP_PORT);

    {
        pthread_t th;
        if (pthread_create(&th, NULL, http_thread, NULL) == 0)
            pthread_detach(th);
    }

    struct cash_cfg cfg;
    time_t cfg_mtime = 0;
    load_or_create_cfg(&cfg, &cfg_mtime, 1);
    if (cfg.startup_notify)
        ps5_notice("HQ Cash Control " CASH_VERSION, "ATM, BuckMe & Stash controls + keypad ready");

    for (;;) {
        if (poll_stop_request()) break;

        g_own_ready = 0;
        g_own_rva = 0;
        g_pid = find_game_pid(&g_mvfg_loader, &g_mvfg_auto, &g_fgng);
        if (g_pid <= 0) {
            update_status(-1, 0, SCREEN_NONE, g_mvfg_loader, g_mvfg_auto, g_fgng, 0, 0, 0, 0, "none");
            usleep(1000000);
            continue;
        }

        time_t attach_sec = time(NULL);
        update_status((int)g_pid, 0, SCREEN_NONE, g_mvfg_loader, g_mvfg_auto, g_fgng, 0, 0, 0, 0, "waiting");
        L("game: attached to eboot.bin pid=%d (mvfg_ldr=%d mvfg_auto=%d fgng=%d)",
          (int)g_pid, g_mvfg_loader, g_mvfg_auto, g_fgng);

        if (!wait_for_game_and_mvfg(attach_sec)) {
            g_pid = -1;
            usleep(500000);
            continue;
        }
        if (!ensure_own_block() || !install_pad_hook(&cfg)) {
            g_pid = -1;
            usleep(2000000);
            continue;
        }

        struct ime_ctx ime;
        memset(&ime, 0, sizeof ime);
        int sysui_ok = install_sysui_hook(0);
        uint64_t sysui_next_retry_ms = sysui_ok ? 0ULL : (now_ms() + 2000ULL);

        struct class_addrs ca;
        memset(&ca, 0, sizeof ca);
        for (int tries = 0; !poll_stop_request(); tries++) {
            int l = 0, a = 0, fg = 0;
            if (find_game_pid(&l, &a, &fg) != g_pid) break;
            struct cash_ctrl st_c;
            if (rd(cash_ctrl_addr(), &st_c, sizeof st_c) && st_c.magic == CASH_MAGIC)
                update_status((int)g_pid, 0, SCREEN_NONE, l, a, fg, ime.ready, g_own_rva,
                              st_c.total_calls, st_c.total_pulses, "resolving");
            else
                update_status((int)g_pid, 0, SCREEN_NONE, l, a, fg, ime.ready, g_own_rva,
                              0, 0, "ctrl_lost");
            if (resolve_classes(&ca, tries == 0)) break;
            usleep(500000);
        }
        if (!ca.atm_ctrl) {
            g_pid = -1;
            continue;
        }

        struct prompt_mgr pm;
        prompts_init(&pm);
        struct cash_ctrl init_c;
        if (cfg.enable_keypad &&
            rd(cash_ctrl_addr(), &init_c, sizeof init_c) &&
            init_c.magic == CASH_MAGIC && init_c.total_calls > 0) {
            (void)ime_setup(&ime, 1);
        }
        prompts_apply_static(&pm, &cfg, ime.ready && cfg.enable_keypad);
        uint64_t ime_next_retry_ms = 0;
        int ime_fail_logged = 0;

        struct cash_screen active_scr;
        memset(&active_scr, 0, sizeof active_scr);
        struct cash_repeater rep;
        cash_repeater_reset(&rep);

        int is_active = 0;
        int miss_count = 0;
        int health_ticks = 0;
        uint64_t last_pulse_done_ms = 0;
        int pulse_was_busy = 0;
        int ime_open = 0;
        int ime_has_pending = 0;
        int32_t ime_pending_amt = 0;
        int ime_pending_tries = 0;
        int ime_wait_release = 0;
        int tri_was_down = 0;
        uint64_t ime_last_poll_ms = 0;
        uint64_t ime_closed_ms = 0;
        uint64_t ime_apply_after_ms = 0;
        uint64_t ime_last_try_ms = 0;
        uint64_t ime_apply_deadline_ms = 0;
        uint64_t ime_cooldown_until = 0;

        for (;;) {
            if (poll_stop_request()) {
                if (ime_open) {
                    int64_t dummy = 0;
                    if (ime.fn_abort) (void)game_rpc(ime.fn_abort, 0ULL, 0ULL, &dummy);
                    if (ime.fn_term)  (void)game_rpc(ime.fn_term, 0ULL, 0ULL, &dummy);
                    ime_open = 0;
                }
                ime_has_pending = 0;
                set_ctrl_clear_sysui(0u);
                set_ctrl_pulse_reads(1u);
                prompts_restore_all(&pm);
                set_ctrl_active(0, BTN_MASK_DEFAULT, (uint8_t)cfg.lock_lstick);
                goto exit_clean;
            }

            int keypad_on = ime.ready && cfg.enable_keypad;

            if (!is_active) {
                int mv_l = 0, mv_a = 0, fg = 0;
                if (find_game_pid(&mv_l, &mv_a, &fg) != g_pid) {
                    L("game: process ended");
                    g_pid = -1;
                    break;
                }
                g_fgng = fg;
                if (load_or_create_cfg(&cfg, &cfg_mtime, 0)) {
                    keypad_on = ime.ready && cfg.enable_keypad;
                    prompts_apply_static(&pm, &cfg, keypad_on);
                }

                uint64_t now = now_ms();
                if (!sysui_ok && now >= sysui_next_retry_ms) {
                    sysui_ok = install_sysui_hook(1);
                    if (!sysui_ok) sysui_next_retry_ms = now + 2000ULL;
                }

                struct cash_ctrl st_c;
                int have_ctrl = rd(cash_ctrl_addr(), &st_c, sizeof st_c) && st_c.magic == CASH_MAGIC;

                if (!ime.ready && cfg.enable_keypad && have_ctrl && st_c.total_calls > 0) {
                    if (now >= ime_next_retry_ms) {
                        if (ime_setup(&ime, !ime_fail_logged)) {
                            keypad_on = 1;
                            prompts_apply_static(&pm, &cfg, keypad_on);
                            update_status((int)g_pid, 0, SCREEN_NONE, mv_l, mv_a, fg, ime.ready,
                                          g_own_rva, st_c.total_calls, st_c.total_pulses, "none");
                        } else {
                            ime_fail_logged = 1;
                            ime_next_retry_ms = now + 2000ULL;
                        }
                    }
                }

                if (++health_ticks >= 8) {
                    health_ticks = 0;
                    uint64_t cur_got = 0;
                    if (rd(CASH_GAME_BASE + CASH_PAD_GOT_RVA, &cur_got, 8) &&
                        cur_got >= 0x800000000ULL) {
                        L("hook: GOT reset to raw .sprx 0x%llx; re-chaining", (unsigned long long)cur_got);
                        (void)install_pad_hook(&cfg);
                    }
                    uint64_t cur_heap = 0;
                    int heap_ok = rd(CASH_GAME_BASE + VM_HEAP_PTR_RVA, &cur_heap, 8) && cur_heap == ca.vm_heap;
                    int cls_ok  = check_class_hash(ca.atm_ctrl, HASH1_ATM_CTRL, HASH2_ATM_CTRL) &&
                                  (!ca.stash_ctrl || check_class_hash(ca.stash_ctrl, HASH1_STASH, HASH2_STASH));
                    if (!heap_ok || !cls_ok) {
                        L("vm: module/heap moved (save load/reload); re-resolving...");
                        struct class_addrs fresh;
                        if (resolve_classes(&fresh, 0)) {
                            ca = fresh;
                        } else {
                            update_status((int)g_pid, 0, SCREEN_NONE, mv_l, mv_a, fg, ime.ready,
                                          g_own_rva, have_ctrl ? st_c.total_calls : 0,
                                          have_ctrl ? st_c.total_pulses : 0,
                                          have_ctrl ? "re-resolving" : "ctrl_lost");
                            usleep(400000);
                            continue;
                        }
                    }
                }

                struct cash_screen found;
                enum cash_screen_kind prearm = SCREEN_NONE;
                int stash_present = 0;
                char rej[160];
                if (scan_for_screen(&ca, &found, &prearm, &stash_present, rej, sizeof rej)) {
                    active_scr = found;
                    is_active = 1;
                    miss_count = 0;
                    last_pulse_done_ms = 0;
                    pulse_was_busy = 0;
                    ime_open = 0;
                    ime_has_pending = 0;
                    ime_wait_release = 0;
                    tri_was_down = 0;
                    cash_repeater_reset(&rep);
                    prompts_set_stash(&pm, found.kind == SCREEN_STASH, &cfg, keypad_on);
                    prompts_set_adjust(&pm, found.kind, &cfg, keypad_on);
                    set_ctrl_pulse_reads(1u);
                    set_ctrl_active(1, active_mask_for_screen(found.kind, keypad_on), (uint8_t)cfg.lock_lstick);
                    update_status((int)g_pid, 1, (int)found.kind, mv_l, mv_a, fg, ime.ready,
                                  g_own_rva, have_ctrl ? st_c.total_calls : 0,
                                  have_ctrl ? st_c.total_pulses : 0,
                                  have_ctrl ? "none" : "ctrl_lost");
                    L("screen: %s opened (amt=%d, range=%d..%d, base=%d)",
                      found.kind == SCREEN_BUCKME ? "BuckMe"
                      : found.kind == SCREEN_STASH ? (found.atm_mode == 1 ? "Jason's Stash Withdraw" : "Jason's Stash Deposit")
                      : (found.atm_mode == 2 ? "ATM Deposit" : "ATM Withdraw"),
                      (int)found.amount, (int)found.min_val, (int)found.max_val, (int)found.base_unit);
                } else {
                    prompts_set_stash(&pm, stash_present, &cfg, keypad_on);
                    prompts_set_adjust(&pm, prearm, &cfg, keypad_on);
                    update_status((int)g_pid, 0, SCREEN_NONE, mv_l, mv_a, fg, ime.ready,
                                  g_own_rva, have_ctrl ? st_c.total_calls : 0,
                                  have_ctrl ? st_c.total_pulses : 0,
                                  have_ctrl ? (rej[0] ? rej : "none") : "ctrl_lost");
                    usleep(120000);
                }
                continue;
            }

            struct cash_screen live;
            if (!try_read_screen_at(&ca, active_scr.kind, active_scr.ctrl_addr, active_scr.step_addr, 1, &live, NULL, 0)) {
                if (++miss_count < 5) {
                    usleep(4000);
                    continue;
                }
                if (ime_open) {
                    int64_t dummy = 0;
                    if (ime.fn_abort) (void)game_rpc(ime.fn_abort, 0ULL, 0ULL, &dummy);
                    if (ime.fn_term)  (void)game_rpc(ime.fn_term, 0ULL, 0ULL, &dummy);
                    ime_open = 0;
                }
                ime_has_pending = 0;
                ime_wait_release = 0;
                set_ctrl_clear_sysui(0u);
                set_ctrl_pulse_reads(1u);
                prompts_set_stash(&pm, 0, &cfg, 0);
                prompts_set_adjust(&pm, SCREEN_NONE, &cfg, 0);
                set_ctrl_active(0, BTN_MASK_DEFAULT, (uint8_t)cfg.lock_lstick);
                is_active = 0;
                miss_count = 0;
                health_ticks = 8;
                cash_repeater_reset(&rep);
                L("screen: %s closed",
                  active_scr.kind == SCREEN_ATM ? "ATM"
                  : active_scr.kind == SCREEN_BUCKME ? "BuckMe" : "Jason's Stash");
                usleep(80000);
                continue;
            }
            miss_count = 0;

            struct cash_ctrl ctrl;
            if (!rd(cash_ctrl_addr(), &ctrl, sizeof ctrl) || ctrl.magic != CASH_MAGIC) {
                is_active = 0;
                miss_count = 0;
                continue;
            }
            update_status((int)g_pid, 1, (int)live.kind, g_mvfg_loader, g_mvfg_auto, g_fgng,
                          ime.ready, g_own_rva, ctrl.total_calls, ctrl.total_pulses, "none");

            uint64_t t = now_ms();
            int pulse_busy = (ctrl.pulse_req != ctrl.pulse_ack) || (ctrl.pulse_left > 0);
            if (pulse_was_busy && !pulse_busy) {
                last_pulse_done_ms = t;
            }
            pulse_was_busy = pulse_busy;

            int tri_down = (ctrl.raw_buttons & BTN_TRIANGLE) != 0;
            int tri_pressed = tri_down && !tri_was_down;
            tri_was_down = tri_down;

            if (ime_open) {
                if (t - ime_last_poll_ms >= 8ULL) {
                    ime_last_poll_ms = t;
                    int64_t st = -1;
                    int st_ok = game_rpc(ime.fn_get_status, 0ULL, 0ULL, &st);
                    if (!st_ok || st == CASH_IME_STATUS_FINISHED || st == CASH_IME_STATUS_NONE) {
                        struct cash_ime_mem mem;
                        memset(&mem, 0, sizeof mem);
                        int64_t rrc = -1, trc = -1;
                        (void)game_rpc(ime.fn_get_result, ime.remote_mem + offsetof(struct cash_ime_mem, result), 0ULL, &rrc);
                        int mem_ok = rd(ime.remote_mem, &mem, sizeof mem);
                        (void)game_rpc(ime.fn_term, 0ULL, 0ULL, &trc);

                        ime_open = 0;
                        ime_closed_ms = now_ms();

                        char asc[32];
                        cash_utf16_to_ascii(asc, sizeof asc, mem.input_buf, sizeof mem.input_buf / sizeof mem.input_buf[0]);
                        L("ime: closed status=%lld end=%u text=\"%s\" rrc=0x%x trc=0x%x",
                          (long long)st, (unsigned)mem.result.endstatus, asc,
                          (unsigned)(uint32_t)rrc, (unsigned)(uint32_t)trc);

                        int32_t typed = 0;
                        if (mem_ok && mem.result.endstatus == CASH_IME_END_OK &&
                            cash_ime_parse_amount(mem.input_buf, sizeof mem.input_buf / sizeof mem.input_buf[0],
                                                  live.min_val, live.max_val, &typed)) {
                            set_ctrl_mask(BTN_MASK_ALL_CLEAR, 1);
                            set_ctrl_clear_sysui(1u);
                            set_ctrl_pulse_reads(2u);
                            ime_has_pending = 1;
                            ime_pending_amt = typed;
                            ime_pending_tries = 0;
                            ime_apply_after_ms = ime_closed_ms;
                            ime_last_try_ms = 0;
                            ime_apply_deadline_ms = ime_closed_ms + 2000ULL;
                        } else {
                            set_ctrl_clear_sysui(0u);
                            ime_wait_release = 1;
                            ime_cooldown_until = ime_closed_ms + 180ULL;
                        }
                    }
                }
                usleep(4000);
                continue;
            }

            if (ime_has_pending) {
                int hit_bound = (ime_pending_tries > 0) &&
                                ((ime_pending_amt > live.amount && !live.can_inc) ||
                                 (ime_pending_amt < live.amount && !live.can_dec));
                if (live.amount == ime_pending_amt || hit_bound) {
                    set_ctrl_clear_sysui(0u);
                    set_ctrl_pulse_reads(1u);
                    L("ime: landed on $%d (want=$%d tries=%d dt=%llums)",
                      (int)live.amount, (int)ime_pending_amt, ime_pending_tries,
                      (unsigned long long)(t - ime_closed_ms));
                    ime_has_pending = 0;
                    ime_wait_release = 1;
                    ime_cooldown_until = t + 60ULL;
                } else if (t >= ime_apply_deadline_ms) {
                    set_ctrl_clear_sysui(0u);
                    set_ctrl_pulse_reads(1u);
                    L("ime: apply timeout (want=$%d cur=$%d dt=%llums)",
                      (int)ime_pending_amt, (int)live.amount, (unsigned long long)(t - ime_closed_ms));
                    ime_has_pending = 0;
                    ime_wait_release = 1;
                    ime_cooldown_until = t + 60ULL;
                } else if (t >= ime_apply_after_ms && !pulse_busy &&
                           (ime_last_try_ms == 0 || t - ime_last_try_ms >= 16ULL)) {
                    ime_pending_tries++;
                    ime_last_try_ms = t;
                    L("ime: applying typed amount $%d (cur=$%d try=%d)",
                      (int)ime_pending_amt, (int)live.amount, ime_pending_tries);
                    apply_amount_delta(&live, &ctrl, ime_pending_amt - live.amount, &pulse_was_busy);
                }
                usleep(4000);
                continue;
            }

            if (ime_wait_release) {
                int all_up = (ctrl.raw_buttons == 0 &&
                              (int)ctrl.raw_l2 < cfg.trigger_release &&
                              (int)ctrl.raw_r2 < cfg.trigger_release);
                if ((all_up && t + 30ULL >= ime_cooldown_until) || t >= ime_cooldown_until) {
                    ime_wait_release = 0;
                    set_ctrl_pulse_reads(1u);
                    cash_repeater_reset(&rep);
                    set_ctrl_mask(active_mask_for_screen(live.kind, keypad_on), (uint8_t)cfg.lock_lstick);
                }
                usleep(4000);
                continue;
            }

            if ((live.kind == SCREEN_ATM || live.kind == SCREEN_STASH) && keypad_on && tri_pressed && !pulse_busy) {
                if (live.kind == SCREEN_ATM) {
                    set_ctrl_mask(BTN_MASK_ALL_CLEAR, 1);
                    set_ctrl_clear_sysui(1u);
                } else {
                    set_ctrl_mask(BTN_MASK_ALL, 1);
                }
                struct cash_ime_mem mem;
                cash_ime_build_param(&mem, ime.remote_mem, ime.user_id,
                                     live.kind, live.atm_mode, live.min_val, live.max_val);
                int64_t irc = -1;
                int ok = wr(ime.remote_mem, &mem, sizeof mem) &&
                         game_rpc(ime.fn_init, ime.remote_mem + offsetof(struct cash_ime_mem, param), 0ULL, &irc);
                L("ime: open ok=%d rc=0x%x (kind=%d mode=%d range=%d..%d)",
                  ok, (unsigned)(uint32_t)irc, (int)live.kind, live.atm_mode, (int)live.min_val, (int)live.max_val);
                if (ok && (int32_t)irc == 0) {
                    ime_open = 1;
                    ime_last_poll_ms = t;
                    cash_repeater_reset(&rep);
                } else {
                    set_ctrl_clear_sysui(0u);
                    set_ctrl_mask(active_mask_for_screen(live.kind, keypad_on), (uint8_t)cfg.lock_lstick);
                }
                usleep(4000);
                continue;
            }

            int is_stash = (live.kind == SCREEN_STASH);
            int can_fire = !pulse_busy && (last_pulse_done_ms == 0 || t - last_pulse_done_ms >= 35ULL);
            int tier = 0;
            if (can_fire) {
                tier = cash_repeater_tick_ex(&rep, &cfg, ctrl.raw_buttons, ctrl.raw_l2, ctrl.raw_r2, t, is_stash);
            } else if (ctrl.raw_buttons == 0 &&
                       (int)ctrl.raw_l2 < cfg.trigger_release &&
                       (int)ctrl.raw_r2 < cfg.trigger_release) {
                (void)cash_repeater_tick_ex(&rep, &cfg, 0, 0, 0, t, is_stash);
            }

            if (tier != 0) {
                int32_t delta = cash_step_for_tier(&cfg, live.kind == SCREEN_BUCKME, tier);
                apply_amount_delta(&live, &ctrl, delta, &pulse_was_busy);
            }
            usleep(4000);
        }
    }

exit_clean:
    L("HQ Cash Control stopped");
    pthread_mutex_lock(&g_log_mx);
    if (g_log) { fclose(g_log); g_log = NULL; }
    pthread_mutex_unlock(&g_log_mx);
    if (g_http_srv >= 0) {
        int s = g_http_srv;
        g_http_srv = -1;
        close(s);
    }
    if (g_lock_sock >= 0) close(g_lock_sock);
    klock_hold();
    return 0;
}
