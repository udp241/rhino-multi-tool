#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netdb.h>
#include <netinet/ip_icmp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <gtk/gtk.h>

#define APP_TITLE       "Rhino's Multi Tool v12.2"
#define APP_WIDTH       1160
#define APP_HEIGHT      740
#define MIN_WIDTH       760
#define MIN_HEIGHT      480
#define SIDEBAR_WIDTH   216
#define SIDEBAR_THRESHOLD 960
#define NUM_TOOLS       6
#define NUM_THEMES      6
#define MAX_OUTPUT      65000
#define MAX_PROBES      500
#define PING_HISTORY    100
#define GLOW_CYCLE_MS   1800
#define GLOW_TICK_MS    50

#define RGB(r, g, b) ((r) << 16 | (g) << 8 | (b))

enum { SCAN, TCP, ICMP, DNS, ISP, UPSTREAM };
enum { BTN_RUN = NUM_TOOLS, BTN_STOP, BTN_CLEAR, BTN_EXPORT, BTN_PRESET, BTN_SETTINGS, NUM_BTNS };

typedef struct {
    int nTheme, nPortTimeout, nPingTimeout, nScanDelay;
    gboolean bShowGraph, bShowHistory, bSoundOnComplete;
    gboolean bToolVisible[NUM_TOOLS];
} Settings;

static const Settings g_Defaults = {3, 500, 1000, 15, TRUE, TRUE, FALSE, {TRUE, TRUE, TRUE, TRUE, TRUE, TRUE}};
static Settings g_Settings;

typedef struct {
    int x, y, w, h;
    gboolean maximized, hasPos, valid;
} WinState;

static WinState g_WinState;

typedef struct { int accent, accentLt, btnSel, progFg, progGlow, graphLine, liveBg, titleBar; } Theme;
static const Theme g_Themes[NUM_THEMES] = {
    {RGB(150,28,42), RGB(210,55,75), RGB(105,25,40), RGB(155,38,58), RGB(215,58,78), RGB(195,55,75), RGB(28,10,18), RGB(44,12,20)},
    {RGB(28,80,150), RGB(55,120,210), RGB(25,60,105), RGB(38,90,155), RGB(58,120,215), RGB(55,120,195), RGB(10,16,30), RGB(14,24,48)},
    {RGB(28,130,60), RGB(55,180,85), RGB(25,90,45), RGB(38,130,68), RGB(58,180,98), RGB(55,160,85), RGB(10,24,16), RGB(14,38,22)},
    {RGB(138,43,226), RGB(168,85,247), RGB(76,36,126), RGB(138,43,226), RGB(168,85,247), RGB(168,85,247), RGB(24,15,38), RGB(24,14,38)},
    {RGB(180,80,20), RGB(220,120,40), RGB(130,60,20), RGB(180,90,30), RGB(220,130,50), RGB(200,100,40), RGB(28,14,8), RGB(46,20,10)},
    {RGB(20,130,150), RGB(40,180,200), RGB(18,100,115), RGB(30,140,160), RGB(50,190,210), RGB(40,170,190), RGB(8,22,28), RGB(12,38,46)}
};
#define T g_Themes[g_Settings.nTheme]

#define C_BG            RGB(13,9,20)
#define C_PANEL         RGB(22,16,32)
#define C_BTN_RUN       RGB(22,128,72)
#define C_BTN_RUN_LT    RGB(34,168,96)
#define C_BTN_STOP      RGB(156,36,48)
#define C_BTN_NORM      RGB(34,25,50)
#define C_TEXT          RGB(244,240,250)
#define C_TEXT_DIM      RGB(142,132,160)
#define C_TEXT_LIVE     RGB(255,215,75)
#define C_TEXT_RUN      RGB(95,255,125)
#define C_TEXT_CYAN     RGB(96,216,255)
#define C_TEXT_OK       RGB(80,224,132)
#define C_PROG_BG       RGB(28,20,42)
#define C_STAT_BG       RGB(27,20,40)
#define C_STAT_BD       RGB(54,40,76)
#define C_GRAPH_BG      RGB(16,11,24)
#define C_GRAPH_GRID    RGB(42,31,60)
#define C_QUAL_LOW      RGB(225,75,85)
#define C_QUAL_MED      RGB(230,185,65)
#define C_QUAL_HIGH     RGB(72,220,120)
#define C_HIDDEN_BG     RGB(20,14,30)
#define C_HIDDEN_TEXT   RGB(122,110,142)

/* colour codes inside the output text */
#define CC "\x01" "C"
#define CY "\x01" "Y"
#define CG "\x01" "G"
#define CR "\x01" "R"
#define CB "\x01" "B"
#define CM "\x01" "M"
#define CO "\x01" "O"
#define CD "\x01" "D"
#define CW "\x01" "W"

static const struct { const char *code, *color; } g_TextColors[] = {
    {"W", "#f8f4fc"}, {"D", "#8c8c96"}, {"C", "#64dcf0"}, {"Y", "#ffd74b"}, {"G", "#5fff7d"},
    {"R", "#ff6464"}, {"B", "#64aaff"}, {"M", "#c88cff"}, {"O", "#ffaf64"}
};

typedef struct {
    gboolean bRunning, bRedraw;
    GCancellable *stop;
    GString *output;
    gsize nShown;                       /* how much of it is on screen */
    char szLive[256], szTarget[256], szResolvedIP[64];
    int nPort1, nPort2, nRunState;
    int nProgress, nOpenPorts, nScanned, nTotal, nPingSeq, nPingOK, nUpstreamOK, nUpstreamTotal;
    double dLastPing, dMinPing, dMaxPing, dAvgPing, dJitter, dSpeed, dProgress;
    double dStartMs, dElapsedMs;
} ToolState;

static GtkWidget *g_hWnd, *g_hSettings, *g_hBtns[NUM_BTNS], *g_hHost, *g_hPort, *g_hPort2;
static GtkWidget *g_hLblHost, *g_hLblPort, *g_hLblPort2, *g_hOutput, *g_hScroll, *g_hProgress, *g_hLive;
static GtkWidget *g_hStats, *g_hActivity, *g_hGraph, *g_hQuality, *g_hJitter, *g_hSysInfo, *g_hHistory;
static GtkAllocation g_Area;

static GMutex g_cs;                     /* everything the tool threads touch */
static ToolState g_Tools[NUM_TOOLS];
static guint g_nRefresh;
static double g_dPingHist[PING_HISTORY];
static int g_nPingIdx;
static struct { char time[16], target[16]; } g_History[5];
static int g_nHistoryCount;

static int g_nTool;
static char g_szLocalIP[64] = "???", g_szGateway[64] = "???", g_szDNS[64] = "???";
static gboolean g_bSysInfoRevealed;

static const char *g_szTools[] = {"Port Scan", "TCP Ping", "ICMP Ping", "DNS", "ISP / Geo", "Upstream"};
static GdkPixbuf *g_Logo;
static GdkRectangle g_CtrlCard, g_OutCard, g_StatusCard;
static const char *g_szThemes[] = {"Red", "Blue", "Green", "Purple", "Orange", "Cyan"};
static const struct { const char *name; int start, end; } g_Presets[] = {
    {"Common", 1, 1024}, {"Web", 80, 8443}, {"DB", 3306, 5432}, {"Full", 1, 65535}, {"Top100", 1, 100}, {"SSH", 20, 22}
};

__asm__(".pushsection .rodata\n"
        "g_Icon: .incbin \"rhino_preview.png\"\n"
        "g_IconEnd: .byte 0\n"
        ".popsection\n");
extern const guint8 g_Icon[] __asm__("g_Icon"), g_IconEnd[] __asm__("g_IconEnd");

static gboolean OnRefresh(gpointer data);

/* call with g_cs held */
static void Refresh(void) {
    if (!g_nRefresh) g_nRefresh = g_idle_add(OnRefresh, NULL);
}

static void Tool_Append(ToolState *ts, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    g_mutex_lock(&g_cs);
    g_string_append_vprintf(ts->output, fmt, ap);
    if (ts->output->len > MAX_OUTPUT) {
        const char *line = strchr(ts->output->str + MAX_OUTPUT / 4, '\n');
        g_string_erase(ts->output, 0, line + 1 - ts->output->str);
        ts->bRedraw = TRUE;
    }
    Refresh();
    g_mutex_unlock(&g_cs);
    va_end(ap);
}

static void Tool_Live(ToolState *ts, int progress, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    g_mutex_lock(&g_cs);
    vsnprintf(ts->szLive, sizeof(ts->szLive), fmt, ap);
    if (progress >= 0) ts->nProgress = progress;
    Refresh();
    g_mutex_unlock(&g_cs);
    va_end(ap);
}

static ToolState GetTool(int t) {
    g_mutex_lock(&g_cs);
    ToolState ts = g_Tools[t];
    g_mutex_unlock(&g_cs);
    return ts;
}

static Settings GetSettings(void) {
    g_mutex_lock(&g_cs);
    Settings s = g_Settings;
    g_mutex_unlock(&g_cs);
    return s;
}

static void AddHistory(const char *target) {
    time_t now = time(NULL);
    struct tm tm;
    g_mutex_lock(&g_cs);
    memmove(g_History + 1, g_History, sizeof(g_History) - sizeof(g_History[0]));
    if (g_nHistoryCount < G_N_ELEMENTS(g_History)) g_nHistoryCount++;
    strftime(g_History[0].time, sizeof(g_History[0].time), "%H:%M:%S", localtime_r(&now, &tm));
    snprintf(g_History[0].target, sizeof(g_History[0].target), "%.12s", target);
    g_mutex_unlock(&g_cs);
}

static void AddPingHist(double p) {
    g_mutex_lock(&g_cs);
    g_dPingHist[g_nPingIdx] = p;
    g_nPingIdx = (g_nPingIdx + 1) % PING_HISTORY;
    g_mutex_unlock(&g_cs);
}

static gboolean Beep(gpointer data) {
    static const char *const players[] = {"pw-play", "paplay", NULL};
    char *cmd = NULL;
    for (int i = 0; players[i] && !cmd; i++) {
        char *path = g_find_program_in_path(players[i]);
        if (path) cmd = g_strdup_printf("%s /usr/share/sounds/freedesktop/stereo/complete.oga", path);
        g_free(path);
    }
    if (!cmd || !g_spawn_command_line_async(cmd, NULL)) gdk_display_beep(gdk_display_get_default());
    g_free(cmd);
    return G_SOURCE_REMOVE;
}

/* the last thing every tool does */
static gpointer Finish(ToolState *ts, gboolean ok) {
    gboolean stopped = g_cancellable_is_cancelled(ts->stop);
    if (!ok && stopped) Tool_Append(ts, CD "  Stopped" CW "\n");
    g_mutex_lock(&g_cs);
    if (!ok && *ts->szLive) strcpy(ts->szLive, stopped ? "Stopped" : "Failed");
    ts->bRunning = FALSE;
    ts->nRunState = stopped ? 3 : 2;
    if (ts->dStartMs > 0) ts->dElapsedMs = (g_get_monotonic_time() / 1000.0) - ts->dStartMs;
    ts->bRedraw = TRUE;
    if (ok && g_Settings.bSoundOnComplete) g_idle_add(Beep, NULL);
    Refresh();
    g_mutex_unlock(&g_cs);
    return NULL;
}

static gboolean Stopped(ToolState *ts) {
    return g_cancellable_is_cancelled(ts->stop);
}

static void Pause(ToolState *ts, int ms) {
    GPollFD fd;
    if (g_cancellable_make_pollfd(ts->stop, &fd)) {
        g_poll(&fd, 1, ms);
        g_cancellable_release_fd(ts->stop);
    }
}

static double Now(void) {
    return g_get_monotonic_time() / 1000.0;
}

static void CleanHost(const char *in, char *c, int sz) {
    const char *p = in + strspn(in, " ");
    if (g_str_has_prefix(p, "https://")) p += 8;
    else if (g_str_has_prefix(p, "http://")) p += 7;
    if (g_str_has_prefix(p, "www.")) p += 4;
    g_strlcpy(c, p, sz);
    c[strcspn(c, "/")] = 0;
    if (c[0] == '[') {
        c[strcspn(c, "]")] = 0;
        memmove(c, c + 1, strlen(c));
    } else {
        char *s = strchr(c, ':');
        if (s && !strchr(s + 1, ':')) *s = 0;
    }
    g_strstrip(c);
}

static gboolean Resolve(ToolState *ts, char *ip, int sz) {
    GResolver *r = g_resolver_get_default();
    GList *list = g_resolver_lookup_by_name_with_flags(r, ts->szTarget, G_RESOLVER_NAME_LOOKUP_FLAGS_IPV4_ONLY, ts->stop, NULL);
    g_object_unref(r);
    if (!list) return FALSE;
    char *s = g_inet_address_to_string(list->data);
    g_strlcpy(ip, s, sz);
    g_mutex_lock(&g_cs);
    g_strlcpy(ts->szResolvedIP, s, sizeof(ts->szResolvedIP));
    g_mutex_unlock(&g_cs);
    g_free(s);
    g_resolver_free_addresses(list);
    return TRUE;
}

static gboolean GetTarget(ToolState *ts, const char *what, char *ip, int sz) {
    if (!*ts->szTarget) {
        Tool_Append(ts, CR "  [!] Enter %s" CW "\n", what);
        return FALSE;
    }
    if (ip && !Resolve(ts, ip, sz)) {
        if (!Stopped(ts)) Tool_Append(ts, CR "  [!] DNS resolution failed" CW "\n");
        return FALSE;
    }
    return TRUE;
}

static void Banner(ToolState *ts, const char *title) {
    int pad = 62 - strlen(title);
    Tool_Append(ts, "\n" CC "  ****************************************************************\n"
                CC "  *" CW "%*s%s%*s" CC "*\n"
                CC "  ****************************************************************" CW "\n",
                pad / 2, "", title, pad - pad / 2, "");
}

static const char *SvcName(int p) {
    switch (p) {
        case 21: return "FTP"; case 22: return "SSH"; case 23: return "TELNET"; case 25: return "SMTP";
        case 53: return "DNS"; case 80: return "HTTP"; case 110: return "POP3"; case 143: return "IMAP";
        case 443: return "HTTPS"; case 445: return "SMB"; case 993: return "IMAPS"; case 995: return "POP3S";
        case 1433: return "MSSQL"; case 1521: return "ORACLE"; case 3306: return "MYSQL"; case 3389: return "RDP";
        case 5432: return "PGSQL"; case 5900: return "VNC"; case 6379: return "REDIS"; case 8080: return "HTTP-ALT";
        case 8443: return "HTTPS-ALT"; case 27017: return "MONGODB"; default: return NULL;
    }
}

static int StartConnect(const char *ip, int port) {
    struct sockaddr_in sa = {.sin_family = AF_INET, .sin_port = htons(port)};
    int s = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    inet_pton(AF_INET, ip, &sa.sin_addr);
    if (s >= 0 && connect(s, (struct sockaddr *)&sa, sizeof(sa)) < 0 && errno != EINPROGRESS) {
        close(s);
        return -1;
    }
    return s;
}

static gboolean Connected(int s) {
    int err = 0;
    socklen_t len = sizeof(err);
    return getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0;
}

static gpointer PortScanThread(gpointer data) {
    ToolState *ts = data;
    struct pollfd fds[MAX_PROBES];
    struct { int port; double deadline; } probes[MAX_PROBES];
    int p1 = CLAMP(ts->nPort1, 1, 65535), p2 = ts->nPort2 < 1 ? 1024 : MIN(ts->nPort2, 65535);
    int n = 0, scanned = 0, open = 0;
    char ip[64];
    Settings s = GetSettings();

    if (p2 < p1) { int x = p1; p1 = p2; p2 = x; }
    if (!GetTarget(ts, "target", ip, sizeof(ip))) return Finish(ts, FALSE);

    Banner(ts, "Rhino's Port Scanner");
    Tool_Append(ts, "\n  Target: " CY "%s" CW "\n", ts->szTarget);
    Tool_Append(ts, "  IP: " CY "%s" CW " | Ports: " CY "%d-%d" CW " | Timeout: " CB "%dms" CW " | Rate: " CB "%dms" CW "\n\n",
                ip, p1, p2, s.nPortTimeout, s.nScanDelay);

    int port = p1, total = p2 - p1 + 1;
    double start = Now(), next = start, lastUi = 0;
    while ((port <= p2 || n) && !Stopped(ts)) {
        double now = Now(), wake = now + 100;
        while (port <= p2 && n < MAX_PROBES && (s.nScanDelay == 0 || now >= next)) {
            fds[n].fd = StartConnect(ip, port);
            fds[n].events = POLLOUT;
            fds[n].revents = 0;
            if (fds[n].fd >= 0) {
                probes[n].port = port;
                probes[n++].deadline = now + s.nPortTimeout;
            } else scanned++;
            port++;
            if (s.nScanDelay > 0) {
                next += s.nScanDelay;
                if (next < now - s.nScanDelay) next = now + s.nScanDelay;
            }
        }
        if (port <= p2 && s.nScanDelay > 0) wake = MIN(wake, next);
        for (int i = 0; i < n; i++) wake = MIN(wake, probes[i].deadline);
        poll(fds, n, MAX(0, (int)ceil(wake - now)));

        now = Now();
        for (int i = 0; i < n; i++) {
            if (!fds[i].revents && now < probes[i].deadline) continue;
            if (fds[i].revents && Connected(fds[i].fd)) {
                const char *svc = SvcName(probes[i].port);
                open++;
                Tool_Append(ts, "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW "%s%s%s\n", ip, probes[i].port,
                            svc ? " (" CM : "", svc ? svc : "", svc ? CW ")" : "");
            }
            close(fds[i].fd);
            scanned++;
            n--;
            fds[i] = fds[n];
            probes[i--] = probes[n];
        }

        g_mutex_lock(&g_cs);
        ts->nScanned = scanned; ts->nOpenPorts = open; ts->nTotal = total;
        ts->dSpeed = now > start ? scanned * 1000.0 / (now - start) : 0;
        ts->dProgress = (double)scanned / total;
        g_mutex_unlock(&g_cs);
        if (now - lastUi >= 50.0) {
            lastUi = now;
            if (port <= p2) Tool_Live(ts, -1, "[Scan] -> Trying %s | %d  (%d/%d, %d open)", ip, port, scanned, total, open);
            else Tool_Live(ts, -1, "Waiting... %d/%d scanned", scanned, total);
        }
    }
    while (n) close(fds[--n].fd);

    Tool_Append(ts, "\n" CD "  ----------------------------------------" CW "\n");
    Tool_Append(ts, "  " CC "%s" CW " " CY "%d" CW " scanned, " CG "%d" CW " open, " CO "%.2fs" CW "\n",
                Stopped(ts) ? "Scan Stopped!" : "Scan Complete!", scanned, open, (Now() - start) / 1000);
    AddHistory(ts->szTarget);
    Tool_Live(ts, -1, Stopped(ts) ? "Stopped" : "Complete");
    return Finish(ts, TRUE);
}

/* both of these return the time in ms, or -1 */
static double TcpPing(const char *ip, int port, int timeout) {
    double t1 = Now(), ms = -1;
    struct pollfd fd = {StartConnect(ip, port), POLLOUT, 0};
    if (fd.fd < 0) return -1;
    if (poll(&fd, 1, timeout) > 0) {
        ms = Now() - t1;
        if (!Connected(fd.fd)) ms = -1;
    }
    close(fd.fd);
    return ms;
}

static double IcmpPing(int s, int seq, int timeout, int *ttl) {
    struct { struct icmphdr h; char data[32]; } out = {.h.type = ICMP_ECHO}, in;
    char ctl[64];
    struct iovec iov = {&in, sizeof(in)};
    double t1 = Now(), left;

    out.h.un.echo.sequence = htons(seq);
    snprintf(out.data, sizeof(out.data), "RhinoPing %d %d", (int)getpid(), seq);
    if (send(s, &out, sizeof(out), 0) < 0) return -1;
    while ((left = t1 + timeout - Now()) > 0) {
        struct pollfd fd = {s, POLLIN, 0};
        struct msghdr msg = {.msg_iov = &iov, .msg_iovlen = 1, .msg_control = ctl, .msg_controllen = sizeof(ctl)};
        if (poll(&fd, 1, (int)ceil(left)) <= 0) break;
        ssize_t n = recvmsg(s, &msg, 0);
        double ms = Now() - t1;
        if (n < 0) return -1;
        /* some NATs answer for dead hosts, so the payload has to match too */
        if (n != sizeof(in) || in.h.type != ICMP_ECHOREPLY || in.h.un.echo.sequence != out.h.un.echo.sequence ||
            memcmp(in.data, out.data, sizeof(in.data))) continue;
        for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c))
            if (c->cmsg_level == IPPROTO_IP && c->cmsg_type == IP_TTL) memcpy(ttl, CMSG_DATA(c), sizeof(int));
        return ms;
    }
    return -1;
}

static int OpenIcmp(const char *ip) {
    struct sockaddr_in sa = {.sin_family = AF_INET};
    int one = 1, s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_ICMP);
    inet_pton(AF_INET, ip, &sa.sin_addr);
    if (s < 0) return -1;
    setsockopt(s, IPPROTO_IP, IP_RECVTTL, &one, sizeof(one));
    connect(s, (struct sockaddr *)&sa, sizeof(sa));
    return s;
}

static gpointer PingThread(gpointer data) {
    ToolState *ts = data;
    gboolean tcp = ts == &g_Tools[TCP];
    int port = ts->nPort1 < 1 || ts->nPort1 > 65535 ? 80 : ts->nPort1, s = -1;
    int seq = 0, ok = 0, ttl = 0;
    double total = 0, last = -1, loss = 0;
    char ip[64], name[320] = "";

    if (!GetTarget(ts, "target", ip, sizeof(ip))) return Finish(ts, FALSE);
    if (!tcp && (s = OpenIcmp(ip)) < 0) {
        Tool_Append(ts, CR "  [!] ICMP init failed" CW CD " - this system doesn't let you ping, see the readme" CW "\n");
        return Finish(ts, FALSE);
    }

    if (strcmp(ts->szTarget, ip)) snprintf(name, sizeof(name), CY "%.200s" CW " [" CY "%s" CW "]", ts->szTarget, ip);
    else snprintf(name, sizeof(name), CY "%s" CW, ip);
    Banner(ts, tcp ? "Rhino's TCP Ping Tool" : "Rhino's ICMP Ping Tool");
    if (tcp) Tool_Append(ts, CD "    paping v1.5.5 - Copyright (c) 2026 @rhino241" CW "\n\n  Connecting to %s on TCP " CY "%d" CW ":\n\n", name, port);
    else Tool_Append(ts, CD "    icmp v1.0 - Copyright (c) 2026 @rhino241" CW "\n\n  Pinging %s with " CY "32" CW " bytes of data:\n\n", name);

    g_mutex_lock(&g_cs);
    memset(g_dPingHist, 0, sizeof(g_dPingHist));
    g_mutex_unlock(&g_cs);

    while (!Stopped(ts)) {
        int timeout = GetSettings().nPingTimeout;
        double ms = tcp ? TcpPing(ip, port, timeout) : IcmpPing(s, ++seq & 0xffff, timeout, &ttl);
        if (tcp) seq++;
        else if (ms >= 0) ms = floor(ms);
        if (ms >= 0) { ok++; total += ms; }
        loss = (1.0 - (double)ok / seq) * 100;

        g_mutex_lock(&g_cs);
        ts->nPingSeq = seq;
        ts->nPingOK = ok;
        if (ms >= 0) {
            ts->dLastPing = ms;
            ts->dMinPing = MIN(ts->dMinPing, ms);
            ts->dMaxPing = MAX(ts->dMaxPing, ms);
            ts->dAvgPing = total / ok;
            if (last >= 0) ts->dJitter = ts->dJitter * 0.9 + fabs(ms - last) * 0.1;
        }
        g_mutex_unlock(&g_cs);
        last = ms;
        AddPingHist(MAX(ms, 0));

        if (ms < 0) Tool_Append(ts, CR "  That Bitch Got Hit!!" CW "\n");
        else if (tcp) Tool_Append(ts, "  Connected to " CY "%s" CW ": time=" CG "%.2fms" CW " protocol=" CG "TCP" CW " port=" CG "%d" CW "\n", ip, ms, port);
        else if (ms < 1) Tool_Append(ts, "  Reply from " CY "%s" CW ": bytes=" CG "32" CW " time=" CG "<1ms" CW " TTL=" CB "%d" CW "\n", ip, ttl);
        else Tool_Append(ts, "  Reply from " CY "%s" CW ": bytes=" CG "32" CW " time=" CG "%.0fms" CW " TTL=" CB "%d" CW "\n", ip, ms, ttl);
        Tool_Live(ts, -1, tcp ? "Seq %d | %.1fms | Avg %.1fms | Loss %.1f%%" : "Seq %d | %.0fms | Avg %.0fms | Loss %.1f%%",
                  seq, ts->dLastPing, ts->dAvgPing, loss);
        Pause(ts, 1000);
    }
    if (s >= 0) close(s);

    Tool_Append(ts, "\n  " CC "Connection statistics:" CW "\n");
    Tool_Append(ts, tcp ? "  \tAttempted = " CY "%d" CW ", Connected = " CG "%d" CW ", Failed = " CR "%d" CW " (" CO "%.2f%%" CW ")\n" :
                "  \tAttempted = " CY "%d" CW ", Connected = " CG "%d" CW ", Failed = " CR "%d" CW " (" CO "%.0f%%" CW ")\n",
                seq, ok, seq - ok, loss);
    if (ok) {
        Tool_Append(ts, "  " CC "Approximate %s times:" CW "\n", tcp ? "connection" : "round trip");
        Tool_Append(ts, tcp ? "  \tMinimum = " CG "%.2fms" CW ", Maximum = " CR "%.2fms" CW ", Average = " CY "%.2fms" CW "\n" :
                    "  \tMinimum = " CG "%.0fms" CW ", Maximum = " CR "%.0fms" CW ", Average = " CY "%.0fms" CW "\n",
                    ts->dMinPing, ts->dMaxPing, ts->dAvgPing);
    }
    AddHistory(ts->szTarget);
    Tool_Live(ts, -1, tcp ? "Done | Avg %.1fms | Loss %.1f%%" : "Done | Avg %.0fms | Loss %.1f%%", ts->dAvgPing, loss);
    return Finish(ts, TRUE);
}

static int ShowAddresses(ToolState *ts, struct addrinfo *res, int family) {
    int n = 0;
    for (struct addrinfo *p = res; p; p = p->ai_next) {
        char addr[NI_MAXHOST];
        if (p->ai_family != family) continue;
        getnameinfo(p->ai_addr, p->ai_addrlen, addr, sizeof(addr), NULL, 0, NI_NUMERICHOST);
        Tool_Append(ts, "    " CG "%s" CW "\n", addr);
        n++;
    }
    if (!n) Tool_Append(ts, CD "    (none)" CW "\n");
    return n;
}

static gpointer DnsThread(gpointer data) {
    ToolState *ts = data;
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *res, *p;

    if (!GetTarget(ts, "hostname", NULL, 0)) return Finish(ts, FALSE);
    Banner(ts, "Rhino's DNS Lookup Tool");
    Tool_Append(ts, "\n  Query: " CY "%s" CW "\n\n", ts->szTarget);
    Tool_Live(ts, -1, "Querying...");

    double start = Now();
    int err = getaddrinfo(ts->szTarget, NULL, &hints, &res);
    double took = Now() - start;
    if (err) {
        Tool_Append(ts, CR "  [!] DNS resolution failed" CW " (" CO "%.0fms" CW ")\n\n", took);
        Tool_Append(ts, CD "  Possible causes:\n    - Invalid hostname\n    - DNS server unreachable\n    - No network connection" CW "\n");
        AddHistory(ts->szTarget);
        return Finish(ts, FALSE);
    }

    Tool_Append(ts, "  " CC "IPv4 (A Records):" CW "\n");
    int n4 = ShowAddresses(ts, res, AF_INET);
    Tool_Append(ts, "\n  " CC "IPv6 (AAAA Records):" CW "\n");
    int n6 = ShowAddresses(ts, res, AF_INET6);
    for (p = res; p && p->ai_family != AF_INET; p = p->ai_next);
    if (p) {
        char host[NI_MAXHOST], addr[NI_MAXHOST];
        Tool_Append(ts, "\n  " CC "Reverse DNS:" CW "\n");
        getnameinfo(p->ai_addr, p->ai_addrlen, addr, sizeof(addr), NULL, 0, NI_NUMERICHOST);
        if (!getnameinfo(p->ai_addr, p->ai_addrlen, host, sizeof(host), NULL, 0, NI_NAMEREQD))
            Tool_Append(ts, "    " CG "%s" CW " -> " CM "%s" CW "\n", addr, host);
        else Tool_Append(ts, CD "    (none)" CW "\n");
    }
    freeaddrinfo(res);
    Tool_Append(ts, "\n  Time: " CO "%.0fms" CW " | Found: " CY "%d" CW " IPv4, " CY "%d" CW " IPv6\n", took, n4, n6);
    AddHistory(ts->szTarget);
    Tool_Live(ts, 100, "Complete");
    return Finish(ts, TRUE);
}

static void Unchunk(GString *s) {
    char *r = s->str, *w = s->str, *end = s->str + s->len;
    gsize n;
    while ((n = strtoul(r, &r, 16)) > 0 && (r = strstr(r, "\r\n")) != NULL) {
        r += 2;
        n = MIN(n, (gsize)(end - r));
        memmove(w, r, n);
        w += n;
        r += n;
    }
    g_string_truncate(s, w - s->str);
}

/* returns the body, or NULL if there was no JSON */
static char *HttpGet(ToolState *ts, const char *host, const char *ip, gboolean tls, const char *path, gsize max) {
    GSocketClient *client = g_socket_client_new();
    GSocketConnection *conn;
    GString *buf = g_string_new(NULL);
    char *req, *body, chunk[16384];
    gssize n;

    g_socket_client_set_timeout(client, 20);
    g_socket_client_set_enable_proxy(client, FALSE);
    g_socket_client_set_tls(client, tls);
    conn = g_socket_client_connect_to_host(client, ip ? ip : host, tls ? 443 : 80, ts->stop, NULL);
    if (conn) {
        GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(conn));
        req = g_strdup_printf("GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Rhino/12.2\r\n"
                              "Accept: application/%sjson\r\nConnection: close\r\n\r\n", path, host, strstr(path, "dns-query") ? "dns-" : "");
        if (g_output_stream_write_all(g_io_stream_get_output_stream(G_IO_STREAM(conn)), req, strlen(req), NULL, ts->stop, NULL))
            while (buf->len < max && (n = g_input_stream_read(in, chunk, sizeof(chunk), ts->stop, NULL)) > 0)
                g_string_append_len(buf, chunk, n);
        g_free(req);
        g_object_unref(conn);
    }
    g_object_unref(client);

    body = strstr(buf->str, "\r\n\r\n");
    if (body) {
        char *head = g_ascii_strdown(buf->str, body - buf->str);
        gboolean chunked = strstr(head, "transfer-encoding: chunked") != NULL;
        g_free(head);
        g_string_erase(buf, 0, body + 4 - buf->str);
        if (chunked) Unchunk(buf);
    }
    if (!body || (*buf->str != '{' && *buf->str != '[')) {
        g_string_free(buf, TRUE);
        return NULL;
    }
    return g_string_free(buf, FALSE);
}

/* the first "key" after json: a string, a number, or the first item of a list */
static void JsonStr(const char *json, const char *key, char *out, int sz) {
    char *pat = g_strdup_printf("\"%s\"", key);
    const char *f = json ? strstr(json, pat) : NULL;
    GString *s = g_string_new(NULL);

    if (f) {
        f += strlen(pat);
        f += strspn(f, " :[\t\r\n");
        if (*f != '"') g_string_append_len(s, f, strcspn(f, ",}]\r\n"));
        else for (f++; *f && *f != '"'; f++) {
            unsigned u;
            if (*f != '\\' || !f[1]) g_string_append_c(s, *f);
            else if (*++f == 'u' && sscanf(f + 1, "%4x", &u) == 1) { g_string_append_unichar(s, u); f += 4; }
            else g_string_append_c(s, *f);
        }
    }
    g_strlcpy(out, g_strstrip(s->str), sz);
    g_string_free(s, TRUE);
    g_free(pat);
}

/* ip-api.com is often sinkholed in hosts, so ask 1.1.1.1 for the address */
static gboolean DohResolveA(ToolState *ts, const char *host, char *ip, int sz) {
    char *path = g_strdup_printf("/dns-query?name=%s&type=A", host);
    char *json = HttpGet(ts, "1.1.1.1", NULL, TRUE, path, 65536);
    const char *p = json ? strstr(json, "\"Answer\"") : NULL;
    struct in_addr a;
    gboolean ok = FALSE;

    while (!ok && p && (p = strstr(p, "\"data\"")) != NULL) {
        JsonStr(p, "data", ip, sz);
        ok = inet_pton(AF_INET, ip, &a) == 1;
        p += 6;
    }
    g_free(json);
    g_free(path);
    return ok;
}

static gpointer IspThread(gpointer data) {
    static const struct { const char *label, *key; char color; } rows[] = {
        {"Network"}, {"IP Address", "query", 'Y'}, {"Reverse DNS", "reverse", 'M'}, {"Prefix", "", 'Y'}, {"ASN", "as", 'M'},
        {"AS Name", "asname", 'M'}, {"ISP", "isp", 'M'}, {"Organization", "org", 'M'},
        {"Location"}, {"Continent", "continent", 'D'}, {"Country", "country", 'Y'}, {"Country Code", "countryCode", 'Y'},
        {"Region", "regionName", 'Y'}, {"Region Code", "region", 'D'}, {"City", "city", 'Y'}, {"Postal Code", "zip", 'D'},
        {"Latitude", "lat", 'D'}, {"Longitude", "lon", 'D'}, {"Timezone", "timezone", 'D'}, {"UTC Offset (sec)", "offset", 'D'},
        {"Currency", "currency", 'D'}
    };
    ToolState *ts = data;
    char ip[64], apiIp[64], v[256], prefix[64], *path, *json;
    gboolean mobile, proxy, hosting;

    if (!*ts->szTarget) { GetTarget(ts, "host or IP", NULL, 0); return Finish(ts, FALSE); }
    Banner(ts, "Rhino's ISP Lookup Tool");
    Tool_Live(ts, -1, "Resolving target...");
    if (!GetTarget(ts, "host or IP", ip, sizeof(ip))) return Finish(ts, FALSE);
    if (strcmp(ts->szTarget, ip)) Tool_Append(ts, "\n  Resolved: " CY "%s" CW " -> " CY "%s" CW "\n\n", ts->szTarget, ip);
    else Tool_Append(ts, "\n  Target: " CY "%s" CW "\n\n", ip);

    Tool_Live(ts, 15, "DoH resolving ip-api.com...");
    if (!DohResolveA(ts, "ip-api.com", apiIp, sizeof(apiIp))) {
        if (!Stopped(ts)) Tool_Append(ts, CR "  [!] DoH failed to resolve ip-api.com" CW "\n"
                                      CD "  (Cloudflare 1.1.1.1 unreachable - check firewall/VPN)" CW "\n");
        return Finish(ts, FALSE);
    }

    Tool_Live(ts, 40, "Fetching ip-api.com data...");
    path = g_strdup_printf("/json/%s?fields=status,message,continent,country,countryCode,region,regionName,city,zip,lat,lon,"
                           "timezone,offset,currency,isp,org,as,asname,reverse,mobile,proxy,hosting,query", ip);
    json = HttpGet(ts, "ip-api.com", apiIp, FALSE, path, 16384);
    g_free(path);
    if (!json) {
        if (!Stopped(ts)) Tool_Append(ts, CR "  [!] ip-api.com request failed (HTTP error)" CW "\n");
        return Finish(ts, FALSE);
    }
    JsonStr(json, "status", v, sizeof(v));
    if (strcmp(v, "success")) {
        JsonStr(json, "message", v, sizeof(v));
        Tool_Append(ts, CR "  [!] ip-api.com error:" CW " %s\n", v);
        g_free(json);
        return Finish(ts, FALSE);
    }

    Tool_Live(ts, 85, "Fetching prefix...");
    path = g_strdup_printf("/data/network-info/data.json?resource=%s", ip);
    char *net = HttpGet(ts, "stat.ripe.net", NULL, TRUE, path, 16384);
    JsonStr(net ? strstr(net, "\"data\"") : NULL, "prefix", prefix, sizeof(prefix));
    g_free(net);
    g_free(path);

    for (int i = 0; i < G_N_ELEMENTS(rows); i++) {
        if (!rows[i].key) {
            Tool_Append(ts, "%s  " CC "-- %s --" CW "\n", i ? "\n" : "", rows[i].label);
            continue;
        }
        if (*rows[i].key) JsonStr(json, rows[i].key, v, sizeof(v));
        else g_strlcpy(v, prefix, sizeof(v));
        if (*v) Tool_Append(ts, "  %-21s" CD ":" CW " \x01%c%s" CW "\n", rows[i].label, rows[i].color, v);
    }
    JsonStr(json, "mobile", v, sizeof(v)); mobile = !strcmp(v, "true");
    JsonStr(json, "proxy", v, sizeof(v)); proxy = !strcmp(v, "true");
    JsonStr(json, "hosting", v, sizeof(v)); hosting = !strcmp(v, "true");
    g_free(json);
    Tool_Append(ts, "\n  " CC "-- Flags --" CW "\n");
    Tool_Append(ts, "  Mobile               " CD ":" CW " %s\n", mobile ? CY "yes" CW : CG "no" CW);
    Tool_Append(ts, "  Proxy/VPN            " CD ":" CW " %s\n", proxy ? CR "yes" CW : CG "no" CW);
    Tool_Append(ts, "  Hosting/DC           " CD ":" CW " %s\n", hosting ? CR "yes" CW : CG "no" CW);
    if (proxy || hosting)
        Tool_Append(ts, "\n  " CR "[!] suspicious: this IP looks like a %s" CW "\n",
                    !hosting ? "proxy/VPN" : proxy ? "proxy/VPN and datacenter/hosting provider" : "datacenter/hosting provider");

    AddHistory(ts->szTarget);
    Tool_Live(ts, 100, "Complete");
    return Finish(ts, TRUE);
}

static void GetHolderName(ToolState *ts, int asn, char *name, int sz) {
    char *path = g_strdup_printf("/data/as-overview/data.json?resource=AS%d", asn);
    char *json = HttpGet(ts, "stat.ripe.net", NULL, TRUE, path, 16384);
    JsonStr(json ? strstr(json, "\"data\"") : NULL, "holder", name, sz);
    g_free(json);
    g_free(path);
}

static int PrefixSize24(const char *prefix) {
    const char *slash = strchr(prefix, '/');
    int mask = slash ? atoi(slash + 1) : 0;
    return mask <= 0 || mask > 24 ? 0 : 1 << (24 - mask);
}

static gboolean IsTier1(int asn) {
    /* AS6939 (HE) is IPv6-only tier 1, excluded for IPv4 */
    static const int tier1[] = {174, 701, 1299, 2914, 3257, 3320, 3356, 3491, 5511, 6453, 6461, 6762, 6830, 7018, 12956};
    for (int i = 0; i < G_N_ELEMENTS(tier1); i++)
        if (tier1[i] == asn) return TRUE;
    return FALSE;
}

typedef struct { int asn, hits; } ASCount;

static int MoreHits(const void *a, const void *b) {
    return ((const ASCount *)b)->hits - ((const ASCount *)a)->hits;
}

static int ParsePrefixUpstreams(const char *json, int origin, ASCount *tally, int max) {
    int n = 0;
    while (json && (json = strstr(json, "\"path\"")) != NULL && (json = strchr(json, '[')) != NULL) {
        int upstream = 0, len = 0, i;
        gboolean tier1 = FALSE;
        for (json++; *json && *json != ']';) {
            if (!g_ascii_isdigit(*json)) { json++; continue; }
            int asn = strtol(json, (char **)&json, 10);
            len++;
            if (IsTier1(asn)) tier1 = TRUE;
            if (asn != origin) upstream = asn;
        }
        if (len < 2 || !tier1 || !upstream) continue;
        for (i = 0; i < n && tally[i].asn != upstream; i++);
        if (i < n) tally[i].hits++;
        else if (n < max) tally[n++] = (ASCount){upstream, 1};
    }
    qsort(tally, n, sizeof(*tally), MoreHits);
    return n;
}

static gpointer UpstreamThread(gpointer data) {
    ToolState *ts = data;
    char ip[64], asnStr[32], prefix[64], holder[128], name[128], *path, *json, *d;
    ASCount up[256];

    if (!*ts->szTarget) { GetTarget(ts, "host or IP", NULL, 0); return Finish(ts, FALSE); }
    Banner(ts, "Rhino's BGP Upstream Tool");
    Tool_Live(ts, -1, "Resolving...");
    if (!GetTarget(ts, "host or IP", ip, sizeof(ip))) return Finish(ts, FALSE);
    Tool_Append(ts, "\n  Target:    " CY "%s" CW "\n", ts->szTarget);
    if (strcmp(ts->szTarget, ip)) Tool_Append(ts, "  Address:   " CY "%s" CW "\n", ip);

    Tool_Live(ts, 5, "Looking up prefix...");
    path = g_strdup_printf("/data/network-info/data.json?resource=%s", ip);
    json = HttpGet(ts, "stat.ripe.net", NULL, TRUE, path, 32768);
    g_free(path);
    if (!json) {
        if (!Stopped(ts)) Tool_Append(ts, CR "  [!] RIPEstat API unreachable" CW "\n");
        return Finish(ts, FALSE);
    }
    d = strstr(json, "\"data\"");
    JsonStr(d, "asns", asnStr, sizeof(asnStr));
    JsonStr(d, "prefix", prefix, sizeof(prefix));
    g_free(json);

    int origin = atoi(asnStr);
    if (!origin) {
        Tool_Append(ts, "\n  " CR "[!] No BGP data for this IP" CW "\n" CD "  IP may be private, reserved, or unannounced" CW "\n");
        AddHistory(ts->szTarget);
        Tool_Live(ts, -1, "No BGP data");
        return Finish(ts, TRUE);
    }

    Tool_Live(ts, 15, "Looking up ASN holder...");
    GetHolderName(ts, origin, holder, sizeof(holder));
    int num24s = PrefixSize24(prefix);
    g_mutex_lock(&g_cs);
    ts->nOpenPorts = origin;
    g_mutex_unlock(&g_cs);

    Tool_Append(ts, "\n  " CC "ORIGIN" CW "\n" CD "  ============================================" CW "\n");
    Tool_Append(ts, "  Prefix:    " CY "%s" CW "\n  ASN:       " CY "AS%d" CW "\n", prefix, origin);
    if (*holder) Tool_Append(ts, "  Holder:    " CM "%s" CW "\n", holder);
    if (num24s) Tool_Append(ts, "  Size:      " CB "%d /24's" CW "\n", num24s);
    Tool_Append(ts, CD "  ============================================" CW "\n\n");
    if (Stopped(ts)) return Finish(ts, FALSE);

    Tool_Live(ts, 25, "Fetching BGP paths...");
    path = g_strdup_printf("/data/bgp-state/data.json?resource=%s&data_overload_limit=ignore", prefix);
    json = HttpGet(ts, "stat.ripe.net", NULL, TRUE, path, 8388608);
    g_free(path);
    if (Stopped(ts)) { g_free(json); return Finish(ts, FALSE); }
    int n = ParsePrefixUpstreams(json, origin, up, G_N_ELEMENTS(up)), show = MIN(n, 25);
    g_mutex_lock(&g_cs);
    ts->nUpstreamOK = n;
    ts->nUpstreamTotal = num24s;
    g_mutex_unlock(&g_cs);

    if (!json) Tool_Append(ts, CR "  [!] Could not fetch the BGP paths" CW "\n");
    else if (!n) Tool_Append(ts, "  " CC "UPSTREAMS" CW "\n" CD "  --------------------------------------------\n"
                             "  (none - this AS may be Tier 1)\n  --------------------------------------------" CW "\n");
    else {
        Tool_Append(ts, "  " CC "UPSTREAMS" CW " (" CY "%d" CW " transit providers)\n" CD "  --------------------------------------------" CW "\n", n);
        for (int i = 0; i < show && !Stopped(ts); i++) {
            GetHolderName(ts, up[i].asn, name, sizeof(name));
            Tool_Append(ts, "    " CY "AS%-7d" CW "  " CM "%s" CW "\n", up[i].asn, *name ? name : "---");
            Tool_Live(ts, 35 + i * 60 / show, "Resolving... %d/%d", i + 1, show);
        }
        if (n > show) Tool_Append(ts, "    ... +%d more\n", n - show);
        Tool_Append(ts, CD "  --------------------------------------------" CW "\n");
    }
    g_free(json);
    if (Stopped(ts)) return Finish(ts, FALSE);

    Tool_Append(ts, "\n" CD "  ============================================" CW "\n");
    if (*holder) Tool_Append(ts, "  AS%d - %.60s\n", origin, holder);
    else Tool_Append(ts, "  AS%d\n", origin);
    Tool_Append(ts, "  Prefix: %s | Upstreams: %d\n" CD "  ============================================" CW "\n", prefix, n);
    AddHistory(ts->szTarget);
    Tool_Live(ts, 100, "AS%d | %d upstreams", origin, n);
    return Finish(ts, TRUE);
}

static void GetSysInfo(void) {
    static const char *const files[] = {"/run/systemd/resolve/resolv.conf", "/etc/resolv.conf"};
    struct sockaddr_in sa = {.sin_family = AF_INET, .sin_port = htons(53)};
    socklen_t len = sizeof(sa);
    char line[256], iface[32];
    unsigned dest, gw;
    FILE *f;
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

    inet_pton(AF_INET, "8.8.8.8", &sa.sin_addr);
    if (s >= 0 && !connect(s, (struct sockaddr *)&sa, sizeof(sa)) && !getsockname(s, (struct sockaddr *)&sa, &len))
        inet_ntop(AF_INET, &sa.sin_addr, g_szLocalIP, sizeof(g_szLocalIP));
    if (s >= 0) close(s);

    if ((f = fopen("/proc/net/route", "r"))) {
        while (fgets(line, sizeof(line), f))
            if (sscanf(line, "%31s %x %x", iface, &dest, &gw) == 3 && !dest && gw) {
                inet_ntop(AF_INET, &gw, g_szGateway, sizeof(g_szGateway));
                break;
            }
        fclose(f);
    }
    for (int i = 0; i < 2 && !strcmp(g_szDNS, "???"); i++) {
        if (!(f = fopen(files[i], "r"))) continue;
        while (fgets(line, sizeof(line), f))
            if (sscanf(line, "nameserver %63s", g_szDNS) == 1) break;
        fclose(f);
    }
}

static char *SettingsPath(void) {
    char *dir = g_build_filename(g_get_user_config_dir(), "RhinoMultiTool", NULL);
    char *path = g_build_filename(dir, "settings.ini", NULL);
    g_mkdir_with_parents(dir, 0700);
    g_free(dir);
    return path;
}

static void SaveSettings(void) {
    char *path = SettingsPath();
    GKeyFile *k = g_key_file_new();
    g_key_file_set_integer(k, "settings", "theme", g_Settings.nTheme);
    g_key_file_set_integer(k, "settings", "port_timeout", g_Settings.nPortTimeout);
    g_key_file_set_integer(k, "settings", "ping_timeout", g_Settings.nPingTimeout);
    g_key_file_set_integer(k, "settings", "scan_delay", g_Settings.nScanDelay);
    g_key_file_set_boolean(k, "settings", "graph", g_Settings.bShowGraph);
    g_key_file_set_boolean(k, "settings", "history", g_Settings.bShowHistory);
    g_key_file_set_boolean(k, "settings", "sound", g_Settings.bSoundOnComplete);
    g_key_file_set_boolean_list(k, "settings", "tools", g_Settings.bToolVisible, NUM_TOOLS);
    if (g_WinState.valid) {
        g_key_file_set_integer(k, "window", "w", g_WinState.w);
        g_key_file_set_integer(k, "window", "h", g_WinState.h);
        g_key_file_set_boolean(k, "window", "maximized", g_WinState.maximized);
        if (g_WinState.hasPos) {
            g_key_file_set_integer(k, "window", "x", g_WinState.x);
            g_key_file_set_integer(k, "window", "y", g_WinState.y);
        }
    }
    g_key_file_save_to_file(k, path, NULL);
    g_key_file_free(k);
    g_free(path);
}

static void LoadSettings(void) {
    char *path = SettingsPath();
    GKeyFile *k = g_key_file_new();
    gsize n = 0;
    g_Settings = g_Defaults;
    if (g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL)) {
        Settings s = {
            .nTheme = g_key_file_get_integer(k, "settings", "theme", NULL),
            .nPortTimeout = g_key_file_get_integer(k, "settings", "port_timeout", NULL),
            .nPingTimeout = g_key_file_get_integer(k, "settings", "ping_timeout", NULL),
            .nScanDelay = g_key_file_get_integer(k, "settings", "scan_delay", NULL),
            .bShowGraph = g_key_file_get_boolean(k, "settings", "graph", NULL),
            .bShowHistory = g_key_file_get_boolean(k, "settings", "history", NULL),
            .bSoundOnComplete = g_key_file_get_boolean(k, "settings", "sound", NULL)
        };
        gboolean *tools = g_key_file_get_boolean_list(k, "settings", "tools", &n, NULL);
        if (n == NUM_TOOLS && s.nTheme >= 0 && s.nTheme < NUM_THEMES && s.nPortTimeout >= 100 && s.nPortTimeout <= 2000 &&
            s.nPingTimeout >= 500 && s.nPingTimeout <= 5000 && s.nScanDelay >= 0 && s.nScanDelay <= 200) {
            memcpy(s.bToolVisible, tools, sizeof(s.bToolVisible));
            g_Settings = s;
        }
        g_free(tools);
        if (g_key_file_has_group(k, "window")) {
            GError *ew = NULL, *eh = NULL;
            int ww = g_key_file_get_integer(k, "window", "w", &ew);
            int wh = g_key_file_get_integer(k, "window", "h", &eh);
            if (!ew && !eh && ww >= 400 && wh >= 300 && ww <= 8192 && wh <= 8192) {
                g_WinState.w = ww;
                g_WinState.h = wh;
                g_WinState.maximized = g_key_file_get_boolean(k, "window", "maximized", NULL);
                GError *ex = NULL, *ey = NULL;
                int wx = g_key_file_get_integer(k, "window", "x", &ex);
                int wy = g_key_file_get_integer(k, "window", "y", &ey);
                if (!ex && !ey) {
                    g_WinState.x = wx;
                    g_WinState.y = wy;
                    g_WinState.hasPos = TRUE;
                }
                g_WinState.valid = TRUE;
            }
            g_clear_error(&ew); g_clear_error(&eh);
        }
    }
    g_key_file_free(k);
    g_free(path);
}

#define SANS "Segoe UI, Noto Sans, Cantarell, DejaVu Sans, sans-serif"
#define MONO "Consolas, DejaVu Sans Mono, monospace"

enum { F_UI, F_TOOL, F_SMALL, F_TINY, F_BIG, F_STATS, F_LARGE };
static const struct { const char *family; int px; gboolean bold; } g_Fonts[] = {
    {SANS, 13, FALSE}, {SANS, 12, TRUE}, {SANS, 12, FALSE}, {SANS, 12, FALSE}, {SANS, 14, TRUE}, {MONO, 12, FALSE}, {MONO, 16, TRUE}
};

static void SetColor(cairo_t *cr, int c) {
    cairo_set_source_rgb(cr, (c >> 16) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0);
}

static int Lerp(int a, int b, double t) {
    int c = 0;
    for (int i = 16; i >= 0; i -= 8) c |= (int)((a >> i & 255) + ((b >> i & 255) - (a >> i & 255)) * t) << i;
    return c;
}

static void Fill(cairo_t *cr, double x, double y, double w, double h, int c) {
    SetColor(cr, c);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
}

static void Frame(cairo_t *cr, double x, double y, double w, double h, int c) {
    SetColor(cr, c);
    cairo_set_line_width(cr, 1);
    cairo_rectangle(cr, x + 0.5, y + 0.5, w - 1, h - 1);
    cairo_stroke(cr);
}

static void DrawGrad(cairo_t *cr, double x, double y, double w, double h, int c1, int c2, gboolean vertical) {
    cairo_pattern_t *p = cairo_pattern_create_linear(x, y, vertical ? x : x + w, vertical ? y + h : y);
    cairo_pattern_add_color_stop_rgb(p, 0, (c1 >> 16) / 255.0, (c1 >> 8 & 255) / 255.0, (c1 & 255) / 255.0);
    cairo_pattern_add_color_stop_rgb(p, 1, (c2 >> 16) / 255.0, (c2 >> 8 & 255) / 255.0, (c2 & 255) / 255.0);
    cairo_set_source(cr, p);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
}

static void DrawDot(cairo_t *cr, double x, double y, double r, int color, int bg) {
    SetColor(cr, Lerp(bg, color, 0.28));
    cairo_arc(cr, x, y, r * 2, 0, 2 * G_PI);
    cairo_fill(cr);
    SetColor(cr, color);
    cairo_arc(cr, x, y, r, 0, 2 * G_PI);
    cairo_fill(cr);
}

/* centred in the box, or starting at x, y if w or h is 0 */
static void DrawStr(cairo_t *cr, int font, int color, double x, double y, double w, double h, const char *fmt, ...) {
    PangoLayout *l = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_new();
    va_list ap;
    int tw, th;

    va_start(ap, fmt);
    char *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    pango_font_description_set_family_static(fd, g_Fonts[font].family);
    pango_font_description_set_absolute_size(fd, g_Fonts[font].px * PANGO_SCALE);
    if (g_Fonts[font].bold) pango_font_description_set_weight(fd, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(l, fd);
    pango_layout_set_text(l, s, -1);
    pango_layout_get_pixel_size(l, &tw, &th);
    SetColor(cr, color);
    cairo_move_to(cr, w ? x + (int)(w - tw) / 2 : x, h ? y + (int)(h - th) / 2 : y);
    pango_cairo_show_layout(cr, l);
    pango_font_description_free(fd);
    g_object_unref(l);
    g_free(s);
}

static double Pulse(int cycle) {
    return (sin(g_get_monotonic_time() / 1000 % cycle / (double)cycle * 2 * G_PI) + 1) / 2;
}

static int GlowColor(GtkWidget *win) {
    int dim = Lerp(0, T.accent, 0.5), bright = Lerp(T.accent, 0xffffff, 0.5);
    return gtk_window_is_active(GTK_WINDOW(win)) ? Lerp(dim, bright, Pulse(GLOW_CYCLE_MS)) : dim;
}

static void GetSize(GtkWidget *w, int *cx, int *cy) {
    *cx = gtk_widget_get_allocated_width(w);
    *cy = gtk_widget_get_allocated_height(w);
}

static void RoundPath(cairo_t *cr, double x, double y, double w, double h, double r) {
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

static void FillRound(cairo_t *cr, double x, double y, double w, double h, double r, int c) {
    SetColor(cr, c);
    RoundPath(cr, x, y, w, h, r);
    cairo_fill(cr);
}

static void FrameRound(cairo_t *cr, double x, double y, double w, double h, double r, int c) {
    SetColor(cr, c);
    cairo_set_line_width(cr, 1);
    RoundPath(cr, x + 0.5, y + 0.5, w - 1, h - 1, r);
    cairo_stroke(cr);
}

static void DrawIcon(cairo_t *cr, int id, double x, double y, int color) {
    SetColor(cr, color);
    cairo_set_line_width(cr, 1.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    if (id == SCAN) {
        cairo_arc(cr, x + 6.5, y + 6.5, 5.2, 0, 2 * G_PI);
        cairo_stroke(cr);
        cairo_arc(cr, x + 6.5, y + 6.5, 2.2, 0, 2 * G_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, x + 6.5, y + 6.5);
        cairo_line_to(cr, x + 10.5, y + 3.0);
        cairo_stroke(cr);
    } else if (id == TCP) {
        cairo_move_to(cr, x + 7.5, y + 1);
        cairo_line_to(cr, x + 3, y + 7);
        cairo_line_to(cr, x + 6.5, y + 7);
        cairo_line_to(cr, x + 5.5, y + 12);
        cairo_line_to(cr, x + 10.5, y + 6);
        cairo_line_to(cr, x + 7, y + 6);
        cairo_close_path(cr);
        cairo_fill(cr);
    } else if (id == ICMP) {
        cairo_move_to(cr, x + 1, y + 7);
        cairo_line_to(cr, x + 3.5, y + 7);
        cairo_line_to(cr, x + 5, y + 2.5);
        cairo_line_to(cr, x + 8, y + 11);
        cairo_line_to(cr, x + 9.5, y + 7);
        cairo_line_to(cr, x + 12, y + 7);
        cairo_stroke(cr);
    } else if (id == DNS) {
        cairo_arc(cr, x + 6.5, y + 6.5, 5.2, 0, 2 * G_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, x + 1.5, y + 6.5); cairo_line_to(cr, x + 11.5, y + 6.5);
        cairo_move_to(cr, x + 6.5, y + 1.5); cairo_line_to(cr, x + 6.5, y + 11.5);
        cairo_stroke(cr);
    } else if (id == ISP) {
        cairo_arc(cr, x + 6.5, y + 5, 3.5, 0, 2 * G_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, x + 3.5, y + 7);
        cairo_line_to(cr, x + 6.5, y + 12);
        cairo_line_to(cr, x + 9.5, y + 7);
        cairo_stroke(cr);
    } else if (id == UPSTREAM) {
        cairo_move_to(cr, x + 6.5, y + 3); cairo_line_to(cr, x + 3, y + 10);
        cairo_move_to(cr, x + 6.5, y + 3); cairo_line_to(cr, x + 10, y + 10);
        cairo_stroke(cr);
        cairo_arc(cr, x + 6.5, y + 2.8, 1.8, 0, 2 * G_PI); cairo_fill(cr);
        cairo_arc(cr, x + 3, y + 10, 1.8, 0, 2 * G_PI); cairo_fill(cr);
        cairo_arc(cr, x + 10, y + 10, 1.8, 0, 2 * G_PI); cairo_fill(cr);
    } else if (id == BTN_RUN) {
        cairo_move_to(cr, x + 3, y + 2);
        cairo_line_to(cr, x + 11, y + 6.5);
        cairo_line_to(cr, x + 3, y + 11);
        cairo_close_path(cr);
        cairo_fill(cr);
    } else if (id == BTN_STOP) {
        cairo_rectangle(cr, x + 2.5, y + 2.5, 8, 8);
        cairo_fill(cr);
    } else if (id == BTN_CLEAR) {
        cairo_move_to(cr, x + 3, y + 3); cairo_line_to(cr, x + 10, y + 10);
        cairo_move_to(cr, x + 10, y + 3); cairo_line_to(cr, x + 3, y + 10);
        cairo_stroke(cr);
    } else if (id == BTN_EXPORT) {
        cairo_move_to(cr, x + 6.5, y + 2); cairo_line_to(cr, x + 6.5, y + 8.5);
        cairo_move_to(cr, x + 3.5, y + 6); cairo_line_to(cr, x + 6.5, y + 9); cairo_line_to(cr, x + 9.5, y + 6);
        cairo_move_to(cr, x + 2, y + 11); cairo_line_to(cr, x + 11, y + 11);
        cairo_stroke(cr);
    } else if (id == BTN_PRESET) {
        cairo_move_to(cr, x + 2, y + 3.5); cairo_line_to(cr, x + 11, y + 3.5);
        cairo_move_to(cr, x + 2, y + 6.5); cairo_line_to(cr, x + 11, y + 6.5);
        cairo_move_to(cr, x + 2, y + 9.5); cairo_line_to(cr, x + 11, y + 9.5);
        cairo_stroke(cr);
    } else if (id == BTN_SETTINGS) {
        cairo_arc(cr, x + 6.5, y + 6.5, 3.8, 0, 2 * G_PI);
        cairo_stroke(cr);
        cairo_arc(cr, x + 6.5, y + 6.5, 1.4, 0, 2 * G_PI);
        cairo_fill(cr);
    }
}

static int DrawPanelFrame(cairo_t *cr, GtkWidget *w, const char *title, const char *collapsedNote, int fill) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    gboolean compact = cy <= 38;
    FillRound(cr, 0, 0, cx, cy, 6, fill);
    FrameRound(cr, 0, 0, cx, cy, 6, C_STAT_BD);
    FillRound(cr, 1, 6, 3, MAX(cy - 12, 8), 1.5, T.accentLt);
    if (compact) {
        DrawStr(cr, F_TOOL, T.accentLt, 10, 0, 0, cy, "%s", title);
        if (collapsedNote) DrawStr(cr, F_SMALL, C_TEXT_DIM, cx - 82, 0, 72, cy, "%s", collapsedNote);
        return cy;
    }
    DrawStr(cr, F_TOOL, T.accentLt, 10, 4, 0, 22, "%s", title);
    Fill(cr, 8, 28, cx - 16, 1, C_STAT_BD);
    return 34;
}

static gboolean DrawLive(GtkWidget *w, cairo_t *cr, gpointer data) {
    ToolState ts = GetTool(g_nTool);
    int cx, cy, c = T.accentLt;
    GetSize(w, &cx, &cy);
    FillRound(cr, 0, 0, cx, cy, 6, T.liveBg);
    FrameRound(cr, 0, 0, cx, cy, 6, C_STAT_BD);
    if (ts.bRunning) c = Lerp(RGB(30, 100, 45), C_TEXT_RUN, Pulse(1500));
    else if (*ts.szLive) c = C_TEXT_LIVE;
    DrawDot(cr, 18, cy / 2, 4.5, c, T.liveBg);
    DrawStr(cr, F_UI, *ts.szLive ? C_TEXT_LIVE : ts.bRunning ? C_TEXT_RUN : C_TEXT_DIM, 32, 0, 0, cy,
            "%s", *ts.szLive ? ts.szLive : ts.bRunning ? "Running..." : "Ready");
    return TRUE;
}

static gboolean DrawProgress(GtkWidget *w, cairo_t *cr, gpointer data) {
    ToolState ts = GetTool(g_nTool);
    double frac = CLAMP(ts.dProgress >= 0 ? ts.dProgress : ts.nProgress / 100.0, 0, 1);
    char txt[16];
    int cx, cy;
    GetSize(w, &cx, &cy);
    FillRound(cr, 0, 0, cx, cy, 6, C_PROG_BG);
    if (frac > 0) {
        int fill = MAX(6, (int)(cx * frac + 0.5));
        cairo_save(cr);
        RoundPath(cr, 1, 1, fill - 2, cy - 2, 5);
        cairo_clip(cr);
        DrawGrad(cr, 0, 0, fill, cy, T.progFg, T.progGlow, FALSE);
        cairo_restore(cr);
    }
    FrameRound(cr, 0, 0, cx, cy, 6, C_STAT_BD);
    snprintf(txt, sizeof(txt), ts.dProgress >= 0 && frac < 0.1 ? "%.1f%%" : "%.0f%%", frac * 100);
    DrawStr(cr, F_SMALL, frac > 0 ? C_TEXT : C_TEXT_DIM, 0, 0, cx, cy, "%s", txt);
    return TRUE;
}

static void Stat(cairo_t *cr, int *y, int x, const char *label, int color, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    DrawStr(cr, F_STATS, C_TEXT_DIM, 10, *y, 0, 0, "%s", label);
    DrawStr(cr, F_STATS, color, x, *y, 0, 0, "%s", s);
    *y += 18;
    g_free(s);
}

static gboolean HasPingData(void) {
    gboolean any = FALSE;
    g_mutex_lock(&g_cs);
    for (int i = 0; i < PING_HISTORY; i++) if (g_dPingHist[i] > 0) { any = TRUE; break; }
    g_mutex_unlock(&g_cs);
    return any;
}

static gboolean AnyToolRunning(void) {
    for (int i = 0; i < NUM_TOOLS; i++) if (GetTool(i).bRunning) return TRUE;
    return FALSE;
}

static gboolean DrawStats(GtkWidget *w, cairo_t *cr, gpointer data) {
    ToolState ts = GetTool(g_nTool);
    int y = DrawPanelFrame(cr, w, "Stats", NULL, C_STAT_BG);
    if (g_nTool == SCAN) {
        Stat(cr, &y, 68, "Scan:", C_TEXT_CYAN, "%d/%d", ts.nScanned, ts.nTotal);
        Stat(cr, &y, 68, "Open:", C_TEXT_OK, "%d", ts.nOpenPorts);
        Stat(cr, &y, 68, "Speed:", C_TEXT_LIVE, "%.0f/s", ts.dSpeed);
    } else if (g_nTool == TCP || g_nTool == ICMP) {
        Stat(cr, &y, 60, "Sent:", C_TEXT_CYAN, "%d", ts.nPingSeq);
        Stat(cr, &y, 60, "OK:", C_TEXT_OK, "%d", ts.nPingOK);
        Stat(cr, &y, 60, "Avg:", C_TEXT, "%.0fms", ts.dAvgPing);
        Stat(cr, &y, 60, "Min:", C_TEXT_OK, "%.0fms", ts.nPingOK ? ts.dMinPing : 0);
        Stat(cr, &y, 60, "Max:", C_QUAL_LOW, "%.0fms", ts.dMaxPing);
    } else if (g_nTool == UPSTREAM) {
        if (ts.nOpenPorts) Stat(cr, &y, 60, "ASN:", C_TEXT_CYAN, "AS%d", ts.nOpenPorts);
        else Stat(cr, &y, 60, "ASN:", C_TEXT_CYAN, "-");
        Stat(cr, &y, 60, "Up:", C_TEXT_OK, "%d", ts.nUpstreamOK);
        Stat(cr, &y, 60, "/24s:", C_TEXT_LIVE, "%d", ts.nUpstreamTotal);
    } else {
        DrawStr(cr, F_SMALL, C_TEXT_DIM, 10, y, 0, 0, "Ready");
    }
    return TRUE;
}

static gboolean DrawActivity(GtkWidget *w, cairo_t *cr, gpointer data) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    int y = DrawPanelFrame(cr, w, "Active", "Idle", C_STAT_BG), n = 0;
    if (cy <= 38) return TRUE;
    for (int i = 0; i < NUM_TOOLS; i++) {
        if (!GetTool(i).bRunning) continue;
        FillRound(cr, 10, y + 4 + n * 16, 7, 7, 3.5, C_TEXT_RUN);
        DrawStr(cr, F_SMALL, C_TEXT_RUN, 22, y + n++ * 16, 0, 0, "%s", g_szTools[i]);
    }
    if (!n) DrawStr(cr, F_SMALL, C_TEXT_DIM, 10, y, 0, 0, "Idle");
    return TRUE;
}

static gboolean DrawGraph(GtkWidget *w, cairo_t *cr, gpointer data) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    int top = DrawPanelFrame(cr, w, "Graph", "No data", C_GRAPH_BG);
    if (cy <= 38) return TRUE;
    double mx = 1;
    int bottom = cy - 6;
    for (int i = 1; i < 4; i++) Fill(cr, 8, top + (bottom - top) * i / 4, cx - 16, 1, C_GRAPH_GRID);

    g_mutex_lock(&g_cs);
    for (int i = 0; i < PING_HISTORY; i++) mx = MAX(mx, g_dPingHist[i]);
    for (int i = 0; i < PING_HISTORY; i++)
        cairo_line_to(cr, 8 + (cx - 16) * i / (PING_HISTORY - 1.0),
                      bottom - g_dPingHist[(g_nPingIdx + i) % PING_HISTORY] * (bottom - top) / (mx * 1.2));
    g_mutex_unlock(&g_cs);
    SetColor(cr, T.graphLine);
    cairo_set_line_width(cr, 2);
    cairo_stroke(cr);
    return TRUE;
}

static gboolean DrawQuality(GtkWidget *w, cairo_t *cr, gpointer data) {
    ToolState ts = GetTool(g_nTool);
    int cx, cy;
    GetSize(w, &cx, &cy);
    int y = DrawPanelFrame(cr, w, "Quality", "--", C_STAT_BG);
    if (cy <= 38) return TRUE;
    if ((g_nTool == TCP || g_nTool == ICMP) && ts.nPingSeq) {
        double loss = (1.0 - (double)ts.nPingOK / ts.nPingSeq) * 100;
        int q = CLAMP(100 - (int)loss - (int)(ts.dAvgPing / 5), 0, 100);
        DrawStr(cr, F_LARGE, q > 70 ? C_QUAL_HIGH : q > 40 ? C_QUAL_MED : C_QUAL_LOW, 0, y, cx, cy - 6 - y, "%d%%", q);
    } else DrawStr(cr, F_SMALL, C_TEXT_DIM, 0, y, cx, cy - 6 - y, "--");
    return TRUE;
}

static gboolean DrawJitter(GtkWidget *w, cairo_t *cr, gpointer data) {
    ToolState ts = GetTool(g_nTool);
    int cx, cy;
    GetSize(w, &cx, &cy);
    int y = DrawPanelFrame(cr, w, "Jitter", "--", C_STAT_BG);
    if (cy <= 38) return TRUE;
    if ((g_nTool == TCP || g_nTool == ICMP) && ts.nPingSeq) {
        DrawStr(cr, F_LARGE, ts.dJitter < 10 ? C_QUAL_HIGH : ts.dJitter < 30 ? C_QUAL_MED : C_QUAL_LOW, 0, y, cx, cy - 16 - y, "%.0f", ts.dJitter);
        DrawStr(cr, F_SMALL, C_TEXT_DIM, 0, cy - 18, cx, 14, "ms");
    } else DrawStr(cr, F_SMALL, C_TEXT_DIM, 0, y, cx, cy - 6 - y, "--");
    return TRUE;
}

static gboolean DrawSysInfo(GtkWidget *w, cairo_t *cr, gpointer data) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    int y = DrawPanelFrame(cr, w, "System", "Show", g_bSysInfoRevealed ? C_STAT_BG : C_HIDDEN_BG);
    if (!g_bSysInfoRevealed || cy <= 38) return TRUE;
    Stat(cr, &y, 48, "IP:", C_TEXT_CYAN, "%s", g_szLocalIP);
    Stat(cr, &y, 48, "GW:", C_TEXT, "%s", g_szGateway);
    Stat(cr, &y, 48, "DNS:", C_TEXT, "%s", g_szDNS);
    return TRUE;
}

static gboolean SysInfoClick(GtkWidget *w, GdkEventButton *e, gpointer data) {
    if (e->type == GDK_BUTTON_PRESS && e->button == 1) {
        g_bSysInfoRevealed = !g_bSysInfoRevealed;
        gtk_widget_queue_resize(gtk_widget_get_parent(w));
        gtk_widget_queue_draw(w);
    }
    return TRUE;
}

static gboolean DrawHistory(GtkWidget *w, cairo_t *cr, gpointer data) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    int y = DrawPanelFrame(cr, w, "History", "Empty", C_STAT_BG);
    if (cy <= 38) return TRUE;
    g_mutex_lock(&g_cs);
    for (int i = 0; i < g_nHistoryCount && y + 16 < cy; i++, y += 17) {
        DrawStr(cr, F_SMALL, C_TEXT_DIM, 10, y, 0, 0, "%s", g_History[i].time);
        DrawStr(cr, F_SMALL, C_TEXT_CYAN, 70, y, 0, 0, "%s", g_History[i].target);
    }
    if (!g_nHistoryCount) DrawStr(cr, F_SMALL, C_TEXT_DIM, 10, y, 0, 0, "Empty");
    g_mutex_unlock(&g_cs);
    return TRUE;
}

static gboolean DrawTab(GtkWidget *w, cairo_t *cr, int i) {
    gboolean sel = i == g_nTool, run = GetTool(i).bRunning;
    int bg = sel ? T.btnSel : C_STAT_BG, cx, cy;
    GetSize(w, &cx, &cy);
    FillRound(cr, 0, 0, cx, cy, 6, bg);
    FrameRound(cr, 0, 0, cx, cy, 6, sel ? T.accentLt : C_STAT_BD);
    if (sel || run) FillRound(cr, 8, cy - 3, cx - 16, 2.5, 1, run ? C_TEXT_RUN : T.accentLt);
    int fg = run ? C_TEXT_RUN : sel ? C_TEXT : C_TEXT_DIM;
    if (run) DrawDot(cr, 14, cy / 2, 4, Lerp(RGB(28, 90, 40), C_TEXT_RUN, Pulse(1200)), bg);
    else DrawIcon(cr, i, 10, (cy - 13) / 2.0, fg);
    DrawStr(cr, F_TOOL, fg, 26, 0, cx - 30, cy, "%s", g_szTools[i]);
    return TRUE;
}

static gboolean DrawButton(GtkWidget *w, cairo_t *cr, gpointer data) {
    int id = GPOINTER_TO_INT(data), cx, cy;
    const char *text = gtk_button_get_label(GTK_BUTTON(w));
    gboolean on = gtk_widget_get_sensitive(w);

    if (id < NUM_TOOLS) return DrawTab(w, cr, id);
    GetSize(w, &cx, &cy);
    if (id == BTN_RUN || id == BTN_STOP) {
        int top = id == BTN_RUN ? (on ? C_BTN_RUN_LT : RGB(28, 62, 38)) : (on ? RGB(182, 54, 64) : RGB(58, 30, 34));
        int bot = id == BTN_RUN ? (on ? C_BTN_RUN : RGB(16, 38, 24)) : (on ? C_BTN_STOP : RGB(36, 18, 22));
        cairo_save(cr);
        RoundPath(cr, 0, 0, cx, cy, 6);
        cairo_clip(cr);
        DrawGrad(cr, 0, 0, cx, cy, top, bot, TRUE);
        cairo_restore(cr);
        FrameRound(cr, 0, 0, cx, cy, 6, on ? Lerp(top, 0xffffff, 0.25) : C_STAT_BD);
        int fg = on ? C_TEXT : C_TEXT_DIM;
        DrawIcon(cr, id, 12, (cy - 13) / 2.0, fg);
        DrawStr(cr, F_TOOL, fg, 26, 0, cx - 30, cy, "%s", text);
    } else {
        FillRound(cr, 0, 0, cx, cy, 6, C_BTN_NORM);
        FrameRound(cr, 0, 0, cx, cy, 6, C_STAT_BD);
        DrawIcon(cr, id, 10, (cy - 13) / 2.0, T.accentLt);
        DrawStr(cr, F_SMALL, C_TEXT, 24, 0, cx - 28, cy, "%s", text);
    }
    return TRUE;
}

static gboolean DrawBackground(GtkWidget *w, cairo_t *cr, gpointer data) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    Fill(cr, 0, 0, cx, cy, C_BG);

    int hx = 16, hy = 12, hw = cx - 32, hh = 40;
    FillRound(cr, hx, hy, hw, hh, 6, C_PANEL);
    FrameRound(cr, hx, hy, hw, hh, 6, C_STAT_BD);
    if (g_Logo) {
        gdk_cairo_set_source_pixbuf(cr, g_Logo, hx + 10, hy + 6);
        cairo_paint(cr);
    }
    DrawStr(cr, F_BIG, C_TEXT, hx + 46, hy, 0, hh, "Rhino's Multi Tool");
    FillRound(cr, hx + 206, hy + 10, 48, 20, 10, T.btnSel);
    DrawStr(cr, F_SMALL, C_TEXT, hx + 206, hy + 10, 48, 20, "v12.2");
    DrawStr(cr, F_SMALL, C_TEXT_DIM, hx + hw - 176, hy, 164, hh, "Network Utility Panel");

    if (g_CtrlCard.width > 0) {
        FillRound(cr, g_CtrlCard.x, g_CtrlCard.y, g_CtrlCard.width, g_CtrlCard.height, 6, C_PANEL);
        FrameRound(cr, g_CtrlCard.x, g_CtrlCard.y, g_CtrlCard.width, g_CtrlCard.height, 6, C_STAT_BD);
    }
    if (g_OutCard.width > 0) {
        FillRound(cr, g_OutCard.x, g_OutCard.y, g_OutCard.width, g_OutCard.height, 6, C_PANEL);
        FrameRound(cr, g_OutCard.x, g_OutCard.y, g_OutCard.width, g_OutCard.height, 6, C_STAT_BD);
    }
    if (g_StatusCard.width > 0) {
        ToolState ts = GetTool(g_nTool);
        FillRound(cr, g_StatusCard.x, g_StatusCard.y, g_StatusCard.width, g_StatusCard.height, 6, C_STAT_BG);
        FrameRound(cr, g_StatusCard.x, g_StatusCard.y, g_StatusCard.width, g_StatusCard.height, 6, C_STAT_BD);

        int sy = g_StatusCard.y, sh = g_StatusCard.height, sx = g_StatusCard.x + 12;
        const char *st = ts.bRunning ? "Running" : (ts.nRunState == 2 ? "Done" : (ts.nRunState == 3 ? "Stopped" : "Ready"));
        int dotC = ts.bRunning ? C_TEXT_RUN : (ts.nRunState == 2 ? T.accentLt : (ts.nRunState == 3 ? C_TEXT_LIVE : C_TEXT_DIM));
        SetColor(cr, dotC);
        cairo_arc(cr, sx + 4, sy + sh / 2.0, 4.0, 0, G_PI * 2);
        cairo_fill(cr);
        DrawStr(cr, F_SMALL, dotC, sx + 14, sy, 0, sh, "%s", st);
        DrawStr(cr, F_SMALL, *ts.szResolvedIP ? C_TEXT_CYAN : C_TEXT_DIM, sx + 96, sy, 0, sh, "IP: %s", *ts.szResolvedIP ? ts.szResolvedIP : "-");

        double elMs = ts.bRunning && ts.dStartMs > 0 ? (Now() - ts.dStartMs) : ts.dElapsedMs;
        DrawStr(cr, F_SMALL, C_TEXT_DIM, sx + 284, sy, 0, sh, "Elapsed: %.1fs", elMs > 0 ? elMs / 1000.0 : 0.0);

        char cntBuf[128] = "";
        if (g_nTool == 0) snprintf(cntBuf, sizeof(cntBuf), "Scanned: %d/%d  Open: %d", ts.nScanned, ts.nTotal, ts.nOpenPorts);
        else if (g_nTool == TCP || g_nTool == ICMP) snprintf(cntBuf, sizeof(cntBuf), "Sent: %d  OK: %d  Avg: %.0fms", ts.nPingSeq, ts.nPingOK, ts.dAvgPing);
        else if (g_nTool == UPSTREAM) snprintf(cntBuf, sizeof(cntBuf), "Upstreams: %d  /24s: %d", ts.nUpstreamOK, ts.nUpstreamTotal);
        else snprintf(cntBuf, sizeof(cntBuf), "Tool: %s", g_szTools[g_nTool]);
        DrawStr(cr, F_SMALL, C_TEXT, g_StatusCard.x + g_StatusCard.width - 240, sy, 0, sh, "%s", cntBuf);
    }
    return FALSE;
}

static void UpdateAll(void) {
    if (g_hWnd) gtk_widget_queue_draw(g_hWnd);
    GtkWidget *w[] = {g_hLive, g_hProgress, g_hStats, g_hActivity, g_hGraph, g_hQuality, g_hJitter, g_hHistory};
    for (int i = 0; i < G_N_ELEMENTS(w); i++) gtk_widget_queue_draw(w[i]);
    for (int i = 0; i < NUM_TOOLS; i++) gtk_widget_queue_draw(g_hBtns[i]);
}

static void RenderColored(const char *text) {
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_hOutput));
    char *s = g_utf8_make_valid(text, -1), tag[2] = "W";
    GtkTextIter end;
    for (char *p = s; *p;) {
        size_t n = strcspn(p, "\x01");
        gtk_text_buffer_get_end_iter(b, &end);
        gtk_text_buffer_insert_with_tags_by_name(b, &end, p, n, tag, NULL);
        p += n;
        if (*p) p++;
        if (*p && p[-1] == 1) tag[0] = *p++;
    }
    g_free(s);
}

static void ScrollToEnd(void) {
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_hOutput));
    gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(g_hOutput), gtk_text_buffer_get_mark(b, "end"), 0, TRUE, 0, 1);
}

static void ShowWatermark(void) {
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_hOutput));
    char *s = g_strdup_printf("\n  %s: enter a target above and press Run.", g_szTools[g_nTool]);
    GtkTextIter i;
    gtk_text_buffer_get_start_iter(b, &i);
    gtk_text_buffer_insert_with_tags_by_name(b, &i, s, -1, "mark", NULL);
    g_free(s);
}

/* bring the window up to date with what the threads did */
static gboolean OnRefresh(gpointer data) {
    ToolState *ts = &g_Tools[g_nTool];
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(g_hScroll));
    gboolean follow = gtk_adjustment_get_value(adj) >= gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj) - 30;

    g_mutex_lock(&g_cs);
    gboolean clear = ts->bRedraw, running = ts->bRunning;
    char *text = g_strdup(ts->output->str + (clear ? 0 : ts->nShown));
    ts->nShown = ts->output->len;
    ts->bRedraw = FALSE;
    g_nRefresh = 0;
    g_mutex_unlock(&g_cs);

    if (clear) gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_hOutput)), "", 0);
    if (*text) {
        RenderColored(text);
        if (follow) ScrollToEnd();
    }
    g_free(text);
    gtk_widget_set_sensitive(g_hBtns[BTN_RUN], !running);
    gtk_widget_set_sensitive(g_hBtns[BTN_STOP], running);
    UpdateAll();
    return G_SOURCE_REMOVE;
}

static void UpdateUI(void) {
    g_mutex_lock(&g_cs);
    gboolean empty = !g_Tools[g_nTool].output->len && !g_Tools[g_nTool].bRunning;
    g_Tools[g_nTool].bRedraw = TRUE;
    if (g_nRefresh) g_source_remove(g_nRefresh);
    g_nRefresh = 0;
    g_mutex_unlock(&g_cs);
    OnRefresh(NULL);
    if (empty) ShowWatermark();
    else ScrollToEnd();
}

static void UpdateLabels(void) {
    static const char *const lh[] = {"Target:", "Target:", "Target:", "Hostname:", "Host/IP:", "Host/IP:"};
    gtk_label_set_text(GTK_LABEL(g_hLblHost), lh[g_nTool]);
    gtk_label_set_text(GTK_LABEL(g_hLblPort), g_nTool == SCAN ? "Start:" : "Port:");
    gtk_widget_set_visible(g_hLblPort, g_nTool <= TCP);
    gtk_widget_set_visible(g_hPort, g_nTool <= TCP);
    gtk_widget_set_visible(g_hLblPort2, g_nTool == SCAN);
    gtk_widget_set_visible(g_hPort2, g_nTool == SCAN);
    gtk_widget_set_visible(g_hBtns[BTN_PRESET], g_nTool == SCAN);
    if (g_nTool == SCAN) {
        gtk_entry_set_text(GTK_ENTRY(g_hPort), "1");
        gtk_entry_set_text(GTK_ENTRY(g_hPort2), "1024");
    } else if (g_nTool == TCP) gtk_entry_set_text(GTK_ENTRY(g_hPort), "80");
}

static void ResetTool(ToolState *ts) {
    g_mutex_lock(&g_cs);
    g_string_truncate(ts->output, 0);
    ts->bRedraw = TRUE;
    ts->nProgress = 0;
    ts->dProgress = -1;
    g_mutex_unlock(&g_cs);
}

static void StartTool(void) {
    static const GThreadFunc procs[] = {PortScanThread, PingThread, PingThread, DnsThread, IspThread, UpstreamThread};
    ToolState *ts = &g_Tools[g_nTool];

    if (GetTool(g_nTool).bRunning) return;
    ResetTool(ts);
    g_clear_object(&ts->stop);
    ts->stop = g_cancellable_new();
    CleanHost(gtk_entry_get_text(GTK_ENTRY(g_hHost)), ts->szTarget, sizeof(ts->szTarget));
    ts->nPort1 = atoi(gtk_entry_get_text(GTK_ENTRY(g_hPort)));
    ts->nPort2 = atoi(gtk_entry_get_text(GTK_ENTRY(g_hPort2)));
    ts->szLive[0] = 0;
    ts->szResolvedIP[0] = 0;
    ts->nRunState = 1;
    ts->dStartMs = Now();
    ts->dElapsedMs = 0;
    ts->dSpeed = ts->dJitter = ts->dLastPing = ts->dMaxPing = ts->dAvgPing = 0;
    ts->dMinPing = 999999;
    ts->nPingSeq = ts->nPingOK = ts->nScanned = ts->nTotal = ts->nOpenPorts = ts->nUpstreamOK = ts->nUpstreamTotal = 0;
    ts->bRunning = TRUE;
    UpdateUI();
    g_thread_unref(g_thread_new(g_szTools[g_nTool], procs[g_nTool], ts));
}

static void MessageBox(const char *text, GtkMessageType type) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(g_hWnd), GTK_DIALOG_MODAL, type, GTK_BUTTONS_OK, "%s", text);
    gtk_window_set_title(GTK_WINDOW(d), "Export");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

static void ExportResults(void) {
    GString *text = g_string_new(NULL);
    char name[64], *path = NULL;
    time_t now = time(NULL);

    g_mutex_lock(&g_cs);
    for (const char *p = g_Tools[g_nTool].output->str; *p; p++) {
        if (*p != 1) g_string_append_c(text, *p);
        else if (p[1]) p++;
    }
    g_mutex_unlock(&g_cs);
    if (!text->len) {
        MessageBox("No results to export", GTK_MESSAGE_INFO);
        g_string_free(text, TRUE);
        return;
    }

    GtkWidget *d = gtk_file_chooser_dialog_new("Export", GTK_WINDOW(g_hWnd), GTK_FILE_CHOOSER_ACTION_SAVE,
                                               "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_OK, NULL);
    GtkFileFilter *txt = gtk_file_filter_new(), *all = gtk_file_filter_new();
    const char *docs = g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS);
    char *tool = g_strdelimit(g_strdup(g_szTools[g_nTool]), "/", '-');
    strftime(name, sizeof(name), "%Y%m%d_%H%M%S", localtime(&now));
    path = g_strdup_printf("Rhino_%s_%s.txt", tool, name);
    gtk_file_filter_set_name(txt, "Text Files");
    gtk_file_filter_add_pattern(txt, "*.txt");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), txt);
    gtk_file_filter_set_name(all, "All Files");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), all);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), docs ? docs : g_get_home_dir());
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), path);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    g_free(tool);
    g_free(path);
    path = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d)) : NULL;
    gtk_widget_destroy(d);
    if (path) {
        if (g_file_set_contents(path, text->str, text->len, NULL)) MessageBox("Results saved!", GTK_MESSAGE_INFO);
        else MessageBox("Could not save results", GTK_MESSAGE_ERROR);
    }
    g_free(path);
    g_string_free(text, TRUE);
}

static void PresetPicked(GtkMenuItem *item, gpointer data) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", g_Presets[GPOINTER_TO_INT(data)].start);
    gtk_entry_set_text(GTK_ENTRY(g_hPort), buf);
    snprintf(buf, sizeof(buf), "%d", g_Presets[GPOINTER_TO_INT(data)].end);
    gtk_entry_set_text(GTK_ENTRY(g_hPort2), buf);
}

static GtkWidget *NewMenu(GtkWidget *owner) {
    GtkWidget *menu = gtk_menu_new();
    gtk_menu_attach_to_widget(GTK_MENU(menu), owner, NULL);
    g_signal_connect(menu, "selection-done", G_CALLBACK(gtk_widget_destroy), NULL);
    return menu;
}

static void AddItem(GtkWidget *menu, const char *text, gboolean on, GCallback cb, gpointer data) {
    GtkWidget *item = text ? gtk_menu_item_new_with_label(text) : gtk_separator_menu_item_new();
    gtk_widget_set_sensitive(item, on);
    if (cb) g_signal_connect(item, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
}

static void ShowPresetMenu(void) {
    GtkWidget *menu = NewMenu(g_hBtns[BTN_PRESET]);
    for (int i = 0; i < G_N_ELEMENTS(g_Presets); i++) AddItem(menu, g_Presets[i].name, TRUE, G_CALLBACK(PresetPicked), GINT_TO_POINTER(i));
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu), g_hBtns[BTN_PRESET], GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, NULL);
}

static void OutputCopy(GtkMenuItem *item, gpointer data) {
    g_signal_emit_by_name(g_hOutput, "copy-clipboard");
}

static void OutputSelectAll(GtkMenuItem *item, gpointer data) {
    g_signal_emit_by_name(g_hOutput, "select-all", TRUE);
}

static gboolean OutputClick(GtkWidget *w, GdkEventButton *e, gpointer data) {
    if (e->type != GDK_BUTTON_PRESS || e->button != 3) return FALSE;
    GtkWidget *menu = NewMenu(w);
    AddItem(menu, "Copy\tCtrl+C", gtk_text_buffer_get_has_selection(gtk_text_view_get_buffer(GTK_TEXT_VIEW(w))), G_CALLBACK(OutputCopy), NULL);
    AddItem(menu, NULL, TRUE, NULL, NULL);
    AddItem(menu, "Select All\tCtrl+A", TRUE, G_CALLBACK(OutputSelectAll), NULL);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)e);
    return TRUE;
}

static gboolean IsAddrChar(gunichar c, gpointer data) {
    return g_unichar_isalnum(c) || (c < 128 && c && strchr(".:-_", c));
}

static gboolean IsOtherChar(gunichar c, gpointer data) {
    return !IsAddrChar(c, NULL);
}

/* double click selects a whole IP or hostname */
static gboolean OutputWord(GtkTextView *w, GtkTextExtendSelection how, GtkTextIter *at, GtkTextIter *start, GtkTextIter *end, gpointer data) {
    if (how != GTK_TEXT_EXTEND_SELECTION_WORD || !IsAddrChar(gtk_text_iter_get_char(at), NULL)) return FALSE;
    *start = *end = *at;
    if (gtk_text_iter_backward_find_char(start, IsOtherChar, NULL, NULL)) gtk_text_iter_forward_char(start);
    gtk_text_iter_forward_find_char(end, IsOtherChar, NULL, NULL);
    return TRUE;
}

static const char g_szCss[] =
    "window, dialog, menu, tooltip { font-family: " SANS "; font-size: 13px; }"
    "window, dialog, .background { background-color: #0d0914; color: #f4f0fa; }"
    "decoration { box-shadow: 0 2px 10px 2px rgba(0,0,0,0.5); border: none; border-radius: 0; }"
    ".solid-csd decoration { margin: 0; padding: 3px; background-color: @title; box-shadow: none; }"
    ".titlebar { background-image: none; background-color: @title; border: none; border-radius: 0; box-shadow: none; padding: 0; min-height: 31px; }"
    ".titlebar label { font-weight: normal; font-size: 13px; }"
    ".titlebar:backdrop label { color: #8c8c96; }"
    ".titlebar button { background-image: none; background-color: transparent; border: none; border-radius: 0; box-shadow: none; padding: 0; margin: 0; min-width: 46px; min-height: 31px; }"
    ".titlebar button:hover { background-color: alpha(white, 0.1); }"
    ".titlebar button.close:hover { background-color: #c42b1c; }"
    "entry { background-image: none; background-color: #1e162c; color: #f4f0fa; caret-color: #f4f0fa; border: 1px solid #36284c; border-radius: 6px; box-shadow: none; padding: 0 8px; min-height: 0; }"
    "entry:focus { border-color: @accent; box-shadow: none; }"
    ".caption { color: @accent; font-size: 12px; font-weight: 600; }"
    ".output, .output text { background-color: #0a0710; color: #f4f0fa; font-family: " MONO "; font-size: 13px; }"
    "selection, .output text selection { background-color: @sel; color: white; }"
    "scrolledwindow { border: none; }"
    "scrollbar { background-color: #0c080e; border: none; }"
    "scrollbar slider { background-color: #4a3a50; border: 2px solid transparent; border-radius: 6px; min-width: 7px; min-height: 30px; }"
    "scrollbar slider:hover { background-color: #6a5670; }"
    "junction { background-color: #0c080e; }"
    "menu, .menu { background-color: #16101c; border: 1px solid #461e2d; padding: 3px 0; }"
    "menuitem { padding: 4px 12px; color: #f8f4fc; }"
    "menuitem:hover { background-color: @sel; }"
    "menuitem:disabled { color: #695f73; }"
    "menu separator { background-color: #461e2d; margin: 3px 0; min-height: 1px; }"
    ".settings { background-color: #0c0a10; }"
    ".settings .heading { font-weight: bold; }"
    ".settings check, .settings radio { min-width: 11px; min-height: 11px; background-image: none; background-color: #1c1622; border: 1px solid #695f73; box-shadow: none; color: white; margin: 0 5px 0 0; }"
    ".settings check:checked, .settings radio:checked { background-color: @accent; border-color: @accent; }"
    ".settings checkbutton, .settings radiobutton { font-size: 12px; padding: 0; }"
    "scale { padding: 0; }"
    "scale trough { background-color: #2a1f3c; border: none; border-radius: 3px; min-height: 5px; }"
    "scale highlight { background-color: @accent; border: none; border-radius: 3px; min-height: 5px; }"
    "scale slider { background-image: none; background-color: #f4f0fa; border: none; border-radius: 6px; box-shadow: none; min-width: 12px; min-height: 12px; margin: -4px; }"
    "button { background-image: none; background-color: #221932; border: 1px solid #36284c; border-radius: 6px; box-shadow: none; text-shadow: none; color: #f4f0fa; }"
    "button:hover { border-color: @accent; }"
    "button:active { background-color: @sel; }"
    "treeview.view, placessidebar, placessidebar list, .path-bar { background-color: #120e16; color: #f8f4fc; }"
    "treeview.view header button { background-color: #16101c; }"
    "treeview.view:selected, row:selected { background-color: @sel; color: white; }";

static void ApplyTheme(void) {
    static GtkCssProvider *css;
    char *s = g_strdup_printf("@define-color accent #%06x; @define-color sel #%06x; @define-color title #%06x; %s",
                              T.accentLt, T.btnSel, T.titleBar, g_szCss);
    if (!css) {
        css = gtk_css_provider_new();
        g_object_set(gtk_settings_get_default(), "gtk-theme-name", "Adwaita", "gtk-application-prefer-dark-theme", TRUE, NULL);
        gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_USER);
    }
    gtk_css_provider_load_from_data(css, s, -1, NULL);
    g_free(s);
}

static void Place(GtkWidget *w, gboolean show, int x, int y, int cx, int cy) {
    GtkAllocation a = {g_Area.x + x, g_Area.y + y, cx, cy};
    gtk_widget_set_child_visible(w, show);
    if (show && gtk_widget_get_visible(w)) {
        gtk_widget_get_preferred_size(w, NULL, NULL);
        gtk_widget_size_allocate(w, &a);
    }
}

static void LayoutControls(int w, int h) {
    const int pad = 16, gap = 8;
    gboolean side = w >= SIDEBAR_THRESHOLD;
    int sbW = side ? SIDEBAR_WIDTH : 0;
    int contentW = w - pad * 2 - (side ? sbW + 12 : 0);

    int tabY = 60, tabH = 34, nVis = 0;
    for (int i = 0; i < NUM_TOOLS; i++) if (g_Settings.bToolVisible[i]) nVis++;
    if (nVis < 1) nVis = 1;
    int totalTabW = w - pad * 2;
    int tabW = CLAMP((totalTabW - (nVis - 1) * gap) / nVis, 108, 156);
    int perRow = CLAMP((totalTabW + gap) / (tabW + gap), 3, NUM_TOOLS);
    int idx = 0;
    for (int i = 0; i < NUM_TOOLS; i++) {
        if (!g_Settings.bToolVisible[i]) { Place(g_hBtns[i], FALSE, 0, 0, 0, 0); continue; }
        Place(g_hBtns[i], TRUE, pad + (idx % perRow) * (tabW + gap), tabY + (idx / perRow) * (tabH + gap), tabW, tabH);
        idx++;
    }
    int tabRows = (nVis + perRow - 1) / perRow;
    int topY = tabY + tabRows * (tabH + gap) + 4;

    int ctrlH = 112;
    g_CtrlCard.x = pad; g_CtrlCard.y = topY; g_CtrlCard.width = contentW; g_CtrlCard.height = ctrlH;

    int ix = pad + 12, iy = topY + 10;
    int innerW = contentW - 24;
    int portW = 80;
    int hostW = MAX(innerW - (portW + gap) * 2, 180);
    if (hostW > 540) hostW = 540;
    Place(g_hLblHost, TRUE, ix, iy, 120, 16);
    Place(g_hHost, TRUE, ix, iy + 18, hostW, 32);
    Place(g_hLblPort, TRUE, ix + hostW + gap, iy, portW, 16);
    Place(g_hPort, TRUE, ix + hostW + gap, iy + 18, portW, 32);
    Place(g_hLblPort2, TRUE, ix + hostW + (portW + gap) + gap, iy, portW, 16);
    Place(g_hPort2, TRUE, ix + hostW + (portW + gap) + gap, iy + 18, portW, 32);

    int by = iy + 60, bh = 36;
    int bRunW = 84, bSecW = 88, bSetW = 96;
    int bx = ix;
    Place(g_hBtns[BTN_RUN], TRUE, bx, by, bRunW, bh); bx += bRunW + gap;
    Place(g_hBtns[BTN_STOP], TRUE, bx, by, bRunW, bh); bx += bRunW + gap;
    Place(g_hBtns[BTN_CLEAR], TRUE, bx, by, bSecW, bh); bx += bSecW + gap;
    Place(g_hBtns[BTN_EXPORT], TRUE, bx, by, bSecW, bh); bx += bSecW + gap;
    Place(g_hBtns[BTN_PRESET], TRUE, bx, by, bSecW, bh); bx += bSecW + gap;
    Place(g_hBtns[BTN_SETTINGS], TRUE, bx, by, bSetW, bh); bx += bSetW + gap;

    int progW = ix + innerW - bx;
    Place(g_hProgress, progW >= 64, bx, by + 4, MAX(progW, 64), 28);

    int outY = topY + ctrlH + gap;
    int statusH = 28;
    int bottomY = h - pad - statusH - gap;
    g_StatusCard.x = pad; g_StatusCard.y = h - pad - statusH;
    g_StatusCard.width = w - pad * 2; g_StatusCard.height = statusH;
    int outH = MAX(bottomY - outY, 120);
    g_OutCard.x = pad; g_OutCard.y = outY; g_OutCard.width = contentW; g_OutCard.height = outH;

    Place(g_hLive, TRUE, pad + 8, outY + 8, contentW - 16, 32);
    Place(g_hScroll, TRUE, pad + 8, outY + 48, contentW - 16, MAX(outH - 56, 64));

    if (side) {
        int sx = pad + contentW + 12;
        int sy = topY;
        int availH = MAX(bottomY - topY, 240);
        gboolean actOpen = AnyToolRunning();
        gboolean graphOpen = g_Settings.bShowGraph && HasPingData();
        gboolean qjOpen = (g_nTool == TCP || g_nTool == ICMP) && GetTool(g_nTool).nPingSeq > 0;
        gboolean sysOpen = g_bSysInfoRevealed;
        gboolean histOpen = g_Settings.bShowHistory && g_nHistoryCount > 0;

        int hStats = (g_nTool == TCP || g_nTool == ICMP) ? 132 : 104;
        int hAct = actOpen ? 76 : 32;
        int hGraph = g_Settings.bShowGraph ? (graphOpen ? 112 : 32) : 0;
        int hQJ = qjOpen ? 76 : 32;
        int hSys = sysOpen ? 96 : 32;
        int hHist = g_Settings.bShowHistory ? (histOpen ? 104 : 32) : 0;

        int nCards = 4 + (g_Settings.bShowGraph ? 1 : 0) + (g_Settings.bShowHistory ? 1 : 0);
        int used = hStats + hAct + hGraph + hQJ + hSys + hHist + (nCards - 1) * gap;
        int extra = availH - used;
        if (extra > 0) {
            if (histOpen) hHist += extra;
            else if (graphOpen) hGraph += extra;
            else hStats += MIN(extra, 64);
        }

        Place(g_hStats, TRUE, sx, sy, sbW, hStats); sy += hStats + gap;
        Place(g_hActivity, TRUE, sx, sy, sbW, hAct); sy += hAct + gap;
        if (g_Settings.bShowGraph) { Place(g_hGraph, TRUE, sx, sy, sbW, hGraph); sy += hGraph + gap; }
        else Place(g_hGraph, FALSE, 0, 0, 0, 0);
        int halfW = (sbW - gap) / 2;
        Place(g_hQuality, TRUE, sx, sy, halfW, hQJ);
        Place(g_hJitter, TRUE, sx + halfW + gap, sy, sbW - halfW - gap, hQJ);
        sy += hQJ + gap;
        Place(g_hSysInfo, TRUE, sx, sy, sbW, hSys); sy += hSys + gap;
        if (g_Settings.bShowHistory) Place(g_hHistory, TRUE, sx, sy, sbW, MAX(hHist, 32));
        else Place(g_hHistory, FALSE, 0, 0, 0, 0);
    } else {
        Place(g_hStats, FALSE, 0, 0, 0, 0);
        Place(g_hActivity, FALSE, 0, 0, 0, 0);
        Place(g_hGraph, FALSE, 0, 0, 0, 0);
        Place(g_hQuality, FALSE, 0, 0, 0, 0);
        Place(g_hJitter, FALSE, 0, 0, 0, 0);
        Place(g_hSysInfo, FALSE, 0, 0, 0, 0);
        Place(g_hHistory, FALSE, 0, 0, 0, 0);
    }
}

typedef GtkFixed Panel;
typedef GtkFixedClass PanelClass;
G_DEFINE_TYPE(Panel, panel, GTK_TYPE_FIXED)

static void panel_width(GtkWidget *w, int *min, int *nat) {
    *min = *nat = MIN_WIDTH;
}

static void panel_height(GtkWidget *w, int *min, int *nat) {
    *min = *nat = MIN_HEIGHT;
}

static void panel_allocate(GtkWidget *w, GtkAllocation *a) {
    gtk_widget_set_allocation(w, a);
    g_Area = *a;
    LayoutControls(a->width, a->height);
}

static void panel_class_init(PanelClass *c) {
    GTK_WIDGET_CLASS(c)->get_preferred_width = panel_width;
    GTK_WIDGET_CLASS(c)->get_preferred_height = panel_height;
    GTK_WIDGET_CLASS(c)->size_allocate = panel_allocate;
}

static void panel_init(Panel *p) {
}

static GtkWidget *g_hThemes[NUM_THEMES], *g_hSliders[3], *g_hChecks[3], *g_hToolChks[NUM_TOOLS];

static void SettingsToDialog(const Settings *s) {
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_hThemes[s->nTheme]), TRUE);
    gtk_range_set_value(GTK_RANGE(g_hSliders[0]), s->nPortTimeout);
    gtk_range_set_value(GTK_RANGE(g_hSliders[1]), s->nPingTimeout);
    gtk_range_set_value(GTK_RANGE(g_hSliders[2]), s->nScanDelay);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_hChecks[0]), s->bShowGraph);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_hChecks[1]), s->bShowHistory);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_hChecks[2]), s->bSoundOnComplete);
    for (int i = 0; i < NUM_TOOLS; i++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_hToolChks[i]), s->bToolVisible[i]);
}

static void ApplySettings(GtkWidget *w, gpointer data) {
    Settings s = {0};
    for (int i = 0; i < NUM_THEMES; i++)
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_hThemes[i]))) s.nTheme = i;
    s.nPortTimeout = gtk_range_get_value(GTK_RANGE(g_hSliders[0]));
    s.nPingTimeout = gtk_range_get_value(GTK_RANGE(g_hSliders[1]));
    s.nScanDelay = gtk_range_get_value(GTK_RANGE(g_hSliders[2]));
    s.bShowGraph = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_hChecks[0]));
    s.bShowHistory = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_hChecks[1]));
    s.bSoundOnComplete = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_hChecks[2]));
    for (int i = 0; i < NUM_TOOLS; i++) s.bToolVisible[i] = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_hToolChks[i]));
    g_mutex_lock(&g_cs);
    g_Settings = s;
    g_mutex_unlock(&g_cs);
    SaveSettings();
    ApplyTheme();
    gtk_widget_queue_resize(g_hLive);
    gtk_widget_queue_draw(g_hWnd);
}

static void ResetSettings(GtkWidget *w, gpointer data) {
    SettingsToDialog(&g_Defaults);
    ApplySettings(w, NULL);
}

static void SliderMoved(GtkRange *r, gpointer label) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%.0fms", gtk_range_get_value(r));
    gtk_label_set_text(label, buf);
}

static gboolean DrawSettingsBorder(GtkWidget *w, cairo_t *cr, gpointer data) {
    int cx, cy;
    GetSize(w, &cx, &cy);
    Frame(cr, 0, 0, cx, cy, GlowColor(w));
    Frame(cr, 1, 1, cx - 2, cy - 2, GlowColor(w));
    return FALSE;
}

static gboolean SettingsKey(GtkWidget *w, GdkEventKey *e, gpointer data) {
    if (e->keyval != GDK_KEY_Escape) return FALSE;
    gtk_widget_destroy(w);
    return TRUE;
}

static GtkWidget *Put(GtkWidget *box, GtkWidget *w, int x, int y, int cx) {
    gtk_widget_set_size_request(w, cx, -1);
    gtk_fixed_put(GTK_FIXED(box), w, x, y);
    return w;
}

static void Heading(GtkWidget *box, const char *text, int y) {
    GtkWidget *l = Put(box, gtk_label_new(text), 20, y, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "heading");
}

static void ShowSettingsDialog(void) {
    static const struct { const char *text; int min, max; } sliders[] = {
        {"PORT TIMEOUT", 100, 2000}, {"PING TIMEOUT", 500, 5000}, {"SCAN RATE (interval ms)", 5, 200}
    };
    static const char *const checks[] = {"Show Graph", "Show History", "Sound on Complete"};
    static const char *const buttons[] = {"Apply", "Reset", "Close"};
    GtkWidget *box, *w;
    int y = 15;

    if (g_hSettings) { gtk_window_present(GTK_WINDOW(g_hSettings)); return; }
    g_hSettings = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g_hSettings), "Settings");
    gtk_window_set_decorated(GTK_WINDOW(g_hSettings), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g_hSettings), FALSE);
    gtk_window_set_transient_for(GTK_WINDOW(g_hSettings), GTK_WINDOW(g_hWnd));
    gtk_window_set_destroy_with_parent(GTK_WINDOW(g_hSettings), TRUE);
    gtk_window_set_position(GTK_WINDOW(g_hSettings), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_window_set_type_hint(GTK_WINDOW(g_hSettings), GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_hSettings), "settings");
    g_signal_connect(g_hSettings, "destroy", G_CALLBACK(gtk_widget_destroyed), &g_hSettings);
    g_signal_connect(g_hSettings, "key-press-event", G_CALLBACK(SettingsKey), NULL);
    g_signal_connect_after(g_hSettings, "draw", G_CALLBACK(DrawSettingsBorder), NULL);
    box = gtk_fixed_new();
    gtk_widget_set_size_request(box, 300, 450);
    gtk_container_add(GTK_CONTAINER(g_hSettings), box);

    Heading(box, "COLOR THEME", y);
    for (int i = 0; i < NUM_THEMES; i++) {
        g_hThemes[i] = gtk_radio_button_new_with_label_from_widget(i ? GTK_RADIO_BUTTON(g_hThemes[0]) : NULL, g_szThemes[i]);
        Put(box, g_hThemes[i], 20 + i % 3 * 90, y + 24 + i / 3 * 22, 85);
    }
    y += 77;
    for (int i = 0; i < 3; i++, y += 42) {
        Heading(box, sliders[i].text, y);
        w = Put(box, gtk_label_new(""), 228, y + 15, -1);
        g_hSliders[i] = Put(box, gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, sliders[i].min, sliders[i].max, 1), 20, y + 18, 200);
        gtk_scale_set_draw_value(GTK_SCALE(g_hSliders[i]), FALSE);
        g_signal_connect(g_hSliders[i], "value-changed", G_CALLBACK(SliderMoved), w);
    }
    y += 3;
    for (int i = 0; i < 3; i++) g_hChecks[i] = Put(box, gtk_check_button_new_with_label(checks[i]), i == 1 ? 150 : 20, y + i / 2 * 20, -1);
    y += 48;
    Heading(box, "VISIBLE TOOLS", y);
    for (int i = 0; i < NUM_TOOLS; i++)
        g_hToolChks[i] = Put(box, gtk_check_button_new_with_label(g_szTools[i]), 20 + i % 3 * 90, y + 22 + i / 3 * 20, -1);
    y += 74;
    for (int i = 0; i < 3; i++) {
        w = Put(box, gtk_button_new_with_label(buttons[i]), 20 + i * 88, y, 80);
        if (i == 2) g_signal_connect_swapped(w, "clicked", G_CALLBACK(gtk_widget_destroy), g_hSettings);
        else g_signal_connect(w, "clicked", i ? G_CALLBACK(ResetSettings) : G_CALLBACK(ApplySettings), NULL);
    }
    SettingsToDialog(&g_Settings);
    gtk_widget_show_all(g_hSettings);
}

static void OnButton(GtkButton *b, gpointer data) {
    int id = GPOINTER_TO_INT(data);
    if (id < NUM_TOOLS) {
        g_nTool = id;
        UpdateLabels();
        UpdateUI();
        gtk_widget_queue_resize(gtk_widget_get_parent(g_hStats));
    }
    else if (id == BTN_RUN)      StartTool();
    else if (id == BTN_STOP)     g_cancellable_cancel(g_Tools[g_nTool].stop);
    else if (id == BTN_CLEAR)    { ResetTool(&g_Tools[g_nTool]); OnRefresh(NULL); }
    else if (id == BTN_EXPORT)   ExportResults();
    else if (id == BTN_PRESET)   ShowPresetMenu();
    else if (id == BTN_SETTINGS) ShowSettingsDialog();
}

static gboolean OnTimer(gpointer data) {
    for (int i = 0; i < NUM_TOOLS; i++)
        if (GetTool(i).bRunning) { UpdateAll(); break; }
    return G_SOURCE_CONTINUE;
}

static gboolean HasFrame(void) {
    GdkWindow *w = gtk_widget_get_window(g_hWnd);
    return w && !(gdk_window_get_state(w) & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN));
}

/* the visible part of the window, without the shadow */
static GdkRectangle WindowRect(void) {
    GtkAllocation bar;
    int pad = gtk_style_context_has_class(gtk_widget_get_style_context(g_hWnd), "solid-csd") ? 3 : 0;
    gtk_widget_get_allocation(gtk_window_get_titlebar(GTK_WINDOW(g_hWnd)), &bar);
    return (GdkRectangle){bar.x - pad, bar.y - pad, bar.width + 2 * pad, bar.height + g_Area.height + 2 * pad};
}

static gboolean DrawGlow(GtkWidget *w, cairo_t *cr, gpointer data) {
    GdkRectangle r = WindowRect();
    if (HasFrame()) Frame(cr, r.x, r.y, r.width, r.height, GlowColor(w));
    return FALSE;
}

static gboolean GlowTick(gpointer data) {
    GdkRectangle r = WindowRect();
    if (HasFrame() && gtk_window_is_active(GTK_WINDOW(g_hWnd))) {
        gtk_widget_queue_draw_area(g_hWnd, r.x, r.y, r.width, 1);
        gtk_widget_queue_draw_area(g_hWnd, r.x, r.y + r.height - 1, r.width, 1);
        gtk_widget_queue_draw_area(g_hWnd, r.x, r.y, 1, r.height);
        gtk_widget_queue_draw_area(g_hWnd, r.x + r.width - 1, r.y, 1, r.height);
    }
    if (g_hSettings && gtk_window_is_active(GTK_WINDOW(g_hSettings))) gtk_widget_queue_draw(g_hSettings);
    return G_SOURCE_CONTINUE;
}

static gboolean DrawGlyph(GtkWidget *w, cairo_t *cr, gpointer glyph) {
    double x = gtk_widget_get_allocated_width(w) / 2 - 4.5, y = gtk_widget_get_allocated_height(w) / 2 - 4.5;
    SetColor(cr, gtk_window_is_active(GTK_WINDOW(g_hWnd)) ? 0xffffff : 0x8c8c96);
    cairo_set_line_width(cr, 1);
    if (GPOINTER_TO_INT(glyph) == '_') {
        cairo_move_to(cr, x, y + 5);
        cairo_line_to(cr, x + 10, y + 5);
    } else if (GPOINTER_TO_INT(glyph) == 'x') {
        cairo_move_to(cr, x, y);
        cairo_line_to(cr, x + 9, y + 9);
        cairo_move_to(cr, x + 9, y);
        cairo_line_to(cr, x, y + 9);
    } else if (gtk_window_is_maximized(GTK_WINDOW(g_hWnd))) {
        cairo_rectangle(cr, x, y + 2, 7, 7);
        cairo_move_to(cr, x + 2, y + 2);
        cairo_line_to(cr, x + 2, y);
        cairo_line_to(cr, x + 9, y);
        cairo_line_to(cr, x + 9, y + 7);
        cairo_line_to(cr, x + 7, y + 7);
    } else cairo_rectangle(cr, x, y, 9, 9);
    cairo_stroke(cr);
    return FALSE;
}

static void TitleButton(GtkButton *b, gpointer glyph) {
    GtkWindow *win = GTK_WINDOW(g_hWnd);
    if (GPOINTER_TO_INT(glyph) == '_') gtk_window_iconify(win);
    else if (GPOINTER_TO_INT(glyph) == 'x') gtk_window_close(win);
    else if (gtk_window_is_maximized(win)) gtk_window_unmaximize(win);
    else gtk_window_maximize(win);
}

static void MakeTitleBar(void) {
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0), *title = gtk_label_new(APP_TITLE);
    GInputStream *in = g_memory_input_stream_new_from_data(g_Icon, g_IconEnd - g_Icon, NULL);
    GdkPixbuf *icon = gdk_pixbuf_new_from_stream(in, NULL, NULL);
    GdkPixbuf *small = gdk_pixbuf_scale_simple(icon, 16, 16, GDK_INTERP_BILINEAR);
    g_Logo = gdk_pixbuf_scale_simple(icon, 28, 28, GDK_INTERP_BILINEAR);
    GtkWidget *image = gtk_image_new_from_pixbuf(small);

    gtk_window_set_icon(GTK_WINDOW(g_hWnd), icon);
    g_object_set(image, "margin-start", 8, NULL);
    g_object_set(title, "margin-start", 6, "xalign", 0.0, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_box_pack_start(GTK_BOX(bar), image, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), title, TRUE, TRUE, 0);
    for (const char *p = "x+_"; *p; p++) {
        GtkWidget *b = gtk_button_new(), *area = gtk_drawing_area_new();
        gtk_container_add(GTK_CONTAINER(b), area);
        gtk_widget_set_can_focus(b, FALSE);
        if (*p == 'x') gtk_style_context_add_class(gtk_widget_get_style_context(b), "close");
        g_signal_connect(area, "draw", G_CALLBACK(DrawGlyph), GINT_TO_POINTER(*p));
        g_signal_connect(b, "clicked", G_CALLBACK(TitleButton), GINT_TO_POINTER(*p));
        gtk_box_pack_end(GTK_BOX(bar), b, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(bar);
    gtk_window_set_titlebar(GTK_WINDOW(g_hWnd), bar);
    g_object_unref(small);
    g_object_unref(icon);
    g_object_unref(in);
}

static GtkWidget *Area(GtkWidget *panel, GCallback draw) {
    GtkWidget *w = gtk_drawing_area_new();
    g_signal_connect(w, "draw", draw, NULL);
    gtk_container_add(GTK_CONTAINER(panel), w);
    return w;
}

static GtkWidget *Input(GtkWidget *panel, GtkWidget **label) {
    GtkWidget *w = gtk_entry_new();
    *label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(*label), 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(*label), "caption");
    gtk_entry_set_width_chars(GTK_ENTRY(w), 1);
    g_signal_connect(w, "activate", G_CALLBACK(StartTool), NULL);
    gtk_container_add(GTK_CONTAINER(panel), *label);
    gtk_container_add(GTK_CONTAINER(panel), w);
    return w;
}

static void CreateControls(GtkWidget *panel) {
    static const char *const names[] = {"Run", "Stop", "Clear", "Export", "Presets", "Settings"};
    GtkTextBuffer *b;
    GtkTextIter end;

    for (int i = 0; i < NUM_BTNS; i++) {
        g_hBtns[i] = gtk_button_new_with_label(i < NUM_TOOLS ? g_szTools[i] : names[i - NUM_TOOLS]);
        g_signal_connect(g_hBtns[i], "draw", G_CALLBACK(DrawButton), GINT_TO_POINTER(i));
        g_signal_connect(g_hBtns[i], "clicked", G_CALLBACK(OnButton), GINT_TO_POINTER(i));
        gtk_container_add(GTK_CONTAINER(panel), g_hBtns[i]);
        if (i == NUM_TOOLS - 1) {
            g_hHost = Input(panel, &g_hLblHost);
            g_hPort = Input(panel, &g_hLblPort);
            g_hPort2 = Input(panel, &g_hLblPort2);
            gtk_label_set_text(GTK_LABEL(g_hLblPort2), "End:");
        }
    }
    g_hLive     = Area(panel, G_CALLBACK(DrawLive));
    g_hProgress = Area(panel, G_CALLBACK(DrawProgress));
    g_hStats    = Area(panel, G_CALLBACK(DrawStats));
    g_hActivity = Area(panel, G_CALLBACK(DrawActivity));
    g_hGraph    = Area(panel, G_CALLBACK(DrawGraph));
    g_hQuality  = Area(panel, G_CALLBACK(DrawQuality));
    g_hJitter   = Area(panel, G_CALLBACK(DrawJitter));
    g_hSysInfo  = Area(panel, G_CALLBACK(DrawSysInfo));
    g_hHistory  = Area(panel, G_CALLBACK(DrawHistory));
    gtk_widget_add_events(g_hSysInfo, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(g_hSysInfo, "button-press-event", G_CALLBACK(SysInfoClick), NULL);

    g_hOutput = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(g_hOutput), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(g_hOutput), FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_hOutput), "output");
    g_signal_connect(g_hOutput, "button-press-event", G_CALLBACK(OutputClick), NULL);
    g_signal_connect(g_hOutput, "extend-selection", G_CALLBACK(OutputWord), NULL);
    b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_hOutput));
    for (int i = 0; i < G_N_ELEMENTS(g_TextColors); i++)
        gtk_text_buffer_create_tag(b, g_TextColors[i].code, "foreground", g_TextColors[i].color, NULL);
    gtk_text_buffer_create_tag(b, "mark", "foreground", "#8e84a0", "font", MONO " 13px", NULL);
    gtk_text_buffer_get_end_iter(b, &end);
    gtk_text_buffer_create_mark(b, "end", &end, FALSE);
    g_hScroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(g_hScroll), FALSE);
    gtk_container_add(GTK_CONTAINER(g_hScroll), g_hOutput);
    gtk_container_add(GTK_CONTAINER(panel), g_hScroll);
}

static gboolean OnConfigure(GtkWidget *w, GdkEventConfigure *e, gpointer data) {
    if (!gtk_window_is_maximized(GTK_WINDOW(w))) {
        int wx = 0, wy = 0, ww = 0, wh = 0;
        gtk_window_get_position(GTK_WINDOW(w), &wx, &wy);
        gtk_window_get_size(GTK_WINDOW(w), &ww, &wh);
        if (ww >= MIN_WIDTH && wh >= MIN_HEIGHT) {
            g_WinState.x = wx; g_WinState.y = wy;
            g_WinState.w = ww; g_WinState.h = wh;
            g_WinState.hasPos = TRUE;
            g_WinState.valid = TRUE;
        }
    }
    return FALSE;
}

static gboolean OnWinState(GtkWidget *w, GdkEventWindowState *e, gpointer data) {
    g_WinState.maximized = (e->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) != 0;
    g_WinState.valid = TRUE;
    return FALSE;
}

int main(int argc, char **argv) {
    GtkWidget *panel;
    GdkRectangle work;

    g_set_prgname("rhino-multi-tool");
    gtk_init(&argc, &argv);
    for (int i = 0; i < NUM_TOOLS; i++) {
        g_Tools[i].output = g_string_new(NULL);
        g_Tools[i].dProgress = -1;
    }
    GetSysInfo();
    LoadSettings();
    ApplyTheme();

    g_hWnd = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g_hWnd), APP_TITLE);
    MakeTitleBar();
    GdkDisplay *disp = gdk_display_get_default();
    GdkMonitor *mon = NULL;
    GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
    GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
    if (ptr) {
        int px = 0, py = 0;
        gdk_device_get_position(ptr, NULL, &px, &py);
        mon = gdk_display_get_monitor_at_point(disp, px, py);
    }
    if (!mon && disp) mon = gdk_display_get_primary_monitor(disp);
    if (!mon && disp) mon = gdk_display_get_monitor(disp, 0);
    if (mon) gdk_monitor_get_workarea(mon, &work);
    else { work.x = 0; work.y = 0; work.width = 1280; work.height = 720; }

    gboolean restored = FALSE;
    int defW = CLAMP(work.width * 70 / 100, 1000, 1240);
    int defH = CLAMP(work.height * 70 / 100, 640, 800);
    defW = MIN(defW, MAX(work.width - 24, MIN_WIDTH));
    defH = MIN(defH, MAX(work.height - 24, MIN_HEIGHT + 31));
    if (defW > work.width) defW = work.width;
    if (defH > work.height) defH = work.height;

    if (g_WinState.valid && disp) {
        int nMon = gdk_display_get_n_monitors(disp);
        GdkRectangle best = work;
        gboolean onScreen = !g_WinState.hasPos;
        for (int i = 0; i < nMon && g_WinState.hasPos; i++) {
            GdkRectangle mw;
            gdk_monitor_get_workarea(gdk_display_get_monitor(disp, i), &mw);
            if (g_WinState.x + g_WinState.w > mw.x + 40 && g_WinState.x < mw.x + mw.width - 40 &&
                g_WinState.y + g_WinState.h > mw.y + 40 && g_WinState.y < mw.y + mw.height - 40) {
                best = mw;
                onScreen = TRUE;
                break;
            }
        }
        if (onScreen) {
            defW = CLAMP(g_WinState.w, MIN_WIDTH, best.width);
            defH = CLAMP(g_WinState.h, MIN_HEIGHT + 31, best.height);
            if (g_WinState.hasPos) {
                int rx = CLAMP(g_WinState.x, best.x, best.x + best.width - defW);
                int ry = CLAMP(g_WinState.y, best.y, best.y + best.height - defH);
                gtk_window_move(GTK_WINDOW(g_hWnd), rx, ry);
                restored = TRUE;
            }
        }
    }
    gtk_window_set_default_size(GTK_WINDOW(g_hWnd), defW, defH);
    if (!restored) gtk_window_set_position(GTK_WINDOW(g_hWnd), GTK_WIN_POS_CENTER);
    if (g_WinState.valid && g_WinState.maximized) gtk_window_maximize(GTK_WINDOW(g_hWnd));
    g_signal_connect(g_hWnd, "configure-event", G_CALLBACK(OnConfigure), NULL);
    g_signal_connect(g_hWnd, "window-state-event", G_CALLBACK(OnWinState), NULL);
    g_signal_connect(g_hWnd, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(g_hWnd, "notify::is-active", G_CALLBACK(gtk_widget_queue_draw), NULL);
    g_signal_connect_after(g_hWnd, "draw", G_CALLBACK(DrawGlow), NULL);

    panel = g_object_new(panel_get_type(), NULL);
    g_signal_connect(panel, "draw", G_CALLBACK(DrawBackground), NULL);
    CreateControls(panel);
    gtk_container_add(GTK_CONTAINER(g_hWnd), panel);
    gtk_widget_show_all(panel);
    UpdateLabels();
    UpdateUI();
    gtk_widget_grab_focus(g_hHost);
    gtk_widget_show(g_hWnd);

    g_timeout_add(100, OnTimer, NULL);
    g_timeout_add(GLOW_TICK_MS, GlowTick, NULL);
    gtk_main();
    SaveSettings();
    _exit(0);                           /* tools may still be running */
}
