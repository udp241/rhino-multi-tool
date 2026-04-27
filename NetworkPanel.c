/**
 * Rhino's Multi Tool v12.1 - Streamlined Edition
 * 6 Network Tools, Dark Title Bar, Breathing Accent Border, Persistent Settings
 * Tools: PORT SCAN, TCP PING, ICMP PING, DNS, ISP/GEO, UPSTREAM
 *
 * v12.1: removed redundant title band (title bar already shows app name),
 *        UI overhaul pass (flat tool tabs, unified action buttons, sidebar
 *        panel hierarchy, accent-dot status bar, gradient progress, empty-
 *        state watermark, polished input chrome), and a breathing DWM
 *        border that pulses with the current accent (Win11+ only, matches
 *        the RhinoSniff BreathingBorderManager algorithm 1:1).
 *
 *        Fix pass: input focus ring uses a subtle neutral color when
 *        unfocused (was hardcoded C_STAT_BD red which eclipsed the input
 *        content). ISP/GEO tool now resolves its API hostname via DNS-
 *        over-HTTPS to Cloudflare 1.1.1.1 and fetches over raw-socket
 *        HTTP to bypass the hosts-file block RhinoGPS installs on common
 *        geolocation endpoints.
 *
 * Compile: windres rhino.rc -o rhino.o
 *          gcc NetworkPanel.c rhino.o -o RhinoMultiTool.exe -static -lws2_32 -liphlpapi -lcomctl32 -lgdi32 -lwininet -ldwmapi -luxtheme -mwindows -O2
 */

#define _WIN32_WINNT 0x0600
#define WINVER 0x0600

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commctrl.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <wininet.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <richedit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <ctype.h>
#include <stdarg.h>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

#define APP_WIDTH       1520
#define APP_HEIGHT      980
#define MIN_WIDTH       900
#define MIN_HEIGHT      650
#define SIDEBAR_WIDTH   195
#define SIDEBAR_THRESHOLD 1150
#define NUM_TOOLS       6
#define MAX_OUTPUT      65000
#define PING_HISTORY    100
#define SETTINGS_MAGIC  0x52484E4F

/* ---- settings ---- */
typedef struct {
    int nTheme, nPortTimeout, nPingTimeout, nScanDelay;
    BOOL bShowGraph, bShowHistory, bSoundOnComplete;
    BOOL bToolVisible[NUM_TOOLS];
} Settings;

Settings g_Settings = {0, 500, 1000, 15, TRUE, TRUE, FALSE, {TRUE,TRUE,TRUE,TRUE,TRUE,TRUE}};
BOOL g_bSettingsOpen = FALSE;
HWND g_hSettingsWnd = NULL;
BOOL g_bSidebarVisible = TRUE;
int g_nWinWidth = APP_WIDTH, g_nWinHeight = APP_HEIGHT;

/* ---- themes ---- */
typedef struct { COLORREF accent, accentLt, accentGlow, header, header2, btnSel, btnAct, progFg, progGlow, graphLine, liveBg, titleBar; } Theme;
Theme g_Themes[] = {
    {RGB(150,28,42), RGB(210,55,75), RGB(255,85,105), RGB(70,10,20), RGB(40,6,12), RGB(105,25,40), RGB(28,75,42), RGB(155,38,58), RGB(215,58,78), RGB(195,55,75), RGB(28,8,15), RGB(60,12,20)},
    {RGB(28,80,150), RGB(55,120,210), RGB(85,150,255), RGB(10,30,70), RGB(6,18,40), RGB(25,60,105), RGB(28,75,42), RGB(38,90,155), RGB(58,120,215), RGB(55,120,195), RGB(8,15,28), RGB(12,25,55)},
    {RGB(28,130,60), RGB(55,180,85), RGB(85,220,115), RGB(10,50,20), RGB(6,30,12), RGB(25,90,45), RGB(28,75,42), RGB(38,130,68), RGB(58,180,98), RGB(55,160,85), RGB(8,22,12), RGB(12,45,20)},
    {RGB(100,40,150), RGB(140,70,200), RGB(180,100,255), RGB(40,15,60), RGB(25,8,38), RGB(75,35,105), RGB(28,75,42), RGB(110,50,155), RGB(150,80,205), RGB(130,70,180), RGB(18,8,25), RGB(40,15,55)},
    {RGB(180,80,20), RGB(220,120,40), RGB(255,160,70), RGB(70,30,8), RGB(45,18,4), RGB(130,60,20), RGB(28,75,42), RGB(180,90,30), RGB(220,130,50), RGB(200,100,40), RGB(25,12,6), RGB(60,25,10)},
    {RGB(20,130,150), RGB(40,180,200), RGB(70,220,240), RGB(8,50,60), RGB(4,30,38), RGB(18,100,115), RGB(28,75,42), RGB(30,140,160), RGB(50,190,210), RGB(40,170,190), RGB(6,20,24), RGB(10,45,55)}
};

/* ---- base colors ---- */
#define C_BG            RGB(8,6,10)
#define C_PANEL         RGB(18,14,22)
#define C_INPUT         RGB(28,22,34)
#define C_OUTPUT        RGB(5,4,7)
#define C_BTN_RUN       RGB(22,90,48)
#define C_BTN_RUN_LT    RGB(38,145,72)
#define C_BTN_STOP      RGB(125,28,28)
#define C_BTN_NORM      RGB(48,18,28)
#define C_TEXT          RGB(248,244,252)
#define C_TEXT_DIM      RGB(105,95,115)
#define C_TEXT_LIVE     RGB(255,215,75)
#define C_TEXT_RUN      RGB(95,255,125)
#define C_TEXT_CYAN     RGB(75,215,255)
#define C_TEXT_OK       RGB(75,225,115)
#define C_PROG_BG      RGB(25,18,30)
#define C_STAT_BG      RGB(22,16,28)
#define C_STAT_BD      RGB(70,30,45)
#define C_GRAPH_BG     RGB(12,8,16)
#define C_GRAPH_GRID   RGB(38,28,42)
#define C_QUAL_LOW     RGB(215,55,55)
#define C_QUAL_MED     RGB(215,175,55)
#define C_QUAL_HIGH    RGB(55,215,95)
#define C_HIDDEN_BG    RGB(15,10,18)
#define C_HIDDEN_TEXT  RGB(80,60,90)
#define C_SETTINGS_BG  RGB(12,10,16)
#define C_SCROLLBAR    RGB(35,20,28)

#define T g_Themes[g_Settings.nTheme]

/* ---- control IDs ---- */
#define ID_TOOL_BASE    1001
#define ID_INPUT_HOST   2001
#define ID_INPUT_PORT   2002
#define ID_INPUT_PORT2  2003
#define ID_BTN_RUN      2010
#define ID_BTN_STOP     2011
#define ID_BTN_CLEAR    2012
#define ID_BTN_EXPORT   2013
#define ID_BTN_PRESET   2014
#define ID_BTN_SETTINGS 2015
#define ID_OUTPUT       2020
#define ID_PROGRESS     2040
#define ID_LIVE         2050
#define ID_TIMER        3001
#define ID_TIMER_GLOW   3002    /* breathing DWM border tick (50ms) */

/* ---- Breathing border (ported from RhinoSniff BreathingBorderManager.cs,
 * which was itself ported from rhinossh_darkmode.c glow timer).
 * Same algorithm: wall-clock sine over a fixed cycle, endpoints derived
 * from the current accent, foreground window pulses, others hold dim. */
#define GLOW_CYCLE_MS   1800
#define GLOW_TICK_MS    50

/* ---- tool state ---- */
typedef struct {
    volatile BOOL bRunning, bStop;
    HANDLE hThread;
    CRITICAL_SECTION cs;
    char szOutput[MAX_OUTPUT];
    int nOutLen;
    char szLive[256], szTarget[128];
    int nProgress, nCurPort, nOpenPorts, nScanned, nTotal, nPingSeq, nPingOK;
    /* Fine-grained progress (0.0-1.0). Port scans with huge ranges
     * (e.g. 1-65535) round the integer nProgress to 0 until ~port 656,
     * which makes the bar and label sit at "0%" for ages. Tools that
     * can compute a true fraction set this; the render prefers it. */
    double dProgress;
    double dLastPing, dMinPing, dMaxPing, dAvgPing, dJitter, dSpeed, dUpstreamAvg;
    DWORD dwStart;
    int nUpstreamOK, nUpstreamTotal;
} ToolState;

/* ---- globals ---- */
HWND g_hWnd, g_hToolBtns[NUM_TOOLS], g_hInputHost, g_hInputPort, g_hInputPort2;
HWND g_hFocusedEdit = NULL;  /* v12.1 — drives the accent focus ring */
HWND g_hLblHost, g_hLblPort, g_hLblPort2;
HWND g_hBtnRun, g_hBtnStop, g_hBtnClear, g_hBtnExport, g_hBtnPreset, g_hBtnSettings;
HWND g_hOutput, g_hProgress, g_hLive, g_hStats, g_hActivity, g_hGraph, g_hSysInfo, g_hQuality, g_hJitter, g_hHistory;
HFONT g_fUI, g_fMono, g_fTitle, g_fTool, g_fSmall, g_fBig, g_fStats, g_fLarge, g_fTiny;
HBRUSH g_brBg, g_brPanel, g_brInput, g_brOutput, g_brStat, g_brScroll;

int g_nTool = 0;
ToolState g_Tools[NUM_TOOLS];
CRITICAL_SECTION g_csScan;
volatile LONG g_nNextPort = 0, g_nScanned = 0, g_nOpen = 0;
double g_dPingHist[PING_HISTORY] = {0};
int g_nPingIdx = 0;
char g_szLocalIP[64] = "???", g_szHostname[128] = "???", g_szGateway[64] = "???", g_szDNS[64] = "???";
BOOL g_bSysInfoRevealed = FALSE;

typedef struct { char target[64], tool[16], result[32], time[20]; } HistoryEntry;
HistoryEntry g_History[10];
int g_nHistoryCount = 0;

const char* g_szTools[] = {"PORT SCAN", "TCP PING", "ICMP PING", "DNS", "ISP/GEO", "UPSTREAM"};
const char* g_szThemes[] = {"Red", "Blue", "Green", "Purple", "Orange", "Cyan"};

typedef struct { const char* name; int start, end; } PortPreset;
PortPreset g_Presets[] = {{"Common",1,1024}, {"Web",80,8443}, {"DB",3306,5432}, {"Full",1,65535}, {"Top100",1,100}, {"SSH",20,22}};

/* (upstream targets removed - BGP tool uses RIPEstat API) */

/* Forward declarations — FetchAPI / GetHolderName / JsonStr are defined
 * below in the BGP section but the ISP tool uses them too so it can
 * reuse the proven WinInet path instead of the fragile DoH + raw-socket
 * approach that was crashing. */
static char* FetchAPI(HINTERNET hNet, const char* url, DWORD maxSize);
static void  GetHolderName(HINTERNET hNet, int asn, char* name, int nameSz);
static void  JsonStr(const char* start, const char* end, const char* key, char* out, int sz);

/* ==== HELPERS ==== */

/* Dark scrollbar support - uses undocumented uxtheme ordinals for Win10 1809+ */
typedef enum { Default, AllowDark, ForceDark, ForceLight, Max } PreferredAppMode;
static void EnableDarkScrollbars(void) {
    HMODULE hUx = GetModuleHandle("uxtheme.dll");
    if (!hUx) return;
    /* Ordinal 135 = SetPreferredAppMode (Win10 1903+) */
    typedef PreferredAppMode (WINAPI *fnSetPreferredAppMode)(PreferredAppMode);
    fnSetPreferredAppMode setMode = (fnSetPreferredAppMode)GetProcAddress(hUx, MAKEINTRESOURCEA(135));
    if (setMode) setMode(ForceDark);
}

static void ApplyDarkTheme(HWND hwnd) {
    SetWindowTheme(hwnd, L"DarkMode_Explorer", NULL);
}

/* ============================================================
 *  BREATHING BORDER (1:1 port of BreathingBorderManager.cs)
 * ============================================================
 * Two registered windows (main + settings). Dim/bright endpoints
 * rebuild whenever the theme accent changes. Foreground window
 * pulses between dim and bright; background windows hold dim.
 * Silent no-op on Win10 (build < 22000) — DWMWA_BORDER_COLOR
 * isn't honored there.
 */
#define GLOW_MAX_WINDOWS 4
typedef struct {
    HWND hwnd;
    DWORD lastColorref;   /* cached to skip redundant DWM calls */
} GlowReg;

static GlowReg g_Glow[GLOW_MAX_WINDOWS];
static int g_nGlow = 0;
static COLORREF g_glowDim    = RGB(0, 0, 0);
static COLORREF g_glowBright = RGB(0, 0, 0);
static COLORREF g_glowCurrent = RGB(0, 0, 0); /* latest lit color — read by
                                                 custom-framed popup windows
                                                 (no DWM border) to track
                                                 the same phase. */
static BOOL g_bGlowWin11 = FALSE;

static BOOL DetectWin11(void) {
    /* Build >= 22000 is the Win11 cutoff for DWMWA_BORDER_COLOR.
     * RtlGetVersion takes RTL_OSVERSIONINFOW* which is layout-identical
     * to OSVERSIONINFOW. Passing via void* avoids pulling in winternl.h. */
    typedef LONG (WINAPI *fnRtlGetVersion)(void*);
    HMODULE h = GetModuleHandle("ntdll.dll");
    if (!h) return FALSE;
    fnRtlGetVersion p = (fnRtlGetVersion)GetProcAddress(h, "RtlGetVersion");
    if (!p) return FALSE;
    OSVERSIONINFOW ovi;
    memset(&ovi, 0, sizeof(ovi));
    ovi.dwOSVersionInfoSize = sizeof(ovi);
    p(&ovi);
    return ovi.dwBuildNumber >= 22000;
}

/* Recompute dim/bright from the current theme accent. Dim = accent × 0.5,
 * bright = halfway between accent and white. Called on startup and on
 * every theme swap. Forces lastColorref reset so the next tick re-applies. */
static void ComputeGlowEndpoints(void) {
    COLORREF a = T.accent;
    BYTE ar = GetRValue(a), ag = GetGValue(a), ab = GetBValue(a);
    g_glowDim    = RGB(ar / 2, ag / 2, ab / 2);
    g_glowBright = RGB(ar + (255 - ar) / 2,
                       ag + (255 - ag) / 2,
                       ab + (255 - ab) / 2);
    for (int i = 0; i < g_nGlow; i++) g_Glow[i].lastColorref = 0xFFFFFFFF;
}

/* Wall-clock sine phase in [0, 1]. Same formula as glow_color_at() in
 * rhinossh_darkmode.c: map ms-in-cycle → sine → normalize to [0,1]. */
static double GlowSine01(void) {
    DWORD ms = GetTickCount() % GLOW_CYCLE_MS;
    double phase = (double)ms / (double)GLOW_CYCLE_MS;
    return (sin(phase * 2.0 * 3.14159265358979323846) + 1.0) * 0.5;
}

static COLORREF GlowLerp(COLORREF a, COLORREF b, double t) {
    int ar = GetRValue(a), ag = GetGValue(a), ab = GetBValue(a);
    int br = GetRValue(b), bg = GetGValue(b), bb = GetBValue(b);
    return RGB(
        ar + (int)((br - ar) * t),
        ag + (int)((bg - ag) * t),
        ab + (int)((bb - ab) * t));
}

static void RegisterGlowWindow(HWND h) {
    if (!h) return;
    for (int i = 0; i < g_nGlow; i++) if (g_Glow[i].hwnd == h) return;
    if (g_nGlow >= GLOW_MAX_WINDOWS) return;
    g_Glow[g_nGlow].hwnd = h;
    g_Glow[g_nGlow].lastColorref = 0xFFFFFFFF;
    g_nGlow++;
}

static void UnregisterGlowWindow(HWND h) {
    for (int i = 0; i < g_nGlow; i++) {
        if (g_Glow[i].hwnd == h) {
            for (int j = i; j < g_nGlow - 1; j++) g_Glow[j] = g_Glow[j + 1];
            g_nGlow--;
            return;
        }
    }
}

/* Timer tick — mirrors glow_timer_proc() in rhinossh_darkmode.c.
 * Foreground window gets the lit (pulsing) color, others get dim.
 * Also publishes g_glowCurrent for custom-framed popup windows
 * (e.g. Settings dialog) that paint their own border. */
static void GlowTick(void) {
    COLORREF lit = GlowLerp(g_glowDim, g_glowBright, GlowSine01());
    g_glowCurrent = lit;

    /* Custom-framed popup: Settings. Invalidate only the 2px ring so the
     * trackbars/radios/checkboxes don't flicker. Safe to call whether the
     * window is open or not — if NULL, we skip. */
    if (g_hSettingsWnd && IsWindow(g_hSettingsWnd)) {
        RECT rc;
        GetClientRect(g_hSettingsWnd, &rc);
        RECT top = {0, 0, rc.right, 2};
        RECT bot = {0, rc.bottom - 2, rc.right, rc.bottom};
        RECT lft = {0, 0, 2, rc.bottom};
        RECT rgt = {rc.right - 2, 0, rc.right, rc.bottom};
        InvalidateRect(g_hSettingsWnd, &top, FALSE);
        InvalidateRect(g_hSettingsWnd, &bot, FALSE);
        InvalidateRect(g_hSettingsWnd, &lft, FALSE);
        InvalidateRect(g_hSettingsWnd, &rgt, FALSE);
    }

    /* DWM border (Win11 only). On Win10, the popup repaint above is the
     * only breathing feedback the user gets. */
    if (!g_bGlowWin11) return;
    HWND fg = GetForegroundWindow();
    for (int i = 0; i < g_nGlow; i++) {
        if (!IsWindow(g_Glow[i].hwnd)) continue;
        COLORREF desired = (g_Glow[i].hwnd == fg) ? lit : g_glowDim;
        if (desired != g_Glow[i].lastColorref) {
            DwmSetWindowAttribute(g_Glow[i].hwnd, DWMWA_BORDER_COLOR,
                                  &desired, sizeof(desired));
            g_Glow[i].lastColorref = desired;
        }
    }
}

void SetDarkTitleBar(HWND hwnd) {
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));
    COLORREF captionColor = T.titleBar;
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &captionColor, sizeof(captionColor));
    /* Border color is driven by GlowTick() every 50ms on Win11+.
     * Do not set it here or we'd clobber the pulse with a static color
     * for one tick after every theme change / app focus event. */
}

/* Word break proc: treat dots/colons as word chars so double-click selects full IPs */
static int CALLBACK OutputWordBreak(wchar_t *lpch, int ichCurrent, int cch, int code) {
    #define IP_CH(c) (((c)>=L'0'&&(c)<=L'9')||((c)>=L'a'&&(c)<=L'z')||((c)>=L'A'&&(c)<=L'Z')||(c)==L'.'||(c)==L':'||(c)==L'-'||(c)==L'_')
    if (code == WB_ISDELIMITER) {
        return (ichCurrent >= 0 && ichCurrent < cch) ? !IP_CH(lpch[ichCurrent]) : 1;
    }
    if (code == WB_LEFT || code == WB_MOVEWORDLEFT) {
        int i = ichCurrent;
        while (i > 0 && IP_CH(lpch[i - 1])) i--;
        return i;
    }
    if (code == WB_RIGHT || code == WB_MOVEWORDRIGHT) {
        int i = ichCurrent;
        while (i < cch && IP_CH(lpch[i])) i++;
        while (i < cch && !IP_CH(lpch[i])) i++;
        return i;
    }
    #undef IP_CH
    return ichCurrent;
}

/* ============================================================
 *  v12.1 — Color escape system for tool output
 * ============================================================
 * Output buffer (szOutput) stores plain text with inline 2-byte
 * escape sequences: 0x01 followed by a palette letter. Tool_Append
 * renders the sequence as colored runs in the RichEdit control;
 * UpdateUI re-renders on tool switch; ExportResults strips them
 * so saved .txt files are clean.
 *
 * Letters (case sensitive):
 *   W  default white    (C_TEXT)
 *   D  dim gray         — labels / subdued prose
 *   C  cyan             — section headers, banners
 *   Y  yellow           — IP addresses, numbers worth highlighting
 *   G  green            — success / "up" / ok values
 *   R  red              — errors, "that bitch got hit!!", warnings
 *   B  blue             — secondary values (TTL, ports when secondary)
 *   M  magenta          — ASN / ISP / organization info
 *   O  orange           — coordinates, unit-bearing floats
 */
#define TC_DEFAULT  RGB(248, 244, 252)
#define TC_DIM      RGB(140, 140, 150)
#define TC_CYAN     RGB(100, 220, 240)
#define TC_YELLOW   RGB(255, 215,  75)
#define TC_GREEN    RGB( 95, 255, 125)
#define TC_RED      RGB(255, 100, 100)
#define TC_BLUE     RGB(100, 170, 255)
#define TC_MAGENTA  RGB(200, 140, 255)
#define TC_ORANGE   RGB(255, 175, 100)

/* Inline escape-code macros for readable colored Tool_Append strings.
 * Split into two string literals so the compiler doesn't greedy-parse
 * `\x01C` as the single hex char 0x1C — "\x01" ends the hex escape,
 * then "C" is a plain letter, and adjacent string literals concatenate. */
#define CC "\x01" "C"   /* cyan     — banners / headers            */
#define CY "\x01" "Y"   /* yellow   — IPs, highlighted numbers     */
#define CG "\x01" "G"   /* green    — success / OK / live values   */
#define CR "\x01" "R"   /* red      — errors, warnings, "got hit"  */
#define CB "\x01" "B"   /* blue     — secondary (TTL, ports)       */
#define CM "\x01" "M"   /* magenta  — ASN / ISP / organization     */
#define CO "\x01" "O"   /* orange   — coordinates, unit floats     */
#define CD "\x01" "D"   /* dim gray — subdued labels               */
#define CW "\x01" "W"   /* white    — return to default            */

static COLORREF ColorForEsc(char c) {
    switch (c) {
        case 'D': return TC_DIM;
        case 'C': return TC_CYAN;
        case 'Y': return TC_YELLOW;
        case 'G': return TC_GREEN;
        case 'R': return TC_RED;
        case 'B': return TC_BLUE;
        case 'M': return TC_MAGENTA;
        case 'O': return TC_ORANGE;
        case 'W': default: return TC_DEFAULT;
    }
}

/* Map a palette letter to a 1-based RTF color-table index. Order must
 * match the \colortbl block produced by RenderColored below. Index 0
 * means "use default", so our palette entries start at 1. */
static int ColorIdxForEsc(char c) {
    switch (c) {
        case 'W': return 1;  /* default white */
        case 'D': return 2;  /* dim gray     */
        case 'C': return 3;  /* cyan         */
        case 'Y': return 4;  /* yellow       */
        case 'G': return 5;  /* green        */
        case 'R': return 6;  /* red          */
        case 'B': return 7;  /* blue         */
        case 'M': return 8;  /* magenta      */
        case 'O': return 9;  /* orange       */
        default:  return 1;
    }
}

/* Legacy no-op — kept because some callers outside RenderColored still
 * reference it. New code should not use this. */
static void WriteColoredChunk(const char* src, int len, COLORREF color) {
    (void)src; (void)len; (void)color;
}

/* RTF-stream bridge for EM_STREAMIN. Hands over a char buffer + cursor
 * to the RichEdit; the control calls this repeatedly until we return
 * end-of-data. One cb_bytes_left counter drives the cursor forward. */
typedef struct {
    const char* data;
    long        len;
    long        pos;
} RtfStream;

static DWORD CALLBACK RtfStreamCb(DWORD_PTR cookie, LPBYTE pbBuff, LONG cb, LONG* pcb) {
    RtfStream* rs = (RtfStream*)cookie;
    long remain = rs->len - rs->pos;
    if (remain <= 0) { *pcb = 0; return 0; }
    long n = cb < remain ? cb : remain;
    memcpy(pbBuff, rs->data + rs->pos, n);
    rs->pos += n;
    *pcb = n;
    return 0;
}

/* Walk the color-escape-tagged source and render it as one RTF document
 * pushed to the RichEdit in a single EM_STREAMIN call. Per-chunk
 * SendMessage+EM_SETSEL inserts had persistent races (selection drift,
 * length-cache lag, UI flooding, truncation). EM_STREAMIN hands the
 * whole payload to RichEdit at once and lets it do its own parsing,
 * which is atomic and deterministic.
 *
 * The RTF header defines a mono font (Consolas) + a color table
 * whose indices match ColorIdxForEsc above. Body emits each chunk as
 * "\cfN <text>" runs, escaping backslash/braces and converting
 * non-ASCII bytes to \'hh escapes. Newlines become \line. */
static void RenderColored(const char* s) {
    if (!s || !*s || !g_hOutput) return;

    /* RTF body buffer. Each source byte expands to at most ~7 bytes
     * when escaped (\cf9<space> or \'FF). Start generous; grow if
     * needed. */
    size_t srcLen = strlen(s);
    size_t cap = 1024 + srcLen * 8;
    char* rtf = (char*)malloc(cap);
    if (!rtf) return;

    /* Header + color table. Indices here MUST match ColorIdxForEsc. */
    int n = snprintf(rtf, cap,
        "{\\rtf1\\ansi\\ansicpg1252\\deff0"
        "{\\fonttbl{\\f0\\fmodern\\fcharset0 Consolas;}}"
        "{\\colortbl;"
        "\\red248\\green244\\blue252;"  /* 1 W default  */
        "\\red140\\green140\\blue150;"  /* 2 D dim      */
        "\\red100\\green220\\blue240;"  /* 3 C cyan     */
        "\\red255\\green215\\blue75;"   /* 4 Y yellow   */
        "\\red95\\green255\\blue125;"   /* 5 G green    */
        "\\red255\\green100\\blue100;"  /* 6 R red      */
        "\\red100\\green170\\blue255;"  /* 7 B blue     */
        "\\red200\\green140\\blue255;"  /* 8 M magenta  */
        "\\red255\\green175\\blue100;"  /* 9 O orange   */
        "}"
        "\\f0\\fs20\\cf1 ");

    int cur = 1;  /* currently-active color index */

    /* Helper macro that emits one byte to rtf, growing the buffer
     * if necessary. `ch` is a C expression. */
    #define PUTC(ch) do {                                         \
        if ((size_t)n + 1 >= cap) {                               \
            cap *= 2;                                             \
            char* t = (char*)realloc(rtf, cap);                   \
            if (!t) { free(rtf); return; }                        \
            rtf = t;                                              \
        }                                                         \
        rtf[n++] = (char)(ch);                                    \
    } while (0)

    #define PUTS(str) do {                                        \
        const char* _p = (str);                                   \
        while (*_p) { PUTC(*_p); _p++; }                          \
    } while (0)

    for (size_t i = 0; i < srcLen; i++) {
        unsigned char b = (unsigned char)s[i];

        /* Color-escape: \x01 followed by palette letter. */
        if (b == 0x01 && i + 1 < srcLen) {
            int idx = ColorIdxForEsc(s[i + 1]);
            if (idx != cur) {
                char sw[16];
                int sl = snprintf(sw, sizeof(sw), "\\cf%d ", idx);
                /* ensure capacity */
                if ((size_t)(n + sl + 1) >= cap) {
                    cap = (size_t)(n + sl + 1) * 2;
                    char* t = (char*)realloc(rtf, cap);
                    if (!t) { free(rtf); return; }
                    rtf = t;
                }
                memcpy(rtf + n, sw, sl);
                n += sl;
                cur = idx;
            }
            i++;  /* skip palette letter */
            continue;
        }

        /* Line breaks — RTF uses \line for soft break or \par for
         * paragraph. \par is the right match for our output's \r\n. */
        if (b == '\r') continue;  /* drop CR; the \n below emits \par */
        if (b == '\n') { PUTS("\\par\n"); continue; }

        /* Escape RTF metacharacters. */
        if (b == '\\' || b == '{' || b == '}') { PUTC('\\'); PUTC((char)b); continue; }

        /* Plain ASCII printable passes through. */
        if (b >= 0x20 && b < 0x80) { PUTC((char)b); continue; }

        /* High-bit / control bytes — RTF hex escape. */
        char he[8];
        int hl = snprintf(he, sizeof(he), "\\'%02X", b);
        if ((size_t)(n + hl + 1) >= cap) {
            cap = (size_t)(n + hl + 1) * 2;
            char* t = (char*)realloc(rtf, cap);
            if (!t) { free(rtf); return; }
            rtf = t;
        }
        memcpy(rtf + n, he, hl); n += hl;
    }

    #undef PUTS
    #undef PUTC

    /* Close document. */
    if ((size_t)(n + 4) >= cap) {
        cap = (size_t)(n + 4) + 8;
        char* t = (char*)realloc(rtf, cap);
        if (!t) { free(rtf); return; }
        rtf = t;
    }
    rtf[n++] = '}';
    rtf[n]   = 0;

    /* One-shot push to RichEdit. SFF_SELECTION inserts at the current
     * selection (we leave the caret at end; see caller). SF_RTF means
     * the stream is RTF — RichEdit parses the \colortbl and applies
     * per-run colors natively. */
    SendMessage(g_hOutput, EM_SETSEL, (WPARAM)MAXLONG, (LPARAM)MAXLONG);

    RtfStream rs;
    rs.data = rtf;
    rs.len  = n;
    rs.pos  = 0;

    EDITSTREAM es;
    es.dwCookie    = (DWORD_PTR)&rs;
    es.dwError     = 0;
    es.pfnCallback = RtfStreamCb;

    SendMessage(g_hOutput, EM_STREAMIN, SF_RTF | SFF_SELECTION, (LPARAM)&es);

    free(rtf);
}

/* Crash trace — writes a timestamped line to %TEMP%\rhinomt.log and
 * flushes immediately. Used to find the last step reached before a
 * crash / hang. Open+close each call so nothing stays buffered. */
static void Trace(const char* fmt, ...) {
    char path[MAX_PATH];
    if (!GetTempPathA(MAX_PATH, path)) return;
    strncat(path, "rhinomt.log", MAX_PATH - strlen(path) - 1);
    FILE* f = fopen(path, "a");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "%02d:%02d:%02d.%03d [tid %lu] ",
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        GetCurrentThreadId());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fflush(f);
    fclose(f);
}

void Tool_Append(int t, const char* s) {
    ToolState* ts = &g_Tools[t];
    EnterCriticalSection(&ts->cs);
    int n = strlen(s);
    if (ts->nOutLen + n < MAX_OUTPUT - 1) {
        strcpy(ts->szOutput + ts->nOutLen, s);
        ts->nOutLen += n;
    }
    LeaveCriticalSection(&ts->cs);
    if (t == g_nTool) {
        RenderColored(s);
        SendMessage(g_hOutput, WM_VSCROLL, SB_BOTTOM, 0);
    }
}

/* Quiet variant — writes to the backing szOutput buffer only, never
 * touches the RichEdit control. Tools that emit many colored lines in a
 * burst (e.g. ISP/GEO's 15+ line render section) use this to avoid
 * flooding the UI thread with hundreds of per-chunk SendMessage calls
 * that stall the message loop. Call UpdateUI(t) after the burst to
 * render the whole buffer in one pass. */
void Tool_AppendQuiet(int t, const char* s) {
    ToolState* ts = &g_Tools[t];
    EnterCriticalSection(&ts->cs);
    int n = strlen(s);
    if (ts->nOutLen + n < MAX_OUTPUT - 1) {
        strcpy(ts->szOutput + ts->nOutLen, s);
        ts->nOutLen += n;
    }
    LeaveCriticalSection(&ts->cs);
}

void Tool_Clear(int t) {
    ToolState* ts = &g_Tools[t];
    EnterCriticalSection(&ts->cs);
    ts->szOutput[0] = 0;
    ts->nOutLen = 0;
    ts->nProgress = 0;
    ts->dProgress = -1.0;
    LeaveCriticalSection(&ts->cs);
    if (t == g_nTool) {
        SetWindowText(g_hOutput, "");
        /* Reapply default formatting after clear */
        CHARFORMAT cf = {0};
        cf.cbSize = sizeof(CHARFORMAT);
        cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
        cf.crTextColor = C_TEXT;
        cf.yHeight = 200;
        strcpy(cf.szFaceName, "Consolas");
        SendMessage(g_hOutput, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    }
}

void Tool_Live(int t, const char* s) {
    strncpy(g_Tools[t].szLive, s, 255); g_Tools[t].szLive[255] = 0;
    if (t == g_nTool) InvalidateRect(g_hLive, NULL, FALSE);
}

void Tool_Prog(int t, int p) {
    g_Tools[t].nProgress = p;
    /* Keep dProgress in sync when tools use the coarse setter — otherwise
     * a stale fine-grained value from a previous run would override the
     * render. Setting to -1 means "no fine value, use nProgress". */
    g_Tools[t].dProgress = -1.0;
    if (t == g_nTool) InvalidateRect(g_hProgress, NULL, FALSE);
}

void AddHistory(const char* target, const char* tool, const char* result) {
    if (g_nHistoryCount < 10) g_nHistoryCount++;
    for (int i = g_nHistoryCount - 1; i > 0; i--) g_History[i] = g_History[i - 1];
    strncpy(g_History[0].target, target, 63); g_History[0].target[63] = 0;
    strncpy(g_History[0].tool, tool, 15); g_History[0].tool[15] = 0;
    strncpy(g_History[0].result, result, 31); g_History[0].result[31] = 0;
    time_t now = time(NULL);
    strftime(g_History[0].time, 20, "%H:%M:%S", localtime(&now));
}

void UpdateAll(void) {
    InvalidateRect(g_hLive, NULL, FALSE);
    InvalidateRect(g_hProgress, NULL, FALSE);
    if (g_bSidebarVisible) {
        InvalidateRect(g_hStats, NULL, FALSE);
        InvalidateRect(g_hActivity, NULL, FALSE);
        if (g_Settings.bShowGraph) InvalidateRect(g_hGraph, NULL, FALSE);
        InvalidateRect(g_hQuality, NULL, FALSE);
        InvalidateRect(g_hJitter, NULL, FALSE);
        if (g_Settings.bShowHistory) InvalidateRect(g_hHistory, NULL, FALSE);
    }
    for (int i = 0; i < NUM_TOOLS; i++) InvalidateRect(g_hToolBtns[i], NULL, FALSE);
}

/* Write a dim, centered placeholder into the output control when the
 * current tool has no captured text yet. Keeps the giant output area
 * from looking like a dead black void. Uses PARAFORMAT alignment +
 * CHARFORMAT dim color for the watermark, which gets overwritten the
 * moment a tool actually appends output. */
static void ShowWatermarkIfEmpty(int t) {
    if (g_Tools[t].nOutLen > 0) return;
    /* Don't re-draw the watermark while the tool is actively running —
     * the worker thread will begin appending output imminently, and if
     * the watermark lands here first it stays above the real output
     * (and leaves behind its PFA_CENTER alignment which bleeds into
     * every subsequent Tool_Append). */
    if (g_Tools[t].bRunning) return;
    if (!g_hOutput) return;

    SetWindowText(g_hOutput, "");

    /* Pad vertically so the caption sits in roughly the middle third of
     * the available height. Calibrated against MIN_HEIGHT / typical sizes. */
    char buf[512];
    snprintf(buf, sizeof(buf),
        "\r\n\r\n\r\n\r\n\r\n\r\n\r\n"
        "%s\r\n\r\n"
        "Enter a target above and press RUN to begin.",
        g_szTools[t]);

    SendMessage(g_hOutput, EM_SETSEL, 0, 0);

    /* Center-align the whole inserted paragraph. */
    PARAFORMAT pf = {0};
    pf.cbSize = sizeof(pf);
    pf.dwMask = PFM_ALIGNMENT;
    pf.wAlignment = PFA_CENTER;
    SendMessage(g_hOutput, EM_SETPARAFORMAT, 0, (LPARAM)&pf);

    /* Dim text, slightly larger face for the tool-name caption. Consolas
     * keeps monospaced feel consistent with the real output. */
    CHARFORMAT cf = {0};
    cf.cbSize = sizeof(CHARFORMAT);
    cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
    cf.crTextColor = C_TEXT_DIM;
    cf.yHeight = 260;
    strcpy(cf.szFaceName, "Consolas");
    SendMessage(g_hOutput, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

    SendMessage(g_hOutput, EM_REPLACESEL, FALSE, (LPARAM)buf);

    /* Reset selection to top so the watermark is visible (no scroll). */
    SendMessage(g_hOutput, EM_SETSEL, 0, 0);
}

void UpdateUI(int t) {
    EnableWindow(g_hBtnRun, !g_Tools[t].bRunning);
    EnableWindow(g_hBtnStop, g_Tools[t].bRunning);
    /* Restore full text buffer for current tool */
    SetWindowText(g_hOutput, "");
    if (g_Tools[t].nOutLen > 0) {
        /* Reset paragraph alignment (watermark uses PFA_CENTER) + default
         * font face/size before rendering, since RenderColored only sets
         * per-run color — the font-face/size is inherited from whatever
         * was left at the cursor. */
        PARAFORMAT pf = {0};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_ALIGNMENT;
        pf.wAlignment = PFA_LEFT;
        SendMessage(g_hOutput, EM_SETSEL, 0, 0);
        SendMessage(g_hOutput, EM_SETPARAFORMAT, 0, (LPARAM)&pf);

        CHARFORMAT cf = {0};
        cf.cbSize = sizeof(CHARFORMAT);
        cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
        cf.crTextColor = C_TEXT;
        cf.yHeight = 200;
        strcpy(cf.szFaceName, "Consolas");
        SendMessage(g_hOutput, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);

        /* Parse color escapes and emit each colored run. */
        RenderColored(g_Tools[t].szOutput);
        SendMessage(g_hOutput, WM_VSCROLL, SB_BOTTOM, 0);
    } else {
        ShowWatermarkIfEmpty(t);
    }
    UpdateAll();
}

char* CleanHost(char* in) {
    char* p = in;
    while (*p == ' ') p++;
    if (strncmp(p, "https://", 8) == 0) p += 8;
    else if (strncmp(p, "http://", 7) == 0) p += 7;
    if (strncmp(p, "www.", 4) == 0) p += 4;
    static __thread char c[256];
    strncpy(c, p, 255); c[255] = 0;
    char* s = strchr(c, '/'); if (s) *s = 0;
    s = strchr(c, ':'); if (s) *s = 0;
    int l = strlen(c);
    while (l > 0 && (c[l - 1] == ' ' || c[l - 1] == '\r' || c[l - 1] == '\n')) c[--l] = 0;
    return c;
}

BOOL Resolve(const char* h, char* ip, int sz) {
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(h, NULL, &hints, &res) == 0 && res) {
        strncpy(ip, inet_ntoa(((struct sockaddr_in*)res->ai_addr)->sin_addr), sz - 1);
        ip[sz - 1] = 0;
        freeaddrinfo(res);
        return TRUE;
    }
    return FALSE;
}

BOOL IsIP(const char* s) {
    struct in_addr a;
    return inet_pton(AF_INET, s, &a) == 1;
}

const char* SvcName(int p) {
    switch (p) {
        case 21: return "FTP"; case 22: return "SSH"; case 23: return "TELNET"; case 25: return "SMTP";
        case 53: return "DNS"; case 80: return "HTTP"; case 110: return "POP3"; case 143: return "IMAP";
        case 443: return "HTTPS"; case 445: return "SMB"; case 993: return "IMAPS"; case 995: return "POP3S";
        case 1433: return "MSSQL"; case 1521: return "ORACLE"; case 3306: return "MYSQL"; case 3389: return "RDP";
        case 5432: return "PGSQL"; case 5900: return "VNC"; case 6379: return "REDIS"; case 8080: return "HTTP-ALT";
        case 8443: return "HTTPS-ALT"; case 27017: return "MONGODB"; default: return "";
    }
}

void ExtractJson(const char* j, const char* k, char* o, int sz) {
    o[0] = 0;
    char key[64];
    snprintf(key, 64, "\"%s\"", k);
    char* f = strstr(j, key);
    if (!f) return;
    f = strchr(f, ':');
    if (!f) return;
    f++;
    while (*f == ' ') f++;
    if (*f == '"') {
        f++;
        char* e = strchr(f, '"');
        if (e) { int l = min(e - f, sz - 1); strncpy(o, f, l); o[l] = 0; }
    } else {
        char* e = f;
        while (*e && *e != ',' && *e != '}') e++;
        int l = min(e - f, sz - 1);
        strncpy(o, f, l); o[l] = 0;
    }
}

void AddPingHist(double p) {
    g_dPingHist[g_nPingIdx] = p;
    g_nPingIdx = (g_nPingIdx + 1) % PING_HISTORY;
}

void GetSysInfo(void) {
    gethostname(g_szHostname, 128);
    struct addrinfo hints = {0}, *res;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo("8.8.8.8", "53", &hints, &res) == 0) {
        SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s != INVALID_SOCKET) {
            connect(s, res->ai_addr, (int)res->ai_addrlen);
            struct sockaddr_in local;
            int len = sizeof(local);
            getsockname(s, (struct sockaddr*)&local, &len);
            strcpy(g_szLocalIP, inet_ntoa(local.sin_addr));
            closesocket(s);
        }
        freeaddrinfo(res);
    }
    ULONG size = 0;
    GetAdaptersInfo(NULL, &size);
    PIP_ADAPTER_INFO info = (PIP_ADAPTER_INFO)malloc(size);
    if (GetAdaptersInfo(info, &size) == NO_ERROR)
        for (PIP_ADAPTER_INFO p = info; p; p = p->Next)
            if (strcmp(p->IpAddressList.IpAddress.String, g_szLocalIP) == 0) {
                strcpy(g_szGateway, p->GatewayList.IpAddress.String);
                break;
            }
    free(info);
    FIXED_INFO* fi = NULL;
    ULONG fis = 0;
    GetNetworkParams(NULL, &fis);
    fi = (FIXED_INFO*)malloc(fis);
    if (GetNetworkParams(fi, &fis) == NO_ERROR)
        strncpy(g_szDNS, fi->DnsServerList.IpAddress.String, 63); g_szDNS[63] = 0;
    free(fi);
}

void DrawGrad(HDC h, RECT* r, COLORREF c1, COLORREF c2, BOOL v) {
    int len = v ? r->bottom - r->top : r->right - r->left;
    for (int i = 0; i < len; i++) {
        float t = (float)i / max(1, len);
        COLORREF c = RGB(
            GetRValue(c1) + (int)((GetRValue(c2) - GetRValue(c1)) * t),
            GetGValue(c1) + (int)((GetGValue(c2) - GetGValue(c1)) * t),
            GetBValue(c1) + (int)((GetBValue(c2) - GetBValue(c1)) * t));
        HPEN p = CreatePen(PS_SOLID, 1, c);
        SelectObject(h, p);
        if (v) { MoveToEx(h, r->left, r->top + i, NULL); LineTo(h, r->right, r->top + i); }
        else   { MoveToEx(h, r->left + i, r->top, NULL); LineTo(h, r->left + i, r->bottom); }
        DeleteObject(p);
    }
}

void ShowPresetMenu(void) {
    HMENU hMenu = CreatePopupMenu();
    for (int i = 0; i < 6; i++) AppendMenu(hMenu, MF_STRING, 100 + i, g_Presets[i].name);
    POINT pt;
    GetCursorPos(&pt);
    int sel = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hWnd, NULL);
    DestroyMenu(hMenu);
    if (sel >= 100 && sel < 106) {
        char buf[16];
        sprintf(buf, "%d", g_Presets[sel - 100].start);
        SetWindowText(g_hInputPort, buf);
        sprintf(buf, "%d", g_Presets[sel - 100].end);
        SetWindowText(g_hInputPort2, buf);
    }
}

double TcpConnectTest(const char* host, int port, int timeout) {
    char ip[64];
    if (IsIP(host)) strcpy(ip, host);
    else if (!Resolve(host, ip, 64)) return -1;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return -1;
    u_long mode = 1;
    ioctlsocket(s, FIONBIO, &mode);
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = inet_addr(ip);
    sa.sin_port = htons(port);
    LARGE_INTEGER freq, t1, t2;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t1);
    connect(s, (struct sockaddr*)&sa, sizeof(sa));
    fd_set ws;
    FD_ZERO(&ws);
    FD_SET(s, &ws);
    struct timeval tv = {timeout / 1000, (timeout % 1000) * 1000};
    double result = -1;
    if (select(0, NULL, &ws, NULL, &tv) > 0) {
        int err = 0, len = sizeof(err);
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &len);
        if (err == 0) {
            QueryPerformanceCounter(&t2);
            result = (double)(t2.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
        }
    }
    closesocket(s);
    return result;
}

/* ==== SETTINGS PERSISTENCE ==== */

static void GetSettingsPath(char* out, int sz) {
    char* appdata = getenv("APPDATA");
    if (appdata) {
        snprintf(out, sz, "%s\\RhinoMultiTool", appdata);
        CreateDirectoryA(out, NULL);
        snprintf(out, sz, "%s\\RhinoMultiTool\\settings.dat", appdata);
    } else {
        strncpy(out, "settings.dat", sz);
    }
}

void SaveSettings(void) {
    char path[MAX_PATH];
    GetSettingsPath(path, MAX_PATH);
    FILE* f = fopen(path, "wb");
    if (f) {
        DWORD magic = SETTINGS_MAGIC;
        fwrite(&magic, sizeof(DWORD), 1, f);
        fwrite(&g_Settings, sizeof(Settings), 1, f);
        fclose(f);
    }
}

void LoadSettings(void) {
    char path[MAX_PATH];
    GetSettingsPath(path, MAX_PATH);
    FILE* f = fopen(path, "rb");
    if (f) {
        DWORD magic = 0;
        if (fread(&magic, sizeof(DWORD), 1, f) == 1 && magic == SETTINGS_MAGIC) {
            Settings tmp;
            if (fread(&tmp, sizeof(Settings), 1, f) == 1) {
                if (tmp.nTheme >= 0 && tmp.nTheme <= 5 &&
                    tmp.nPortTimeout >= 100 && tmp.nPortTimeout <= 2000 &&
                    tmp.nPingTimeout >= 500 && tmp.nPingTimeout <= 5000 &&
                    tmp.nScanDelay >= 5 && tmp.nScanDelay <= 200) {
                    g_Settings = tmp;
                }
            }
        }
        fclose(f);
    }
}

/* ==== LAYOUT ==== */

void LayoutControls(int w, int h) {
    g_nWinWidth = w;
    g_nWinHeight = h;
    g_bSidebarVisible = (w >= SIDEBAR_THRESHOLD);
    int sidebarW = g_bSidebarVisible ? SIDEBAR_WIDTH : 0;
    int contentW = w - sidebarW - 30;

    int btnW = 110, btnH = 30, btnGap = 4;
    int btnsPerRow = (contentW + btnGap) / (btnW + btnGap);
    if (btnsPerRow < 3) btnsPerRow = 3;
    if (btnsPerRow > NUM_TOOLS) btnsPerRow = NUM_TOOLS;

    int visIdx = 0;
    for (int i = 0; i < NUM_TOOLS; i++) {
        if (!g_Settings.bToolVisible[i]) { ShowWindow(g_hToolBtns[i], SW_HIDE); continue; }
        int row = visIdx / btnsPerRow, col = visIdx % btnsPerRow;
        /* v12.1: header band removed — tool tabs start 12px from the top
         * instead of 52. Every Y below derives from this via `toolRows`. */
        int bx = 15 + col * (btnW + btnGap), by = 12 + row * (btnH + 4);
        if (bx + btnW <= w - sidebarW - 10) {
            MoveWindow(g_hToolBtns[i], bx, by, btnW, btnH, TRUE);
            ShowWindow(g_hToolBtns[i], SW_SHOW);
        } else ShowWindow(g_hToolBtns[i], SW_HIDE);
        visIdx++;
    }
    int visibleCount = max(visIdx, 1);
    int toolRows = (visibleCount + btnsPerRow - 1) / btnsPerRow;
    int liveY = 12 + toolRows * (btnH + 4) + 8;

    MoveWindow(g_hLive, 15, liveY, contentW, 45, TRUE);

    int iy = liveY + 55;
    int inputW = min(contentW - 230, 550);

    /* v12.1 (fix): inputs moved down 2px from iy+16 to iy+18. The label
     * above the input has height 16 ending at iy+16, so the input's old
     * top of iy+16 left zero clearance for the focus-ring frame (which
     * is drawn 1px outside the edit = y=iy+15). That ring pixel landed
     * inside the label's client rect, and the label's own paint
     * overwrote it every cycle — giving the U-shaped "missing top"
     * artifact on all three inputs. 2px gap gives the ring somewhere
     * safe to live. Button row follows suit to preserve original
     * vertical rhythm. */
    MoveWindow(g_hLblHost, 20, iy, 80, 16, TRUE);
    MoveWindow(g_hInputHost, 20, iy + 18, inputW, 32, TRUE);
    MoveWindow(g_hLblPort, inputW + 35, iy, 60, 16, TRUE);
    MoveWindow(g_hInputPort, inputW + 35, iy + 18, 70, 32, TRUE);
    MoveWindow(g_hLblPort2, inputW + 115, iy, 60, 16, TRUE);
    MoveWindow(g_hInputPort2, inputW + 115, iy + 18, 70, 32, TRUE);

    int by2 = iy + 57;
    MoveWindow(g_hBtnRun, 20, by2, 80, 40, TRUE);
    MoveWindow(g_hBtnStop, 108, by2, 80, 40, TRUE);
    MoveWindow(g_hBtnClear, 196, by2, 65, 40, TRUE);
    MoveWindow(g_hBtnExport, 269, by2, 65, 40, TRUE);
    MoveWindow(g_hBtnPreset, 342, by2, 65, 40, TRUE);
    MoveWindow(g_hBtnSettings, 415, by2, 75, 40, TRUE);

    int progW = contentW - 520;
    if (progW < 80) progW = 80;
    MoveWindow(g_hProgress, 510, by2 + 5, progW, 30, TRUE);

    int oy = by2 + 50;
    MoveWindow(g_hOutput, 15, oy, contentW, h - oy - 15, TRUE);

    if (g_bSidebarVisible) {
        int sx = w - SIDEBAR_WIDTH + 5;
        MoveWindow(g_hStats, sx, liveY, 175, 100, TRUE);
        MoveWindow(g_hActivity, sx, liveY + 108, 175, 85, TRUE);
        MoveWindow(g_hGraph, sx, liveY + 201, 175, 110, TRUE);
        MoveWindow(g_hQuality, sx, liveY + 319, 85, 70, TRUE);
        MoveWindow(g_hJitter, sx + 90, liveY + 319, 85, 70, TRUE);
        MoveWindow(g_hSysInfo, sx, liveY + 397, 175, 75, TRUE);
        MoveWindow(g_hHistory, sx, liveY + 480, 175, 90, TRUE);
        ShowWindow(g_hStats, SW_SHOW);
        ShowWindow(g_hActivity, SW_SHOW);
        ShowWindow(g_hGraph, g_Settings.bShowGraph ? SW_SHOW : SW_HIDE);
        ShowWindow(g_hQuality, SW_SHOW);
        ShowWindow(g_hJitter, SW_SHOW);
        ShowWindow(g_hSysInfo, SW_SHOW);
        ShowWindow(g_hHistory, g_Settings.bShowHistory ? SW_SHOW : SW_HIDE);
    } else {
        ShowWindow(g_hStats, SW_HIDE); ShowWindow(g_hActivity, SW_HIDE); ShowWindow(g_hGraph, SW_HIDE);
        ShowWindow(g_hQuality, SW_HIDE); ShowWindow(g_hJitter, SW_HIDE); ShowWindow(g_hSysInfo, SW_HIDE);
        ShowWindow(g_hHistory, SW_HIDE);
    }
}

/* ==== TOOL 0: PORT SCAN (pScan style) ==== */

typedef struct { char ip[64]; int port; int timeout; int toolIdx; } SingleScanCtx;

DWORD WINAPI SinglePortWorker(LPVOID lp) {
    SingleScanCtx* ctx = (SingleScanCtx*)lp;
    int t = ctx->toolIdx;
    int port = ctx->port;
    char buf[256];

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        InterlockedIncrement(&g_nScanned);
        free(ctx);
        return 0;
    }

    u_long mode = 1;
    ioctlsocket(s, FIONBIO, &mode);

    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = inet_addr(ctx->ip);
    sa.sin_port = htons(port);

    connect(s, (struct sockaddr*)&sa, sizeof(sa));

    fd_set writeSet, exceptSet;
    FD_ZERO(&writeSet);
    FD_ZERO(&exceptSet);
    FD_SET(s, &writeSet);
    FD_SET(s, &exceptSet);

    struct timeval tv;
    tv.tv_sec = ctx->timeout / 1000;
    tv.tv_usec = (ctx->timeout % 1000) * 1000;

    int result = select(0, NULL, &writeSet, &exceptSet, &tv);

    if (result > 0 && FD_ISSET(s, &writeSet) && !FD_ISSET(s, &exceptSet)) {
        int optVal = 0, optLen = sizeof(optVal);
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&optVal, &optLen);
        if (optVal == 0) {
            InterlockedIncrement(&g_nOpen);
            const char* svc = SvcName(port);
            EnterCriticalSection(&g_csScan);
            if (svc[0])
                snprintf(buf, sizeof(buf), "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW " (" CM "%s" CW ")\r\n", ctx->ip, port, svc);
            else
                snprintf(buf, sizeof(buf), "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW "\r\n", ctx->ip, port);
            Tool_Append(t, buf);
            LeaveCriticalSection(&g_csScan);
        }
    }

    closesocket(s);
    InterlockedIncrement(&g_nScanned);
    free(ctx);
    return 0;
}

DWORD WINAPI PortScanThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], ip[64], buf[512];
    int p1, p2;

    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);
    char tmp[16];
    GetWindowText(g_hInputPort, tmp, 16); p1 = atoi(tmp);
    GetWindowText(g_hInputPort2, tmp, 16); p2 = atoi(tmp);
    if (p1 < 1) p1 = 1;
    if (p2 < 1) p2 = 1024;
    if (p1 > 65535) p1 = 65535;
    if (p2 > 65535) p2 = 65535;
    if (p2 < p1) { int x = p1; p1 = p2; p2 = x; }

    if (!*h) { Tool_Append(t, CR "  [!] Enter target" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }
    strncpy(ts->szTarget, h, 127); ts->szTarget[127] = 0;

    if (IsIP(h)) strcpy(ip, h);
    else if (!Resolve(h, ip, 64)) {
        Tool_Append(t, CR "  [!] DNS resolution failed" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                     Rhino's Port Scanner                     " CC "*\r\n"
        CC "  ****************************************************************\r\n\r\n");
    sprintf(buf, "  Target: " CY "%s" CW "\r\n", h); Tool_Append(t, buf);
    sprintf(buf, "  IP: " CY "%s" CW " | Ports: " CY "%d-%d" CW " | Timeout: " CB "%dms" CW " | Rate: " CB "%dms" CW "\r\n\r\n",
            ip, p1, p2, g_Settings.nPortTimeout, g_Settings.nScanDelay);
    Tool_Append(t, buf);

    g_nNextPort = 0; g_nScanned = 0; g_nOpen = 0;
    ts->nTotal = p2 - p1 + 1;
    ts->nScanned = 0; ts->nOpenPorts = 0;
    ts->dwStart = GetTickCount();

    int delay = g_Settings.nScanDelay;

    for (int port = p1; port <= p2 && !ts->bStop; port++) {
        ts->nCurPort = port;
        ts->nScanned = g_nScanned;
        ts->nOpenPorts = g_nOpen;

        DWORD el = GetTickCount() - ts->dwStart;
        ts->dSpeed = el > 0 ? (double)g_nScanned * 1000.0 / el : 0;
        ts->nProgress = ((port - p1 + 1) * 100) / ts->nTotal;
        ts->dProgress = (double)(port - p1 + 1) / (double)ts->nTotal;

        sprintf(buf, "[Scan] -> Trying %s | %d  (%d/%d, %d open)", ip, port, (int)g_nScanned, ts->nTotal, (int)g_nOpen);
        Tool_Live(t, buf);

        SingleScanCtx* ctx = (SingleScanCtx*)malloc(sizeof(SingleScanCtx));
        strcpy(ctx->ip, ip);
        ctx->port = port;
        ctx->timeout = g_Settings.nPortTimeout;
        ctx->toolIdx = t;

        HANDLE ht = CreateThread(NULL, 0, SinglePortWorker, ctx, 0, NULL);
        if (ht) CloseHandle(ht);

        Sleep(delay);
    }

    /* Wait for stragglers */
    int waited = 0;
    while (g_nScanned < ts->nTotal && waited < g_Settings.nPortTimeout + 2000) {
        Sleep(100);
        waited += 100;
        ts->nScanned = g_nScanned;
        ts->nOpenPorts = g_nOpen;
        ts->nProgress = (g_nScanned * 100) / ts->nTotal;
        ts->dProgress = (double)g_nScanned / (double)ts->nTotal;
        sprintf(buf, "Waiting... %d/%d scanned", (int)g_nScanned, ts->nTotal);
        Tool_Live(t, buf);
    }

    DWORD tt = GetTickCount() - ts->dwStart;
    ts->nScanned = g_nScanned;
    ts->nOpenPorts = g_nOpen;

    Tool_Append(t, "\r\n" CD "  ----------------------------------------" CW "\r\n");
    sprintf(buf, "  " CC "Scan Complete!" CW " " CY "%d" CW " scanned, " CG "%d" CW " open, " CO "%.2fs" CW "\r\n",
            (int)g_nScanned, (int)g_nOpen, tt / 1000.0);
    Tool_Append(t, buf);

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    sprintf(buf, "%d open", (int)g_nOpen);
    AddHistory(h, "SCAN", buf);
    Tool_Live(t, "Complete");
    Tool_Prog(t, 100);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    return 0;
}

/* ==== TOOL 1: TCP PING (non-blocking connect for proper timeout) ==== */
DWORD WINAPI TcpPingThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], ip[64], buf[512];
    int port;

    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);
    char tmp[16];
    GetWindowText(g_hInputPort, tmp, 16);
    port = atoi(tmp);
    if (port < 1 || port > 65535) port = 80;

    if (!*h) { Tool_Append(t, CR "  [!] Enter target" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }
    strncpy(ts->szTarget, h, 127); ts->szTarget[127] = 0;

    if (IsIP(h)) strcpy(ip, h);
    else if (!Resolve(h, ip, 64)) {
        Tool_Append(t, CR "  [!] DNS resolution failed" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                      Rhino's TCP Ping Tool                    " CC "*\r\n"
        CC "  ****************************************************************\r\n"
        CD "    paping v1.5.5 - Copyright (c) 2026 @rhino241" CW "\r\n\r\n");
    if (strcmp(h, ip) != 0)
        snprintf(buf, sizeof(buf), "  Connecting to " CY "%s" CW " [" CY "%s" CW "] on TCP " CY "%d" CW ":\r\n\r\n", h, ip, port);
    else
        snprintf(buf, sizeof(buf), "  Connecting to " CY "%s" CW " on TCP " CY "%d" CW ":\r\n\r\n", ip, port);
    Tool_Append(t, buf);

    ts->nPingSeq = 0; ts->nPingOK = 0;
    ts->dMinPing = 999999; ts->dMaxPing = 0; ts->dAvgPing = 0; ts->dJitter = 0;
    ts->dwStart = GetTickCount();
    double total = 0, lastPing = 0;
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    memset(g_dPingHist, 0, sizeof(g_dPingHist));

    while (!ts->bStop) {
        ts->nPingSeq++;

        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) {
            AddPingHist(0);
            Tool_Append(t, CR "  That Bitch Got Hit!!" CW "\r\n");
            Sleep(1000);
            continue;
        }

        /* FIX: non-blocking connect + select() for proper timeout.
           SO_RCVTIMEO/SO_SNDTIMEO do NOT affect connect() on Windows,
           causing ~21s hangs when host is down. */
        u_long nbMode = 1;
        ioctlsocket(s, FIONBIO, &nbMode);

        struct sockaddr_in sa = {0};
        sa.sin_family = AF_INET;
        sa.sin_addr.s_addr = inet_addr(ip);
        sa.sin_port = htons(port);

        LARGE_INTEGER t1, t2;
        QueryPerformanceCounter(&t1);
        connect(s, (struct sockaddr*)&sa, sizeof(sa));

        fd_set writeSet;
        FD_ZERO(&writeSet);
        FD_SET(s, &writeSet);
        struct timeval tv;
        tv.tv_sec = g_Settings.nPingTimeout / 1000;
        tv.tv_usec = (g_Settings.nPingTimeout % 1000) * 1000;

        int selResult = select(0, NULL, &writeSet, NULL, &tv);
        QueryPerformanceCounter(&t2);
        double ms = (double)(t2.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
        ts->dLastPing = ms;

        int r = -1;
        if (selResult > 0 && FD_ISSET(s, &writeSet)) {
            int optVal = 0, optLen = sizeof(optVal);
            getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&optVal, &optLen);
            if (optVal == 0) r = 0;
        }

        if (r == 0) {
            ts->nPingOK++;
            total += ms;
            if (ms < ts->dMinPing) ts->dMinPing = ms;
            if (ms > ts->dMaxPing) ts->dMaxPing = ms;
            ts->dAvgPing = total / ts->nPingOK;
            if (lastPing > 0) ts->dJitter = (ts->dJitter * 0.9) + (fabs(ms - lastPing) * 0.1);
            lastPing = ms;
            AddPingHist(ms);
            snprintf(buf, sizeof(buf),
                "  Connected to " CY "%s" CW ": time=" CG "%.2fms" CW " protocol=" CG "TCP" CW " port=" CG "%d" CW "\r\n",
                ip, ms, port);
        } else {
            AddPingHist(0);
            lastPing = 0;
            snprintf(buf, sizeof(buf), CR "  That Bitch Got Hit!!" CW "\r\n");
        }
        Tool_Append(t, buf);
        double loss = ts->nPingSeq > 0 ? (1.0 - (double)ts->nPingOK / ts->nPingSeq) * 100 : 0;
        snprintf(buf, sizeof(buf), "Seq %d | %.1fms | Avg %.1fms | Loss %.1f%%", ts->nPingSeq, ts->dLastPing, ts->dAvgPing, loss);
        Tool_Live(t, buf);
        closesocket(s);
        Sleep(1000);
    }

    double loss = ts->nPingSeq > 0 ? (1.0 - (double)ts->nPingOK / ts->nPingSeq) * 100 : 0;
    int failed = ts->nPingSeq - ts->nPingOK;
    Tool_Append(t, "\r\n  " CC "Connection statistics:" CW "\r\n");
    snprintf(buf, sizeof(buf), "  \tAttempted = " CY "%d" CW ", Connected = " CG "%d" CW ", Failed = " CR "%d" CW " (" CO "%.2f%%" CW ")\r\n",
            ts->nPingSeq, ts->nPingOK, failed, loss);
    Tool_Append(t, buf);
    Tool_Append(t, "  " CC "Approximate connection times:" CW "\r\n");
    snprintf(buf, sizeof(buf), "  \tMinimum = " CG "%.2fms" CW ", Maximum = " CR "%.2fms" CW ", Average = " CY "%.2fms" CW "\r\n",
            ts->dMinPing < 999999 ? ts->dMinPing : 0, ts->dMaxPing, ts->dAvgPing);
    Tool_Append(t, buf);

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    snprintf(buf, sizeof(buf), "%.0fms", ts->dAvgPing);
    AddHistory(h, "TCP", buf);
    snprintf(buf, sizeof(buf), "Done | Avg %.1fms | Loss %.1f%%", ts->dAvgPing, loss);
    Tool_Live(t, buf);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    return 0;
}

/* ==== TOOL 2: ICMP PING (icmp.cpp-style) ==== */

DWORD WINAPI IcmpPingThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], ip[64], buf[512];

    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);

    if (!*h) { Tool_Append(t, CR "  [!] Enter target" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }
    strncpy(ts->szTarget, h, 127); ts->szTarget[127] = 0;

    if (IsIP(h)) strcpy(ip, h);
    else if (!Resolve(h, ip, 64)) {
        Tool_Append(t, CR "  [!] DNS resolution failed" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    HANDLE hIcmp = IcmpCreateFile();
    if (hIcmp == INVALID_HANDLE_VALUE) {
        Tool_Append(t, CR "  [!] ICMP init failed" CW CD " - try running as Admin" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    /* Banner */
    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                     Rhino's ICMP Ping Tool                    " CC "*\r\n"
        CC "  ****************************************************************\r\n"
        CD "    icmp v1.0 - Copyright (c) 2026 @rhino241" CW "\r\n\r\n");

    /* Ping info */
    if (strcmp(h, ip) != 0)
        snprintf(buf, sizeof(buf), "  Pinging " CY "%s" CW " [" CY "%s" CW "] with " CY "32" CW " bytes of data:\r\n\r\n", h, ip);
    else
        snprintf(buf, sizeof(buf), "  Pinging " CY "%s" CW " with " CY "32" CW " bytes of data:\r\n\r\n", ip);
    Tool_Append(t, buf);

    char sd[32] = "RhinoPing";
    DWORD rsz = sizeof(ICMP_ECHO_REPLY) + 40;
    char* rb = (char*)malloc(rsz);
    IPAddr da = inet_addr(ip);

    ts->nPingSeq = 0; ts->nPingOK = 0;
    ts->dMinPing = 999999; ts->dMaxPing = 0; ts->dJitter = 0; ts->dAvgPing = 0;
    ts->dwStart = GetTickCount();
    DWORD total = 0, lastPing = 0;
    memset(g_dPingHist, 0, sizeof(g_dPingHist));

    while (!ts->bStop) {
        ts->nPingSeq++;
        DWORD ret = IcmpSendEcho(hIcmp, da, sd, 32, NULL, rb, rsz, g_Settings.nPingTimeout);

        if (ret > 0) {
            PICMP_ECHO_REPLY rp = (PICMP_ECHO_REPLY)rb;
            ts->nPingOK++;
            ts->dLastPing = rp->RoundTripTime;
            total += rp->RoundTripTime;
            ts->dAvgPing = (double)total / ts->nPingOK;
            if (rp->RoundTripTime < ts->dMinPing) ts->dMinPing = rp->RoundTripTime;
            if (rp->RoundTripTime > ts->dMaxPing) ts->dMaxPing = rp->RoundTripTime;
            if (lastPing > 0) ts->dJitter = (ts->dJitter * 0.9) + (fabs((double)rp->RoundTripTime - lastPing) * 0.1);
            lastPing = rp->RoundTripTime;
            AddPingHist(rp->RoundTripTime);

            char replyIP[32];
            struct in_addr ra;
            ra.S_un.S_addr = rp->Address;
            strcpy(replyIP, inet_ntoa(ra));

            if (rp->RoundTripTime < 1)
                snprintf(buf, sizeof(buf), "  Reply from " CY "%s" CW ": bytes=" CG "32" CW " time=" CG "<1ms" CW " TTL=" CB "%d" CW "\r\n", replyIP, rp->Options.Ttl);
            else
                snprintf(buf, sizeof(buf), "  Reply from " CY "%s" CW ": bytes=" CG "32" CW " time=" CG "%lums" CW " TTL=" CB "%d" CW "\r\n", replyIP, rp->RoundTripTime, rp->Options.Ttl);
        } else {
            AddPingHist(0);
            lastPing = 0;
            snprintf(buf, sizeof(buf), CR "  That Bitch Got Hit!!" CW "\r\n");
        }
        Tool_Append(t, buf);
        double loss = ts->nPingSeq > 0 ? (1.0 - (double)ts->nPingOK / ts->nPingSeq) * 100 : 0;
        snprintf(buf, sizeof(buf), "Seq %d | %.0fms | Avg %.0fms | Loss %.1f%%", ts->nPingSeq, ts->dLastPing, ts->dAvgPing, loss);
        Tool_Live(t, buf);
        Sleep(1000);
    }

    free(rb);
    IcmpCloseHandle(hIcmp);

    /* Summary - icmp.cpp style */
    double loss = ts->nPingSeq > 0 ? (1.0 - (double)ts->nPingOK / ts->nPingSeq) * 100 : 0;
    int failed = ts->nPingSeq - ts->nPingOK;

    Tool_Append(t, "\r\n  " CC "Connection statistics:" CW "\r\n");
    snprintf(buf, sizeof(buf), "  \tAttempted = " CY "%d" CW ", Connected = " CG "%d" CW ", Failed = " CR "%d" CW " (" CO "%d%%" CW ")\r\n",
            ts->nPingSeq, ts->nPingOK, failed, (int)loss);
    Tool_Append(t, buf);
    if (ts->nPingOK > 0) {
        Tool_Append(t, "  " CC "Approximate round trip times:" CW "\r\n");
        snprintf(buf, sizeof(buf), "  \tMinimum = " CG "%dms" CW ", Maximum = " CR "%dms" CW ", Average = " CY "%dms" CW "\r\n",
                (int)(ts->dMinPing < 999999 ? ts->dMinPing : 0), (int)ts->dMaxPing, (int)ts->dAvgPing);
        Tool_Append(t, buf);
    }

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    snprintf(buf, sizeof(buf), "%.0fms", ts->dAvgPing);
    AddHistory(h, "ICMP", buf);
    snprintf(buf, sizeof(buf), "Done | Avg %.0fms | Loss %.1f%%", ts->dAvgPing, loss);
    Tool_Live(t, buf);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    return 0;
}

/* ==== TOOL 3: DNS ==== */

DWORD WINAPI DnsThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], buf[512];

    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);

    if (!*h) { Tool_Append(t, CR "  [!] Enter hostname" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }
    strncpy(ts->szTarget, h, 127); ts->szTarget[127] = 0;

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                    Rhino's DNS Lookup Tool                   " CC "*\r\n"
        CC "  ****************************************************************\r\n\r\n");
    sprintf(buf, "  Query: " CY "%s" CW "\r\n\r\n", h);
    Tool_Append(t, buf);
    Tool_Live(t, "Querying...");

    struct addrinfo hints = {0}, *res = NULL, *p;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    DWORD st = GetTickCount();

    if (getaddrinfo(h, NULL, &hints, &res) != 0) {
        DWORD qt = GetTickCount() - st;
        sprintf(buf, CR "  [!] DNS resolution failed" CW " (" CO "%lums" CW ")\r\n\r\n", qt);
        Tool_Append(t, buf);
        Tool_Append(t, CD "  Possible causes:\r\n");
        Tool_Append(t, "    - Invalid hostname\r\n");
        Tool_Append(t, "    - DNS server unreachable\r\n");
        Tool_Append(t, "    - No network connection" CW "\r\n");
        AddHistory(h, "DNS", "FAILED");
        Tool_Live(t, "Failed");
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }

    DWORD qt = GetTickCount() - st;
    int n4 = 0, n6 = 0;

    Tool_Append(t, "  " CC "IPv4 (A Records):" CW "\r\n");
    for (p = res; p; p = p->ai_next)
        if (p->ai_family == AF_INET) {
            char* addr = inet_ntoa(((struct sockaddr_in*)p->ai_addr)->sin_addr);
            /* deduplicate */
            BOOL dup = FALSE;
            struct addrinfo* q;
            for (q = res; q != p; q = q->ai_next)
                if (q->ai_family == AF_INET && strcmp(inet_ntoa(((struct sockaddr_in*)q->ai_addr)->sin_addr), addr) == 0) { dup = TRUE; break; }
            if (!dup) { sprintf(buf, "    " CG "%s" CW "\r\n", addr); Tool_Append(t, buf); n4++; }
        }
    if (!n4) Tool_Append(t, CD "    (none)" CW "\r\n");

    Tool_Append(t, "\r\n  " CC "IPv6 (AAAA Records):" CW "\r\n");
    for (p = res; p; p = p->ai_next)
        if (p->ai_family == AF_INET6) {
            char ip6[64];
            inet_ntop(AF_INET6, &((struct sockaddr_in6*)p->ai_addr)->sin6_addr, ip6, 64);
            sprintf(buf, "    " CG "%s" CW "\r\n", ip6);
            Tool_Append(t, buf);
            n6++;
        }
    if (!n6) Tool_Append(t, CD "    (none)" CW "\r\n");

    /* reverse lookup */
    if (n4 > 0) {
        Tool_Append(t, "\r\n  " CC "Reverse DNS:" CW "\r\n");
        for (p = res; p; p = p->ai_next)
            if (p->ai_family == AF_INET) {
                char host[NI_MAXHOST] = "";
                char* addr = inet_ntoa(((struct sockaddr_in*)p->ai_addr)->sin_addr);
                if (getnameinfo(p->ai_addr, (int)p->ai_addrlen, host, NI_MAXHOST, NULL, 0, 0) == 0 && strcmp(host, addr) != 0) {
                    sprintf(buf, "    " CG "%s" CW " -> " CM "%s" CW "\r\n", addr, host);
                    Tool_Append(t, buf);
                }
                break; /* just first one */
            }
    }

    freeaddrinfo(res);
    sprintf(buf, "\r\n  Time: " CO "%lums" CW " | Found: " CY "%d" CW " IPv4, " CY "%d" CW " IPv6\r\n", qt, n4, n6);
    Tool_Append(t, buf);

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    sprintf(buf, "%d+%d", n4, n6);
    AddHistory(h, "DNS", buf);
    Tool_Live(t, "Complete");
    Tool_Prog(t, 100);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    return 0;
}

/* ==== TOOL 4: ISP/GEO ==== */

/* Full field set matching the user's isp.exe reference output. Two data
 * sources stitched together:
 *
 *   (1) ip-api.com  — the rich geo payload (country, region, city, zip,
 *       lat/lon, timezone, offset, currency, ISP, org, AS name, mobile/
 *       proxy/hosting flags). This is the same endpoint the user's
 *       standalone isp.exe queries with curl.
 *
 *   (2) stat.ripe.net/network-info — prefix / CIDR for the IP. ip-api
 *       doesn't report this; RIPEstat does.
 *
 * ip-api.com is typically blackholed in the user's hosts file by
 * RhinoGPS (to 127.0.0.1). WinInet with system DNS would therefore
 * connect to localhost and fail. Workaround is DNS-over-HTTPS via
 * Cloudflare's 1.1.1.1 JSON endpoint (an IP literal, no hostname
 * resolution required) to get the real ip-api.com IP, then a raw-
 * socket HTTP GET with an explicit Host header. */

/* DoH over Cloudflare 1.1.1.1 — returns 0 on success, -1 on failure.
 * Writes the first A record as a dotted-quad string to `out`. */
static int DohResolveA(const char* hostname, char* out, int outSize) {
    Trace("DoH: resolving %s via 1.1.1.1", hostname);
    char url[512];
    snprintf(url, sizeof(url),
        "https://1.1.1.1/dns-query?name=%s&type=A", hostname);

    HINTERNET hNet = InternetOpen("RhinoMT-DoH/1.0",
        INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hNet) { Trace("DoH: InternetOpen failed"); return -1; }

    const char* hdrs = "Accept: application/dns-json\r\n";
    HINTERNET hUrl = InternetOpenUrl(hNet, url, hdrs, (DWORD)strlen(hdrs),
        INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD |
        INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
    if (!hUrl) { InternetCloseHandle(hNet); Trace("DoH: InternetOpenUrl failed"); return -1; }

    char resp[4096] = {0};
    DWORD br = 0, tot = 0;
    while (InternetReadFile(hUrl, resp + tot, sizeof(resp) - tot - 1, &br) && br > 0 && tot < sizeof(resp) - 1)
        tot += br;
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    Trace("DoH: received %lu bytes", tot);
    if (tot == 0) return -1;

    /* Parse DNS-JSON. Look inside "Answer":[...] for "data":"a.b.c.d"
     * fields and return the first IPv4 match. */
    const char* p = strstr(resp, "\"Answer\"");
    if (!p) { Trace("DoH: no Answer block in response"); return -1; }
    while ((p = strstr(p, "\"data\""))) {
        p += 6;
        while (*p && (*p == ':' || *p == ' ' || *p == '"')) p++;
        char tmp[32];
        int i = 0, dots = 0, ok = 1;
        while (*p && *p != '"' && i < (int)sizeof(tmp) - 1) {
            if (*p == '.')                 dots++;
            else if (*p < '0' || *p > '9') { ok = 0; break; }
            tmp[i++] = *p++;
        }
        tmp[i] = 0;
        if (ok && dots == 3 && i >= 7 && i < outSize) {
            strcpy(out, tmp);
            Trace("DoH: %s -> %s", hostname, out);
            return 0;
        }
    }
    Trace("DoH: no IPv4 A record found");
    return -1;
}

/* Plain HTTP GET via pre-resolved IP + explicit Host header. Non-
 * blocking connect with 5s select timeout (SO_RCVTIMEO/SO_SNDTIMEO
 * don't cover connect() on Windows — default would be ~21s). */
static char* HttpGetViaIP(const char* ip, const char* host, const char* path, DWORD maxSize) {
    Trace("HTTP-IP: connect %s (host=%s) path=%.80s", ip, host, path);
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { Trace("HTTP-IP: socket() fail"); return NULL; }

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port   = htons(80);
    sa.sin_addr.s_addr = inet_addr(ip);

    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    connect(s, (struct sockaddr*)&sa, sizeof(sa));  /* WSAEWOULDBLOCK */

    fd_set wr, ex;
    FD_ZERO(&wr); FD_SET(s, &wr);
    FD_ZERO(&ex); FD_SET(s, &ex);
    struct timeval tv = {5, 0};  /* 5s connect timeout */
    int sel = select(0, NULL, &wr, &ex, &tv);
    if (sel <= 0 || !FD_ISSET(s, &wr)) {
        Trace("HTTP-IP: connect timeout/fail sel=%d", sel);
        closesocket(s); return NULL;
    }

    int optVal = 0; int optLen = sizeof(optVal);
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&optVal, &optLen) != 0 || optVal != 0) {
        Trace("HTTP-IP: SO_ERROR=%d after connect", optVal);
        closesocket(s); return NULL;
    }

    nb = 0; ioctlsocket(s, FIONBIO, &nb);
    DWORD tvMs = 6000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&tvMs, sizeof(tvMs));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char*)&tvMs, sizeof(tvMs));

    char req[1024];
    snprintf(req, sizeof(req),
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "User-Agent: RhinoMT/1.0\r\n"
        "Accept: application/json\r\n"
        "Connection: close\r\n\r\n",
        path, host);
    if (send(s, req, (int)strlen(req), 0) < 0) {
        Trace("HTTP-IP: send() fail");
        closesocket(s); return NULL;
    }

    char* raw = (char*)malloc(maxSize);
    if (!raw) { closesocket(s); return NULL; }
    DWORD tot = 0;
    while (tot < maxSize - 1) {
        int n = recv(s, raw + tot, (int)(maxSize - tot - 1), 0);
        if (n <= 0) break;
        tot += n;
    }
    closesocket(s);
    raw[tot] = 0;
    Trace("HTTP-IP: recv %lu bytes", tot);
    if (tot == 0) { free(raw); return NULL; }

    char* body = strstr(raw, "\r\n\r\n");
    if (!body) { Trace("HTTP-IP: no body separator"); free(raw); return NULL; }
    body += 4;
    size_t blen = strlen(body);
    char* out = (char*)malloc(blen + 1);
    if (!out) { free(raw); return NULL; }
    memcpy(out, body, blen + 1);
    free(raw);
    return out;
}

DWORD WINAPI IspThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], ip[64], buf[1024];

    Trace("ISP: start, t=%d", t);
    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);
    Trace("ISP: input=\"%s\" cleaned=\"%s\"", hbuf, h);

    if (!*h) { Tool_Append(t, CR "  [!] Enter host or IP" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }
    strncpy(ts->szTarget, h, 127); ts->szTarget[127] = 0;

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                    Rhino's ISP Lookup Tool                   " CC "*\r\n"
        CC "  ****************************************************************\r\n\r\n");
    Tool_Live(t, "Resolving target...");

    if (IsIP(h)) strcpy(ip, h);
    else if (!Resolve(h, ip, 64)) {
        Trace("ISP: DNS resolve failed");
        Tool_Append(t, CR "  [!] DNS resolution failed" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }

    if (strcmp(h, ip) != 0) {
        sprintf(buf, "  Resolved: " CY "%s" CW " -> " CY "%s" CW "\r\n\r\n", h, ip);
        Tool_Append(t, buf);
    } else {
        sprintf(buf, "  Target: " CY "%s" CW "\r\n\r\n", ip);
        Tool_Append(t, buf);
    }

    /* ---- DoH-resolve ip-api.com so the hosts blackhole doesn't send
     * us to 127.0.0.1. 1.1.1.1 is an IP literal; WinInet doesn't
     * consult DNS for it. ---- */
    Tool_Live(t, "DoH resolving ip-api.com...");
    ts->nProgress = 15;

    char apiIp[64] = "";
    if (DohResolveA("ip-api.com", apiIp, sizeof(apiIp)) != 0) {
        Tool_Append(t, CR "  [!] DoH failed to resolve ip-api.com" CW "\r\n");
        Tool_Append(t, CD "  (Cloudflare 1.1.1.1 unreachable — check firewall/VPN)" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }

    /* ---- Fetch rich payload from ip-api.com with all the fields the
     * reference tool displays. ---- */
    Tool_Live(t, "Fetching ip-api.com data...");
    ts->nProgress = 40;

    char path[384];
    snprintf(path, sizeof(path),
        "/json/%s?fields=status,message,continent,country,countryCode,"
        "region,regionName,city,zip,lat,lon,timezone,offset,currency,"
        "isp,org,as,asname,reverse,mobile,proxy,hosting,query", ip);

    char* json = HttpGetViaIP(apiIp, "ip-api.com", path, 16384);
    ts->nProgress = 65;

    if (!json) {
        Tool_Append(t, CR "  [!] ip-api.com request failed (HTTP error)" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }

    /* ip-api marks bad lookups with status:"fail" + message:"..." */
    char v_status[16] = "";
    ExtractJson(json, "status", v_status, 16);
    if (strcmp(v_status, "success") != 0) {
        char emsg[256] = "";
        ExtractJson(json, "message", emsg, 256);
        sprintf(buf, CR "  [!] ip-api.com error:" CW " %s\r\n", *emsg ? emsg : v_status);
        Tool_Append(t, buf);
        free(json);
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }

    /* Pull every field we display. Sizes track the widest real-world
     * values (ip-api's 'org' field can be ~120 chars for some ASes). */
    char v_query[64] = "", v_continent[32] = "", v_country[64] = "", v_ccode[8] = "";
    char v_region[16] = "", v_rname[64] = "", v_city[64] = "", v_zip[16] = "";
    char v_lat[32] = "", v_lon[32] = "", v_tz[64] = "", v_offset[16] = "";
    char v_currency[16] = "", v_isp[128] = "", v_org[128] = "", v_as[128] = "";
    char v_asname[128] = "", v_reverse[128] = "";
    char v_mobile[8] = "", v_proxy[8] = "", v_hosting[8] = "";

    ExtractJson(json, "query",       v_query,     64);
    ExtractJson(json, "continent",   v_continent, 32);
    ExtractJson(json, "country",     v_country,   64);
    ExtractJson(json, "countryCode", v_ccode,      8);
    ExtractJson(json, "region",      v_region,    16);
    ExtractJson(json, "regionName",  v_rname,     64);
    ExtractJson(json, "city",        v_city,      64);
    ExtractJson(json, "zip",         v_zip,       16);
    ExtractJson(json, "lat",         v_lat,       32);
    ExtractJson(json, "lon",         v_lon,       32);
    ExtractJson(json, "timezone",    v_tz,        64);
    ExtractJson(json, "offset",      v_offset,    16);
    ExtractJson(json, "currency",    v_currency,  16);
    ExtractJson(json, "isp",         v_isp,      128);
    ExtractJson(json, "org",         v_org,      128);
    ExtractJson(json, "as",          v_as,       128);
    ExtractJson(json, "asname",      v_asname,   128);
    ExtractJson(json, "reverse",     v_reverse,  128);
    ExtractJson(json, "mobile",      v_mobile,     8);
    ExtractJson(json, "proxy",       v_proxy,      8);
    ExtractJson(json, "hosting",     v_hosting,    8);
    free(json);

    /* Optional RIPEstat prefix — ip-api doesn't report CIDR. Use the
     * same mechanism as BGP. Failure here is non-fatal; skip the
     * Prefix line if RIPE is unreachable. */
    Tool_Live(t, "Fetching prefix...");
    ts->nProgress = 85;

    char v_prefix[64] = "";
    {
        HINTERNET hNet = InternetOpen("Rhino/12.1", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
        if (hNet) {
            char url[256];
            snprintf(url, sizeof(url),
                "https://stat.ripe.net/data/network-info/data.json?resource=%s", ip);
            char* pj = FetchAPI(hNet, url, 16384);
            if (pj) {
                char* d = strstr(pj, "\"data\"");
                if (d) JsonStr(d, pj + strlen(pj), "prefix", v_prefix, 64);
                free(pj);
            }
            InternetCloseHandle(hNet);
        }
    }

    /* ---- Render. All Tool_AppendQuiet so UI doesn't get flooded;
     * one UpdateUI at end re-renders the whole buffer. ---- */
    Tool_AppendQuiet(t, "  " CC "-- Network --" CW "\r\n");
    sprintf(buf, "  IP Address           " CD ":" CW " " CY "%s" CW "\r\n", *v_query ? v_query : ip); Tool_AppendQuiet(t, buf);
    if (*v_reverse) { sprintf(buf, "  Reverse DNS          " CD ":" CW " " CM "%s" CW "\r\n", v_reverse); Tool_AppendQuiet(t, buf); }
    if (*v_prefix)  { sprintf(buf, "  Prefix               " CD ":" CW " " CY "%s" CW "\r\n", v_prefix);  Tool_AppendQuiet(t, buf); }
    if (*v_as)      { sprintf(buf, "  ASN                  " CD ":" CW " " CM "%s" CW "\r\n", v_as);      Tool_AppendQuiet(t, buf); }
    if (*v_asname)  { sprintf(buf, "  AS Name              " CD ":" CW " " CM "%s" CW "\r\n", v_asname);  Tool_AppendQuiet(t, buf); }
    if (*v_isp)     { sprintf(buf, "  ISP                  " CD ":" CW " " CM "%s" CW "\r\n", v_isp);     Tool_AppendQuiet(t, buf); }
    if (*v_org)     { sprintf(buf, "  Organization         " CD ":" CW " " CM "%s" CW "\r\n", v_org);     Tool_AppendQuiet(t, buf); }

    Tool_AppendQuiet(t, "\r\n  " CC "-- Location --" CW "\r\n");
    if (*v_continent){ sprintf(buf, "  Continent            " CD ":" CW " " CD "%s" CW "\r\n", v_continent); Tool_AppendQuiet(t, buf); }
    if (*v_country)  { sprintf(buf, "  Country              " CD ":" CW " " CY "%s" CW "\r\n", v_country);   Tool_AppendQuiet(t, buf); }
    if (*v_ccode)    { sprintf(buf, "  Country Code         " CD ":" CW " " CY "%s" CW "\r\n", v_ccode);     Tool_AppendQuiet(t, buf); }
    if (*v_rname)    { sprintf(buf, "  Region               " CD ":" CW " " CY "%s" CW "\r\n", v_rname);     Tool_AppendQuiet(t, buf); }
    if (*v_region)   { sprintf(buf, "  Region Code          " CD ":" CW " " CD "%s" CW "\r\n", v_region);    Tool_AppendQuiet(t, buf); }
    if (*v_city)     { sprintf(buf, "  City                 " CD ":" CW " " CY "%s" CW "\r\n", v_city);      Tool_AppendQuiet(t, buf); }
    if (*v_zip)      { sprintf(buf, "  Postal Code          " CD ":" CW " " CD "%s" CW "\r\n", v_zip);       Tool_AppendQuiet(t, buf); }
    if (*v_lat)      { sprintf(buf, "  Latitude             " CD ":" CW " " CD "%s" CW "\r\n", v_lat);       Tool_AppendQuiet(t, buf); }
    if (*v_lon)      { sprintf(buf, "  Longitude            " CD ":" CW " " CD "%s" CW "\r\n", v_lon);       Tool_AppendQuiet(t, buf); }
    if (*v_tz)       { sprintf(buf, "  Timezone             " CD ":" CW " " CD "%s" CW "\r\n", v_tz);        Tool_AppendQuiet(t, buf); }
    if (*v_offset)   { sprintf(buf, "  UTC Offset (sec)     " CD ":" CW " " CD "%s" CW "\r\n", v_offset);    Tool_AppendQuiet(t, buf); }
    if (*v_currency) { sprintf(buf, "  Currency             " CD ":" CW " " CD "%s" CW "\r\n", v_currency); Tool_AppendQuiet(t, buf); }

    /* ---- Flags ---- */
    int isMobile  = (strcmp(v_mobile,  "true") == 0);
    int isProxy   = (strcmp(v_proxy,   "true") == 0);
    int isHosting = (strcmp(v_hosting, "true") == 0);

    Tool_AppendQuiet(t, "\r\n  " CC "-- Flags --" CW "\r\n");
    sprintf(buf, "  Mobile               " CD ":" CW " %s\r\n", isMobile  ? CY "yes" CW : CG "no" CW); Tool_AppendQuiet(t, buf);
    sprintf(buf, "  Proxy/VPN            " CD ":" CW " %s\r\n", isProxy   ? CR "yes" CW : CG "no" CW); Tool_AppendQuiet(t, buf);
    sprintf(buf, "  Hosting/DC           " CD ":" CW " %s\r\n", isHosting ? CR "yes" CW : CG "no" CW); Tool_AppendQuiet(t, buf);

    if (isProxy || isHosting) {
        const char* label =
            (isProxy && isHosting) ? "proxy/VPN and datacenter/hosting provider" :
            isProxy                ? "proxy/VPN"                                  :
                                     "datacenter/hosting provider";
        sprintf(buf, "\r\n  " CR "[!] suspicious: this IP looks like a %s" CW "\r\n", label);
        Tool_AppendQuiet(t, buf);
    }

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    sprintf(buf, "%s%s%s", *v_city ? v_city : "?", (*v_city && *v_country) ? ", " : "", v_country);
    AddHistory(h, "GEO", *buf ? buf : "lookup");
    Tool_Live(t, "Complete");
    Tool_Prog(t, 100);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    Trace("ISP: complete");
    return 0;
}

/* ==== TOOL 5: BGP UPSTREAM (RIPEstat API) ==== */

static char* FetchAPI(HINTERNET hNet, const char* url, DWORD maxSize) {
    /* Force identity encoding to avoid gzip corruption */
    const char* hdrs = "Accept-Encoding: identity\r\nAccept: application/json\r\n";
    HINTERNET hUrl = InternetOpenUrl(hNet, url, hdrs, (DWORD)strlen(hdrs),
        INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
    if (!hUrl) return NULL;
    char* buf = (char*)malloc(maxSize);
    if (!buf) { InternetCloseHandle(hUrl); return NULL; }
    DWORD br, tot = 0;
    while (InternetReadFile(hUrl, buf + tot, maxSize - tot - 1, &br) && br > 0 && tot < maxSize - 1)
        tot += br;
    buf[tot] = 0;
    InternetCloseHandle(hUrl);
    if (tot == 0) { free(buf); return NULL; }
    /* Verify it looks like JSON (not gzipped binary) */
    if (buf[0] != '{' && buf[0] != '[') { free(buf); return NULL; }
    return buf;
}

/* Strip non-ASCII, keep only printable 32-126 */
static void Sanitize(char* s) {
    char* r = s, *w = s;
    while (*r) {
        if (*r >= 32 && *r <= 126) *w++ = *r;
        r++;
    }
    *w = 0;
}

/* Safe JSON string extraction - finds "key": "value" within a bounded region */
static void JsonStr(const char* start, const char* end, const char* key, char* out, int sz) {
    out[0] = 0;
    char pat[80];
    snprintf(pat, 80, "\"%s\"", key);
    const char* f = start;
    while (f < end) {
        f = strstr(f, pat);
        if (!f || f >= end) return;
        f += strlen(pat);
        while (f < end && (*f == ' ' || *f == ':' || *f == '\t')) f++;
        if (f >= end) return;
        if (*f == '"') {
            f++;
            int i = 0;
            while (f < end && *f != '"' && i < sz - 1) {
                if (*f == '\\' && (f + 1) < end) { f++; }
                if (*f >= 32 && *f <= 126) out[i++] = *f;
                f++;
            }
            out[i] = 0;
            return;
        } else if (*f == '[') {
            f++;
            while (f < end && (*f == ' ' || *f == '"')) f++;
            int i = 0;
            while (f < end && *f != '"' && *f != ']' && *f != ',' && i < sz - 1) {
                if (*f >= 32 && *f <= 126) out[i++] = *f;
                f++;
            }
            out[i] = 0;
            return;
        } else {
            int i = 0;
            while (f < end && *f != ',' && *f != '}' && *f != '\n' && i < sz - 1) {
                if (*f >= 32 && *f <= 126) out[i++] = *f;
                f++;
            }
            out[i] = 0;
            while (i > 0 && out[i-1] == ' ') out[--i] = 0;
            return;
        }
    }
}

/* Batch lookup: get holder name for a single ASN */
static void GetHolderName(HINTERNET hNet, int asn, char* name, int nameSz) {
    name[0] = 0;
    char url[256];
    snprintf(url, sizeof(url), "https://stat.ripe.net/data/as-overview/data.json?resource=AS%d", asn);
    char* json = FetchAPI(hNet, url, 16384);
    if (!json) return;

    /* find "holder" in the "data" block */
    char* data = strstr(json, "\"data\"");
    if (data) {
        char* block = strchr(data, '{');
        if (block) {
            /* find end of data block - scan for matching } */
            int depth = 0;
            char* blockEnd = block;
            for (char* p = block; *p; p++) {
                if (*p == '{') depth++;
                else if (*p == '}') { depth--; if (depth == 0) { blockEnd = p + 1; break; } }
            }
            JsonStr(block, blockEnd, "holder", name, nameSz);
        }
    }
    free(json);
    Sanitize(name);
}

/* Calculate number of /24s in a CIDR prefix */
static int PrefixSize24(const char* prefix) {
    const char* slash = strchr(prefix, '/');
    if (!slash) return 0;
    int mask = atoi(slash + 1);
    if (mask <= 0 || mask > 24) return 0;
    return 1 << (24 - mask);
}

/* Parse bgp-state AS paths to extract unique upstream ASNs for a prefix.
   Walks each "path":[...] array backwards, skipping origin AS prepends,
   to find the true transit provider. Returns count of unique upstreams. */
/* Tier 1 list from bgp.tools/kb/what-is-a-upstream
   Note: AS6939 (HE) is IPv6-only Tier 1 per bgp.tools, excluded for IPv4 */
static const int g_Tier1[] = {
    174,    /* Cogent */
    701,    /* Verizon */
    1299,   /* Telia/Arelion */
    2914,   /* NTT */
    3257,   /* GTT */
    3320,   /* Deutsche Telekom */
    3356,   /* Lumen/Level 3 */
    3491,   /* PCCW */
    5511,   /* Orange */
    6453,   /* TATA */
    6461,   /* Zayo */
    6762,   /* Sparkle */
    6830,   /* Liberty Global */
    7018,   /* AT&T */
    12956,  /* Telefonica/Telxius */
    0
};

static int IsTier1(int asn) {
    for (int i = 0; g_Tier1[i]; i++)
        if (g_Tier1[i] == asn) return 1;
    return 0;
}

/* bgp.tools method: a path qualifies only if it contains a Tier 1.
   The penultimate AS (adjacent to origin, skipping prepends) is the upstream.
/* bgp.tools method: a path qualifies only if it contains a Tier 1.
   The penultimate AS (adjacent to origin, skipping prepends) is the upstream.
   The Tier 1 filter alone is sufficient to eliminate peering/IXP noise. */
static int ParsePrefixUpstreams(const char* json, int originASN, int* out, int maxOut) {
    typedef struct { int asn; int hits; } ASCount;
    ASCount tally[512];
    int nTally = 0;

    const char* pos = json;
    while ((pos = strstr(pos, "\"path\"")) != NULL) {
        const char* bracket = strchr(pos, '[');
        if (!bracket) break;
        const char* end = strchr(bracket, ']');
        if (!end) break;

        int path[128];
        int pathLen = 0;
        const char* p = bracket + 1;

        while (p < end && pathLen < 128) {
            while (p < end && (*p == ' ' || *p == ',')) p++;
            if (p >= end) break;
            if (*p >= '0' && *p <= '9') {
                path[pathLen++] = atoi(p);
                while (p < end && *p >= '0' && *p <= '9') p++;
            } else {
                p++;
            }
        }

        if (pathLen >= 2) {
            /* Check if any AS in this path is a Tier 1 */
            int hasTier1 = 0;
            for (int i = 0; i < pathLen; i++) {
                if (IsTier1(path[i])) { hasTier1 = 1; break; }
            }

            if (hasTier1) {
                /* Walk backward from origin, skip prepends, take next AS */
                int upstream = 0;
                for (int i = pathLen - 1; i >= 0; i--) {
                    if (path[i] != originASN) { upstream = path[i]; break; }
                }
                if (upstream > 0) {
                    int found = 0;
                    for (int j = 0; j < nTally; j++) {
                        if (tally[j].asn == upstream) { tally[j].hits++; found = 1; break; }
                    }
                    if (!found && nTally < 512) {
                        tally[nTally].asn = upstream;
                        tally[nTally].hits = 1;
                        nTally++;
                    }
                }
            }
        }
        pos = end + 1;
    }

    /* Sort by frequency descending (most common transit first) */
    for (int i = 1; i < nTally; i++) {
        ASCount tmp = tally[i];
        int j = i - 1;
        while (j >= 0 && tally[j].hits < tmp.hits) { tally[j + 1] = tally[j]; j--; }
        tally[j + 1] = tmp;
    }

    int count = 0;
    for (int i = 0; i < nTally && count < maxOut; i++)
        out[count++] = tally[i].asn;
    return count;
}

DWORD WINAPI UpstreamThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], ip[64], buf[512];

    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);
    if (!*h) { Tool_Append(t, CR "  [!] Enter host or IP" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }
    strncpy(ts->szTarget, h, 127); ts->szTarget[127] = 0;

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                  Rhino's BGP Upstream Tool                   " CC "*\r\n"
        CC "  ****************************************************************\r\n\r\n");
    Tool_Live(t, "Resolving...");

    if (IsIP(h)) strcpy(ip, h);
    else if (!Resolve(h, ip, 64)) {
        Tool_Append(t, CR "  [!] DNS resolution failed" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    sprintf(buf, "  Target:    " CY "%s" CW "\r\n", h); Tool_Append(t, buf);
    if (strcmp(h, ip) != 0) { sprintf(buf, "  Address:   " CY "%s" CW "\r\n", ip); Tool_Append(t, buf); }

    HINTERNET hNet = InternetOpen("Rhino/12.0", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hNet) { Tool_Append(t, CR "  [!] Network init failed" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }

    /* --- Step 1: IP -> ASN + Prefix --- */
    Tool_Live(t, "Looking up prefix...");
    ts->nProgress = 5;

    char url[512];
    snprintf(url, sizeof(url), "https://stat.ripe.net/data/network-info/data.json?resource=%s", ip);
    char* json = FetchAPI(hNet, url, 32768);

    if (!json) {
        Tool_Append(t, CR "  [!] RIPEstat API unreachable" CW "\r\n");
        InternetCloseHandle(hNet); ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    char asnStr[32] = "", prefix[64] = "";
    char* dataBlk = strstr(json, "\"data\"");
    if (dataBlk) {
        JsonStr(dataBlk, json + strlen(json), "asns", asnStr, 32);
        JsonStr(dataBlk, json + strlen(json), "prefix", prefix, 64);
    }
    free(json);

    int originASN = atoi(asnStr);
    if (originASN == 0) {
        Tool_Append(t, "\r\n  " CR "[!] No BGP data for this IP" CW "\r\n");
        Tool_Append(t, CD "  IP may be private, reserved, or unannounced" CW "\r\n");
        InternetCloseHandle(hNet);
        AddHistory(h, "BGP", "no data");
        Tool_Live(t, "No BGP data");
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }

    if (ts->bStop) { InternetCloseHandle(hNet); ts->bRunning = FALSE; UpdateAll(); return 0; }

    /* --- Step 2: Origin ASN holder name --- */
    Tool_Live(t, "Looking up ASN holder...");
    ts->nProgress = 15;
    char holderName[128] = "";
    GetHolderName(hNet, originASN, holderName, 120);

    ts->nOpenPorts = originASN;
    int num24s = PrefixSize24(prefix);

    /* Display origin */
    Tool_Append(t, "\r\n  " CC "ORIGIN" CW "\r\n");
    Tool_Append(t, CD "  ============================================" CW "\r\n");
    sprintf(buf, "  Prefix:    " CY "%s" CW "\r\n", prefix); Tool_Append(t, buf);
    sprintf(buf, "  ASN:       " CY "AS%d" CW "\r\n", originASN); Tool_Append(t, buf);
    if (*holderName) { sprintf(buf, "  Holder:    " CM "%s" CW "\r\n", holderName); Tool_Append(t, buf); }
    if (num24s > 0) { sprintf(buf, "  Size:      " CB "%d /24's" CW "\r\n", num24s); Tool_Append(t, buf); }
    Tool_Append(t, CD "  ============================================" CW "\r\n\r\n");

    if (ts->bStop) { InternetCloseHandle(hNet); ts->bRunning = FALSE; UpdateAll(); return 0; }

    /* --- Step 3: Prefix-level upstreams from BGP routing state --- */
    Tool_Live(t, "Fetching BGP paths...");
    ts->nProgress = 25;

    snprintf(url, sizeof(url), "https://stat.ripe.net/data/bgp-state/data.json?resource=%s&data_overload_limit=ignore", prefix);
    json = FetchAPI(hNet, url, 8388608); /* 8MB - large prefixes have many paths */

    int upstreams[256];
    int nUp = 0;

    if (json) {
        nUp = ParsePrefixUpstreams(json, originASN, upstreams, 256);
        free(json);
    }

    ts->nUpstreamOK = nUp;
    ts->nUpstreamTotal = num24s;

    if (nUp == 0) {
        Tool_Append(t, "  " CC "UPSTREAMS" CW "\r\n");
        Tool_Append(t, CD "  --------------------------------------------" CW "\r\n");
        Tool_Append(t, CD "  (none - this AS may be Tier 1)" CW "\r\n");
        Tool_Append(t, CD "  --------------------------------------------" CW "\r\n");
    } else {
        sprintf(buf, "  " CC "UPSTREAMS" CW " (" CY "%d" CW " transit providers)\r\n", nUp);
        Tool_Append(t, buf);
        Tool_Append(t, CD "  --------------------------------------------" CW "\r\n");

        int show = nUp < 25 ? nUp : 25;
        for (int i = 0; i < show && !ts->bStop; i++) {
            char name[80] = "";
            GetHolderName(hNet, upstreams[i], name, 70);
            if (!*name) strcpy(name, "---");
            sprintf(buf, "    " CY "AS%-7d" CW "  " CM "%s" CW "\r\n", upstreams[i], name);
            Tool_Append(t, buf);
            ts->nProgress = 35 + (i * 60) / (show > 0 ? show : 1);
            sprintf(buf, "Resolving... %d/%d", i + 1, show);
            Tool_Live(t, buf);
        }
        if (nUp > 25) {
            sprintf(buf, "    ... +%d more\r\n", nUp - 25);
            Tool_Append(t, buf);
        }
        Tool_Append(t, "  --------------------------------------------\r\n");
    }

    InternetCloseHandle(hNet);

    /* SUMMARY */
    Tool_Append(t, "\r\n  ============================================\r\n");
    if (*holderName)
        snprintf(buf, sizeof(buf), "  AS%d - %.60s\r\n", originASN, holderName);
    else
        snprintf(buf, sizeof(buf), "  AS%d\r\n", originASN);
    Tool_Append(t, buf);
    sprintf(buf, "  Prefix: %s | Upstreams: %d\r\n", prefix, nUp);
    Tool_Append(t, buf);
    Tool_Append(t, "  ============================================\r\n");

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    sprintf(buf, "AS%d | %d upstreams", originASN, nUp);
    AddHistory(h, "BGP", buf);
    Tool_Live(t, buf);
    Tool_Prog(t, 100);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    return 0;
}

/* ==== EXPORT ==== */

void ExportResults(void) {
    ToolState* ts = &g_Tools[g_nTool];
    if (ts->nOutLen == 0) { MessageBox(g_hWnd, "No results to export", "Export", MB_OK); return; }
    char fn[MAX_PATH];
    time_t now = time(NULL);
    struct tm* tm = localtime(&now);
    sprintf(fn, "Rhino_%s_%04d%02d%02d_%02d%02d%02d.txt", g_szTools[g_nTool],
            tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
    OPENFILENAME ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hWnd;
    ofn.lpstrFilter = "Text Files\0*.txt\0All Files\0*.*\0";
    ofn.lpstrFile = fn;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    ofn.lpstrDefExt = "txt";
    if (GetSaveFileName(&ofn)) {
        FILE* f = fopen(fn, "w");
        if (f) {
            /* Strip the 2-byte color escapes (\x01 + letter) so the saved
             * file is clean text. Runs are typically short — byte-by-byte
             * is plenty fast. */
            for (int i = 0; i < ts->nOutLen; i++) {
                if ((unsigned char)ts->szOutput[i] == 0x01 && i + 1 < ts->nOutLen) {
                    i++;  /* skip palette letter */
                    continue;
                }
                fputc(ts->szOutput[i], f);
            }
            fclose(f);
            MessageBox(g_hWnd, "Results saved!", "Export", MB_OK);
        }
    }
}

/* ==== UI LABELS ==== */

void UpdateLabels(void) {
    const char* lh[] = {"Target:", "Target:", "Target:", "Hostname:", "Host/IP:", "Host/IP:"};
    const char* lp[] = {"Start:", "Port:", "", "", "", ""};
    const char* lp2[] = {"End:", "", "", "", "", ""};

    SetWindowText(g_hLblHost, lh[g_nTool]);
    SetWindowText(g_hLblPort, lp[g_nTool]);
    SetWindowText(g_hLblPort2, lp2[g_nTool]);

    ShowWindow(g_hLblHost, SW_SHOW);
    ShowWindow(g_hInputHost, SW_SHOW);
    ShowWindow(g_hLblPort, *lp[g_nTool] ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hInputPort, *lp[g_nTool] ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hLblPort2, *lp2[g_nTool] ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hInputPort2, *lp2[g_nTool] ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hBtnPreset, g_nTool == 0 ? SW_SHOW : SW_HIDE);

    if (g_nTool == 0) {
        SetWindowText(g_hInputPort, "1");
        SetWindowText(g_hInputPort2, "1024");
    } else if (g_nTool == 1) {
        SetWindowText(g_hInputPort, "80");
    }
}

/* ==== START TOOL ==== */

void StartTool(void) {
    int t = g_nTool;
    ToolState* ts = &g_Tools[t];
    if (ts->bRunning) return;

    ts->bStop = FALSE;
    ts->nProgress = 0;
    ts->dProgress = -1.0;
    ts->szLive[0] = 0;
    ts->dSpeed = 0;
    ts->dJitter = 0;
    ts->dMinPing = 999999;
    ts->dMaxPing = 0;

    Tool_Clear(t);
    /* Wipe the RichEdit explicitly — if a watermark was showing (because
     * nOutLen was 0 before this run), appending new output would render
     * below the watermark text instead of replacing it. Tool_Clear only
     * zeros the buffer; we also need to clear the on-screen control and
     * reset paragraph alignment back to left (watermark uses PFA_CENTER). */
    if (t == g_nTool) {
        SetWindowText(g_hOutput, "");
        PARAFORMAT pf = {0};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_ALIGNMENT;
        pf.wAlignment = PFA_LEFT;
        SendMessage(g_hOutput, EM_SETSEL, 0, 0);
        SendMessage(g_hOutput, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
        CHARFORMAT cf = {0};
        cf.cbSize = sizeof(CHARFORMAT);
        cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
        cf.crTextColor = C_TEXT;
        cf.yHeight = 200;
        strcpy(cf.szFaceName, "Consolas");
        SendMessage(g_hOutput, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    }

    ts->bRunning = TRUE;

    LPTHREAD_START_ROUTINE procs[] = {PortScanThread, TcpPingThread, IcmpPingThread, DnsThread, IspThread, UpstreamThread};
    ts->hThread = CreateThread(NULL, 0, procs[t], (LPVOID)(INT_PTR)t, 0, NULL);
    UpdateAll();
    UpdateUI(t);
}

/* ==== SETTINGS DIALOG ==== */

LRESULT CALLBACK SettingsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HWND hThemeBtns[6], hPortSlider, hPingSlider, hThreadSlider;
    static HWND hChkGraph, hChkHist, hChkSound, hPortLabel, hPingLabel, hThreadLabel;
    static HWND hToolChks[NUM_TOOLS];
    /* Persistent bg brush — trackbars (and other built-in controls) ask
     * the parent for this via WM_CTLCOLORSTATIC/BTN whenever they paint
     * the area around their thumb. NULL_BRUSH means the thumb's old
     * position never erases, so the track smears into a solid bar of
     * ghost artifacts as the user drags. */
    static HBRUSH s_brBg = NULL;

    switch (m) {
    case WM_CREATE: {
        HINSTANCE hi = ((LPCREATESTRUCT)l)->hInstance;
        if (!s_brBg) s_brBg = CreateSolidBrush(C_SETTINGS_BG);
        HFONT hf = CreateFont(14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        HFONT hfSmall = CreateFont(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");

        int y = 15;
        CreateWindow("STATIC", "COLOR THEME", WS_CHILD | WS_VISIBLE, 20, y, 200, 18, h, NULL, hi, NULL);
        y += 22;
        for (int i = 0; i < 6; i++) {
            hThemeBtns[i] = CreateWindow("BUTTON", g_szThemes[i], WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0),
                20 + (i % 3) * 90, y + (i / 3) * 22, 85, 20, h, (HMENU)(LONG_PTR)(4001 + i), hi, NULL);
            SendMessage(hThemeBtns[i], WM_SETFONT, (WPARAM)hfSmall, TRUE);
            if (i == g_Settings.nTheme) SendMessage(hThemeBtns[i], BM_SETCHECK, BST_CHECKED, 0);
        }

        y += 55;
        CreateWindow("STATIC", "PORT TIMEOUT", WS_CHILD | WS_VISIBLE, 20, y, 120, 16, h, NULL, hi, NULL);
        hPortSlider = CreateWindow(TRACKBAR_CLASS, "", WS_CHILD | WS_VISIBLE | TBS_HORZ, 20, y + 16, 200, 22, h, NULL, hi, NULL);
        SendMessage(hPortSlider, TBM_SETRANGE, TRUE, MAKELPARAM(100, 2000));
        SendMessage(hPortSlider, TBM_SETPOS, TRUE, g_Settings.nPortTimeout);
        char buf[32];
        sprintf(buf, "%dms", g_Settings.nPortTimeout);
        hPortLabel = CreateWindow("STATIC", buf, WS_CHILD | WS_VISIBLE, 225, y + 18, 50, 16, h, NULL, hi, NULL);

        y += 42;
        CreateWindow("STATIC", "PING TIMEOUT", WS_CHILD | WS_VISIBLE, 20, y, 120, 16, h, NULL, hi, NULL);
        hPingSlider = CreateWindow(TRACKBAR_CLASS, "", WS_CHILD | WS_VISIBLE | TBS_HORZ, 20, y + 16, 200, 22, h, NULL, hi, NULL);
        SendMessage(hPingSlider, TBM_SETRANGE, TRUE, MAKELPARAM(500, 5000));
        SendMessage(hPingSlider, TBM_SETPOS, TRUE, g_Settings.nPingTimeout);
        sprintf(buf, "%dms", g_Settings.nPingTimeout);
        hPingLabel = CreateWindow("STATIC", buf, WS_CHILD | WS_VISIBLE, 225, y + 18, 50, 16, h, NULL, hi, NULL);

        y += 42;
        CreateWindow("STATIC", "SCAN RATE (interval ms)", WS_CHILD | WS_VISIBLE, 20, y, 180, 16, h, NULL, hi, NULL);
        hThreadSlider = CreateWindow(TRACKBAR_CLASS, "", WS_CHILD | WS_VISIBLE | TBS_HORZ, 20, y + 16, 200, 22, h, NULL, hi, NULL);
        SendMessage(hThreadSlider, TBM_SETRANGE, TRUE, MAKELPARAM(5, 200));
        SendMessage(hThreadSlider, TBM_SETPOS, TRUE, g_Settings.nScanDelay);
        sprintf(buf, "%dms", g_Settings.nScanDelay);
        hThreadLabel = CreateWindow("STATIC", buf, WS_CHILD | WS_VISIBLE, 225, y + 18, 50, 16, h, NULL, hi, NULL);

        y += 45;
        hChkGraph = CreateWindow("BUTTON", "Show Graph", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 20, y, 120, 18, h, NULL, hi, NULL);
        hChkHist = CreateWindow("BUTTON", "Show History", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 150, y, 120, 18, h, NULL, hi, NULL);
        SendMessage(hChkGraph, WM_SETFONT, (WPARAM)hfSmall, TRUE);
        SendMessage(hChkHist, WM_SETFONT, (WPARAM)hfSmall, TRUE);
        SendMessage(hChkGraph, BM_SETCHECK, g_Settings.bShowGraph ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessage(hChkHist, BM_SETCHECK, g_Settings.bShowHistory ? BST_CHECKED : BST_UNCHECKED, 0);

        y += 20;
        hChkSound = CreateWindow("BUTTON", "Sound on Complete", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 20, y, 160, 18, h, NULL, hi, NULL);
        SendMessage(hChkSound, WM_SETFONT, (WPARAM)hfSmall, TRUE);
        SendMessage(hChkSound, BM_SETCHECK, g_Settings.bSoundOnComplete ? BST_CHECKED : BST_UNCHECKED, 0);

        y += 28;
        CreateWindow("STATIC", "VISIBLE TOOLS", WS_CHILD | WS_VISIBLE, 20, y, 200, 18, h, NULL, hi, NULL);
        y += 20;
        for (int i = 0; i < NUM_TOOLS; i++) {
            int col = i % 3, row = i / 3;
            hToolChks[i] = CreateWindow("BUTTON", g_szTools[i], WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                20 + col * 90, y + row * 18, 88, 17, h, (HMENU)(LONG_PTR)(4100 + i), hi, NULL);
            SendMessage(hToolChks[i], WM_SETFONT, (WPARAM)hfSmall, TRUE);
            SendMessage(hToolChks[i], BM_SETCHECK, g_Settings.bToolVisible[i] ? BST_CHECKED : BST_UNCHECKED, 0);
        }

        y += ((NUM_TOOLS + 2) / 3) * 18 + 15;
        CreateWindow("BUTTON", "Apply", WS_CHILD | WS_VISIBLE, 20, y, 80, 28, h, (HMENU)4040, hi, NULL);
        CreateWindow("BUTTON", "Reset", WS_CHILD | WS_VISIBLE, 108, y, 80, 28, h, (HMENU)4041, hi, NULL);
        CreateWindow("BUTTON", "Close", WS_CHILD | WS_VISIBLE, 196, y, 80, 28, h, (HMENU)4042, hi, NULL);
        return 0;
    }
    case WM_HSCROLL: {
        char buf[32];
        if ((HWND)l == hPortSlider)   { sprintf(buf, "%dms", (int)SendMessage(hPortSlider, TBM_GETPOS, 0, 0)); SetWindowText(hPortLabel, buf); }
        else if ((HWND)l == hPingSlider)   { sprintf(buf, "%dms", (int)SendMessage(hPingSlider, TBM_GETPOS, 0, 0)); SetWindowText(hPingLabel, buf); }
        else if ((HWND)l == hThreadSlider) { sprintf(buf, "%dms", (int)SendMessage(hThreadSlider, TBM_GETPOS, 0, 0)); SetWindowText(hThreadLabel, buf); }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id == 4040) { /* Apply */
            for (int i = 0; i < 6; i++)
                if (SendMessage(hThemeBtns[i], BM_GETCHECK, 0, 0) == BST_CHECKED) g_Settings.nTheme = i;
            g_Settings.nPortTimeout = SendMessage(hPortSlider, TBM_GETPOS, 0, 0);
            g_Settings.nPingTimeout = SendMessage(hPingSlider, TBM_GETPOS, 0, 0);
            g_Settings.nScanDelay = SendMessage(hThreadSlider, TBM_GETPOS, 0, 0);
            g_Settings.bShowGraph = SendMessage(hChkGraph, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_Settings.bShowHistory = SendMessage(hChkHist, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_Settings.bSoundOnComplete = SendMessage(hChkSound, BM_GETCHECK, 0, 0) == BST_CHECKED;
            for (int i = 0; i < NUM_TOOLS; i++)
                g_Settings.bToolVisible[i] = SendMessage(hToolChks[i], BM_GETCHECK, 0, 0) == BST_CHECKED;
            SaveSettings();
            SetDarkTitleBar(g_hWnd);
            /* Theme changed — recompute breathing endpoints off the new accent
             * and force an immediate tick so the border picks up without waiting
             * on window refocus. */
            ComputeGlowEndpoints();
            GlowTick();
            LayoutControls(g_nWinWidth, g_nWinHeight);
            InvalidateRect(g_hWnd, NULL, TRUE);
        }
        else if (id == 4041) { /* Reset */
            g_Settings.nTheme = 0;
            g_Settings.nPortTimeout = 500;
            g_Settings.nPingTimeout = 1000;
            g_Settings.nScanDelay = 15;
            g_Settings.bShowGraph = TRUE;
            g_Settings.bShowHistory = TRUE;
            g_Settings.bSoundOnComplete = FALSE;
            for (int i = 0; i < NUM_TOOLS; i++) g_Settings.bToolVisible[i] = TRUE;
            SendMessage(hThemeBtns[0], BM_SETCHECK, BST_CHECKED, 0);
            for (int i = 1; i < 6; i++) SendMessage(hThemeBtns[i], BM_SETCHECK, BST_UNCHECKED, 0);
            SendMessage(hPortSlider, TBM_SETPOS, TRUE, 500); SetWindowText(hPortLabel, "500ms");
            SendMessage(hPingSlider, TBM_SETPOS, TRUE, 1000); SetWindowText(hPingLabel, "1000ms");
            SendMessage(hThreadSlider, TBM_SETPOS, TRUE, 15); SetWindowText(hThreadLabel, "15ms");
            SendMessage(hChkGraph, BM_SETCHECK, BST_CHECKED, 0);
            SendMessage(hChkHist, BM_SETCHECK, BST_CHECKED, 0);
            SendMessage(hChkSound, BM_SETCHECK, BST_UNCHECKED, 0);
            for (int i = 0; i < NUM_TOOLS; i++) SendMessage(hToolChks[i], BM_SETCHECK, BST_CHECKED, 0);
            SaveSettings();
        }
        else if (id == 4042) DestroyWindow(h);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH hb = CreateSolidBrush(C_SETTINGS_BG);
        FillRect(hdc, &rc, hb);
        DeleteObject(hb);
        /* Border pulses with the global glow phase. Foreground window gets
         * the live lit color; background windows hold dim. Matches the DWM
         * border behavior on Win11 for custom-framed popups on any Windows. */
        COLORREF bc = (GetForegroundWindow() == h) ? g_glowCurrent : g_glowDim;
        if (bc == RGB(0,0,0)) bc = T.accent; /* fallback before first tick */
        HPEN hp = CreatePen(PS_SOLID, 2, bc);
        SelectObject(hdc, hp);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 0, 0, rc.right, rc.bottom);
        DeleteObject(hp);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: {
        /* Fill with the real settings bg brush every erase cycle — this
         * is what gives the trackbar, checkboxes, radios something clean
         * to paint over when they invalidate themselves. Without this,
         * the control's non-thumb/non-box regions keep whatever was
         * drawn there last and accumulate smear. */
        HDC hdc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        if (!s_brBg) s_brBg = CreateSolidBrush(C_SETTINGS_BG);
        FillRect(hdc, &rc, s_brBg);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        /* Return a REAL brush (not NULL_BRUSH). Trackbars and checkboxes
         * use this brush to erase the area around their moving parts.
         * NULL_BRUSH is the classic "why are my sliders smearing" bug. */
        HDC hdc = (HDC)w;
        SetTextColor(hdc, C_TEXT);
        SetBkMode(hdc, TRANSPARENT);
        if (!s_brBg) s_brBg = CreateSolidBrush(C_SETTINGS_BG);
        return (LRESULT)s_brBg;
    }
    case WM_DESTROY:
        if (s_brBg) { DeleteObject(s_brBg); s_brBg = NULL; }
        g_bSettingsOpen = FALSE;
        g_hSettingsWnd = NULL;
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

void ShowSettingsDialog(void) {
    if (g_bSettingsOpen) { SetFocus(g_hSettingsWnd); return; }
    g_bSettingsOpen = TRUE;
    WNDCLASS wc = {0};
    wc.lpfnWndProc = SettingsProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = "RhinoSettings";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClass(&wc);
    RECT wr;
    GetWindowRect(g_hWnd, &wr);
    int sw = 300, sh = 450;
    g_hSettingsWnd = CreateWindowEx(WS_EX_TOPMOST, "RhinoSettings", "Settings",
        WS_POPUP | WS_VISIBLE,
        wr.left + (wr.right - wr.left - sw) / 2,
        wr.top + (wr.bottom - wr.top - sh) / 2,
        sw, sh, g_hWnd, NULL, GetModuleHandle(NULL), NULL);
}

/* ==== CUSTOM WINDOW PROCS ==== */

/* ============================================================
 *  SIDEBAR PANEL FRAME HELPER  (v12.1)
 * ============================================================
 * Every sidebar panel (Stats/Activity/Graph/Quality/Jitter/Sys/History)
 * had its own 3-line ritual: fill bg, stroke 1px border, draw title.
 * The new design adds a 3px accent left bar + a 1px separator under
 * the title — giving each panel its own "card" header strip. This
 * helper does it all in one call so the 7 proc bodies just draw
 * their content.
 *
 * Returns the Y coordinate where content should start (below the
 * header separator), so callers don't have to track the offset.
 */
static int DrawPanelFrame(HDC hdc, const RECT *rc, const char *title, COLORREF fill) {
    /* Fill */
    HBRUSH hb = CreateSolidBrush(fill);
    FillRect(hdc, (RECT *)rc, hb);
    DeleteObject(hb);

    /* Outer border (subtle) */
    HPEN hp = CreatePen(PS_SOLID, 1, C_STAT_BD);
    HGDIOBJ oldPen = SelectObject(hdc, hp);
    HGDIOBJ oldBr  = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc->left, rc->top, rc->right, rc->bottom);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hp);

    /* 3px accent left bar — the strongest visual cue that this is a
     * panel with its own identity. */
    RECT lbar = {rc->left + 1, rc->top + 1, rc->left + 4, rc->bottom - 1};
    HBRUSH abr = CreateSolidBrush(T.accentLt);
    FillRect(hdc, &lbar, abr);
    DeleteObject(abr);

    /* Title — positioned to the right of the accent bar. */
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, T.accentLt);
    HGDIOBJ oldFont = SelectObject(hdc, g_fTool);
    TextOut(hdc, rc->left + 10, rc->top + 4, title, (int)strlen(title));
    SelectObject(hdc, oldFont);

    /* 1px separator below the title — gives the header its own band. */
    HPEN sep = CreatePen(PS_SOLID, 1, C_STAT_BD);
    oldPen = SelectObject(hdc, sep);
    MoveToEx(hdc, rc->left + 8, rc->top + 19, NULL);
    LineTo  (hdc, rc->right - 8, rc->top + 19);
    SelectObject(hdc, oldPen);
    DeleteObject(sep);

    return rc->top + 24; /* content start Y */
}

LRESULT CALLBACK LiveProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);

        /* v12.1: subtle gradient bg (top = liveBg, bottom = 2/3 of that)
         * instead of the old liveBg→half gradient, and a 1px accent-tinted
         * bottom rule in place of the hard 2px full-frame border. */
        DrawGrad(hdc, &rc, T.liveBg, RGB(
            GetRValue(T.liveBg) * 2 / 3,
            GetGValue(T.liveBg) * 2 / 3,
            GetBValue(T.liveBg) * 2 / 3), TRUE);

        ToolState* ts = &g_Tools[g_nTool];
        BOOL running = ts->bRunning;
        BOOL hasLive = *ts->szLive != 0;

        /* LED dot with soft halo — color + pulse mirror the running state. */
        COLORREF dotC;
        if (running) {
            DWORD tick = GetTickCount() % 1500;
            double pt = (sin((double)tick / 1500.0 * 6.2831853) + 1.0) * 0.5;
            dotC = GlowLerp(RGB(30, 100, 45), C_TEXT_RUN, pt);
        } else if (hasLive) {
            dotC = C_TEXT_LIVE;
        } else {
            dotC = T.accentLt;
        }
        int dotCx = 22, dotCy = (rc.top + rc.bottom) / 2;
        COLORREF halo = RGB(
            (GetRValue(dotC)     + GetRValue(T.liveBg) * 3) / 4,
            (GetGValue(dotC)     + GetGValue(T.liveBg) * 3) / 4,
            (GetBValue(dotC)     + GetBValue(T.liveBg) * 3) / 4);
        HBRUSH hBr = CreateSolidBrush(halo);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        SelectObject(hdc, hBr);
        Ellipse(hdc, dotCx - 10, dotCy - 10, dotCx + 10, dotCy + 10);
        DeleteObject(hBr);
        HBRUSH dBr = CreateSolidBrush(dotC);
        SelectObject(hdc, dBr);
        Ellipse(hdc, dotCx - 5, dotCy - 5, dotCx + 5, dotCy + 5);
        DeleteObject(dBr);

        /* Thin accent rule at the bottom to anchor the panel to the content
         * area below it — replaces the old 2px full rectangle. */
        HPEN rule = CreatePen(PS_SOLID, 1, T.accent);
        SelectObject(hdc, rule);
        MoveToEx(hdc, 0, rc.bottom - 1, NULL);
        LineTo(hdc, rc.right, rc.bottom - 1);
        DeleteObject(rule);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_fBig);
        rc.left = dotCx + 16;
        SetTextColor(hdc, hasLive ? C_TEXT_LIVE : (running ? C_TEXT_RUN : C_TEXT_DIM));
        DrawText(hdc, hasLive ? ts->szLive : (running ? "Running..." : "Ready"),
                 -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK ProgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) {
        /* Suppress system erase — WM_PAINT handles the full fill via
         * double-buffer below. Without this, the system fills with the
         * class brush before WM_PAINT runs, causing a bare-bg flash at
         * every 100ms timer tick. */
        return 1;
    }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);

        /* Double-buffer: compose the whole frame into a memory DC, then
         * BitBlt it out in a single screen write. Eliminates the flicker
         * that was caused by the FillRect(bg) → overdraw(fill) → draw(%)
         * sequence being visible between ticks. */
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP mbm = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ oldBm = SelectObject(mdc, mbm);

        /* v12.1 progress bar:
         *   track      — darker bg panel with a 1px inset shadow at the top
         *   fill       — horizontal gradient (progFg → progGlow) with a
         *                2px accent glow strip along the bottom of the fill
         *   no border  — the darker track against the lighter panel is
         *                contrast enough; the old hard 1px rectangle was
         *                visually heavy. */
        HBRUSH hbBg = CreateSolidBrush(C_PROG_BG);
        FillRect(mdc, &rc, hbBg);
        DeleteObject(hbBg);

        /* 1px top inset shadow (darker) — reads as a recessed track. */
        HPEN shad = CreatePen(PS_SOLID, 1, RGB(
            GetRValue(C_PROG_BG) * 2 / 3,
            GetGValue(C_PROG_BG) * 2 / 3,
            GetBValue(C_PROG_BG) * 2 / 3));
        HGDIOBJ oldP = SelectObject(mdc, shad);
        MoveToEx(mdc, 0, 0, NULL); LineTo(mdc, rc.right, 0);
        SelectObject(mdc, oldP);
        DeleteObject(shad);

        /* Prefer the fine-grained dProgress when a tool has set it
         * (port scan with a /16 range, etc.). Otherwise fall back to
         * the coarse integer nProgress (0-100). dProgress <0 means
         * "unset, use nProgress"; values in [0.0, 1.0] override. */
        double frac;
        if (g_Tools[g_nTool].dProgress >= 0.0)
            frac = g_Tools[g_nTool].dProgress;
        else
            frac = (double)g_Tools[g_nTool].nProgress / 100.0;
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;

        if (frac > 0.0) {
            RECT rf = rc;
            rf.top    += 1;
            rf.bottom -= 1;
            int fullW = rc.right - rc.left;
            int w = (int)(fullW * frac + 0.5);
            /* Guarantee at least 1px of fill once any progress is made —
             * otherwise the round-to-zero at the very start of a huge
             * scan still shows a bare bar. */
            if (w < 1 && frac > 0.0) w = 1;
            rf.right = rc.left + w;
            DrawGrad(mdc, &rf, T.progFg, T.progGlow, FALSE);
            /* 2px accent glow strip at the bottom of the fill. */
            if (rf.bottom - rf.top > 4) {
                RECT glow = {rf.left, rf.bottom - 2, rf.right, rf.bottom};
                HBRUSH gBr = CreateSolidBrush(T.accentLt);
                FillRect(mdc, &glow, gBr);
                DeleteObject(gBr);
            }
        }

        /* Percent label. For fine-grained progress use 1 decimal so
         * huge scans don't sit at "0%" for the first thousand ports. */
        char txt[16];
        double pctF = frac * 100.0;
        if (g_Tools[g_nTool].dProgress >= 0.0 && pctF < 10.0)
            sprintf(txt, "%.1f%%", pctF);
        else
            sprintf(txt, "%d%%", (int)(pctF + 0.5));
        SetBkMode(mdc, TRANSPARENT);
        SelectObject(mdc, g_fUI);
        RECT rshadow = rc; rshadow.top += 1;
        SetTextColor(mdc, RGB(0, 0, 0));
        DrawText(mdc, txt, -1, &rshadow, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SetTextColor(mdc, frac > 0.0 ? C_TEXT : C_TEXT_DIM);
        DrawText(mdc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        /* One-shot blit to the real DC — no intermediate state visible. */
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);

        SelectObject(mdc, oldBm);
        DeleteObject(mbm);
        DeleteDC(mdc);

        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK StatsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc, "STATS", C_STAT_BG);

        ToolState* ts = &g_Tools[g_nTool];
        SelectObject(hdc, g_fStats);
        char buf[64];
        int y = cy;

        if (g_nTool == 0) { /* PORT SCAN */
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Scan:", 5);
            SetTextColor(hdc, C_TEXT_CYAN); sprintf(buf, "%d/%d", ts->nScanned, ts->nTotal); TextOut(hdc, 57, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Open:", 5);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%d", ts->nOpenPorts); TextOut(hdc, 57, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Speed:", 6);
            SetTextColor(hdc, C_TEXT_LIVE); sprintf(buf, "%.0f/s", ts->dSpeed); TextOut(hdc, 57, y, buf, strlen(buf));
        }
        else if (g_nTool == 1 || g_nTool == 2) { /* PING */
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Sent:", 5);
            SetTextColor(hdc, C_TEXT_CYAN); sprintf(buf, "%d", ts->nPingSeq); TextOut(hdc, 52, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "OK:", 3);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%d", ts->nPingOK); TextOut(hdc, 52, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Avg:", 4);
            SetTextColor(hdc, C_TEXT); sprintf(buf, "%.0fms", ts->dAvgPing); TextOut(hdc, 52, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Min:", 4);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%.0fms", ts->dMinPing < 999999 ? ts->dMinPing : 0); TextOut(hdc, 52, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Max:", 4);
            SetTextColor(hdc, C_QUAL_LOW); sprintf(buf, "%.0fms", ts->dMaxPing); TextOut(hdc, 52, y, buf, strlen(buf));
        }
        else if (g_nTool == 5) { /* BGP */
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "ASN:", 4);
            SetTextColor(hdc, C_TEXT_CYAN);
            if (ts->nOpenPorts > 0) { sprintf(buf, "AS%d", ts->nOpenPorts); TextOut(hdc, 52, y, buf, strlen(buf)); }
            else TextOut(hdc, 52, y, "-", 1);
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "Up:", 3);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%d", ts->nUpstreamOK); TextOut(hdc, 52, y, buf, strlen(buf));
            y += 14; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "/24s:", 5);
            SetTextColor(hdc, C_TEXT_LIVE); sprintf(buf, "%d", ts->nUpstreamTotal); TextOut(hdc, 52, y, buf, strlen(buf));
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK ActProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc, "ACTIVE", C_STAT_BG);

        SelectObject(hdc, g_fSmall);
        int y = cy, cnt = 0;
        for (int i = 0; i < NUM_TOOLS; i++) {
            if (g_Tools[i].bRunning) {
                /* running row: 4x4 green square indicator + tool name */
                RECT rd = {10, y + 3, 16, y + 9};
                HBRUSH hg = CreateSolidBrush(C_TEXT_RUN);
                FillRect(hdc, &rd, hg);
                DeleteObject(hg);
                SetTextColor(hdc, C_TEXT_RUN);
                TextOut(hdc, 20, y, g_szTools[i], strlen(g_szTools[i]));
                y += 12;
                cnt++;
            }
        }
        if (!cnt) { SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "None", 4); }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK GraphProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc, "GRAPH", C_GRAPH_BG);

        /* Grid lines across the content area (below the header separator). */
        HPEN hp = CreatePen(PS_SOLID, 1, C_GRAPH_GRID);
        SelectObject(hdc, hp);
        int chartTop = cy;
        int chartBot = rc.bottom - 4;
        for (int i = 1; i < 4; i++) {
            int y = chartTop + (chartBot - chartTop) * i / 4;
            MoveToEx(hdc, 6, y, NULL);
            LineTo(hdc, rc.right - 6, y);
        }
        DeleteObject(hp);

        double mx = 1;
        for (int i = 0; i < PING_HISTORY; i++)
            if (g_dPingHist[i] > mx) mx = g_dPingHist[i];
        mx *= 1.2;

        int gw = rc.right - 12, gh = chartBot - chartTop;
        hp = CreatePen(PS_SOLID, 2, T.graphLine);
        SelectObject(hdc, hp);
        POINT pts[PING_HISTORY];
        for (int i = 0; i < PING_HISTORY; i++) {
            int idx = (g_nPingIdx + i) % PING_HISTORY;
            pts[i].x = 6 + (gw * i) / (PING_HISTORY - 1);
            pts[i].y = chartBot - (int)(g_dPingHist[idx] * gh / mx);
            if (pts[i].y < chartTop) pts[i].y = chartTop;
            if (pts[i].y > chartBot) pts[i].y = chartBot;
        }
        Polyline(hdc, pts, PING_HISTORY);
        DeleteObject(hp);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK SysProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_LBUTTONDOWN) { g_bSysInfoRevealed = !g_bSysInfoRevealed; InvalidateRect(h, NULL, FALSE); return 0; }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc,
            g_bSysInfoRevealed ? "SYSTEM" : "SYSTEM [+]",
            g_bSysInfoRevealed ? C_STAT_BG : C_HIDDEN_BG);

        if (g_bSysInfoRevealed) {
            SelectObject(hdc, g_fStats);
            int y = cy;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "IP:", 3);
            SetTextColor(hdc, C_TEXT_CYAN); TextOut(hdc, 44, y, g_szLocalIP, strlen(g_szLocalIP));
            y += 13; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "GW:", 3);
            SetTextColor(hdc, C_TEXT); TextOut(hdc, 44, y, g_szGateway, strlen(g_szGateway));
            y += 13; SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "DNS:", 4);
            SetTextColor(hdc, C_TEXT); TextOut(hdc, 44, y, g_szDNS, strlen(g_szDNS));
        } else {
            SelectObject(hdc, g_fSmall);
            SetTextColor(hdc, C_HIDDEN_TEXT);
            TextOut(hdc, 10, cy + 2, "Click to show", 13);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK QualProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc, "QUAL", C_STAT_BG);

        ToolState* ts = &g_Tools[g_nTool];
        if ((g_nTool == 1 || g_nTool == 2) && ts->nPingSeq > 0) {
            double loss = (1.0 - (double)ts->nPingOK / ts->nPingSeq) * 100;
            int q = 100 - (int)loss - (int)(ts->dAvgPing / 5);
            if (q < 0) q = 0;
            if (q > 100) q = 100;
            SelectObject(hdc, g_fLarge);
            SetTextColor(hdc, q > 70 ? C_QUAL_HIGH : q > 40 ? C_QUAL_MED : C_QUAL_LOW);
            char buf[16];
            sprintf(buf, "%d%%", q);
            RECT tr = {0, cy, rc.right, rc.bottom - 4};
            DrawText(hdc, buf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            SelectObject(hdc, g_fSmall);
            SetTextColor(hdc, C_TEXT_DIM);
            RECT tr = {0, cy, rc.right, rc.bottom - 4};
            DrawText(hdc, "--", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK JitterProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc, "JITTER", C_STAT_BG);

        ToolState* ts = &g_Tools[g_nTool];
        if ((g_nTool == 1 || g_nTool == 2) && ts->nPingSeq > 0) {
            SelectObject(hdc, g_fLarge);
            SetTextColor(hdc, ts->dJitter < 10 ? C_QUAL_HIGH : ts->dJitter < 30 ? C_QUAL_MED : C_QUAL_LOW);
            char buf[16];
            sprintf(buf, "%.0f", ts->dJitter);
            RECT tr = {0, cy, rc.right, cy + 22};
            DrawText(hdc, buf, -1, &tr, DT_CENTER);
            SelectObject(hdc, g_fTiny);
            SetTextColor(hdc, C_TEXT_DIM);
            tr.top = cy + 22; tr.bottom = rc.bottom - 4;
            DrawText(hdc, "ms", -1, &tr, DT_CENTER);
        } else {
            SelectObject(hdc, g_fSmall);
            SetTextColor(hdc, C_TEXT_DIM);
            RECT tr = {0, cy, rc.right, rc.bottom - 4};
            DrawText(hdc, "--", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK HistProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawPanelFrame(hdc, &rc, "HISTORY", C_STAT_BG);

        SelectObject(hdc, g_fTiny);
        int y = cy;
        for (int i = 0; i < g_nHistoryCount && i < 5; i++) {
            SetTextColor(hdc, C_TEXT_DIM);
            TextOut(hdc, 10, y, g_History[i].time, strlen(g_History[i].time));
            SetTextColor(hdc, C_TEXT_CYAN);
            char buf[20];
            snprintf(buf, 14, "%.12s", g_History[i].target);
            TextOut(hdc, 60, y, buf, strlen(buf));
            y += 12;
        }
        if (!g_nHistoryCount) { SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, 10, y, "None", 4); }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

/* ==== MAIN WINDOW ==== */

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hWnd = h;
        HINSTANCE hi = ((LPCREATESTRUCT)l)->hInstance;

        for (int i = 0; i < NUM_TOOLS; i++) {
            memset(&g_Tools[i], 0, sizeof(ToolState));
            InitializeCriticalSection(&g_Tools[i].cs);
            g_Tools[i].dMinPing = 999999;
            g_Tools[i].dProgress = -1.0;  /* -1 = use nProgress fallback */
        }
        InitializeCriticalSection(&g_csScan);
        GetSysInfo();

        WNDCLASS wc = {0};
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hInstance = hi;
        wc.lpfnWndProc = LiveProc;  wc.lpszClassName = "Live";  RegisterClass(&wc);
        wc.lpfnWndProc = ProgProc;  wc.lpszClassName = "Prog";  RegisterClass(&wc);
        wc.lpfnWndProc = StatsProc; wc.lpszClassName = "Stats"; RegisterClass(&wc);
        wc.lpfnWndProc = ActProc;   wc.lpszClassName = "Act";   RegisterClass(&wc);
        wc.lpfnWndProc = GraphProc; wc.lpszClassName = "Graph"; RegisterClass(&wc);
        wc.lpfnWndProc = SysProc;   wc.lpszClassName = "Sys";   RegisterClass(&wc);
        wc.lpfnWndProc = QualProc;  wc.lpszClassName = "Qual";  RegisterClass(&wc);
        wc.lpfnWndProc = JitterProc; wc.lpszClassName = "Jit";  RegisterClass(&wc);
        wc.lpfnWndProc = HistProc;  wc.lpszClassName = "Hist";  RegisterClass(&wc);

        g_fUI    = CreateFont(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fMono  = CreateFont(13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
        g_fTitle = CreateFont(28, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fTool  = CreateFont(10, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fSmall = CreateFont(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fTiny  = CreateFont(10, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fBig   = CreateFont(14, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        g_fStats = CreateFont(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        g_fLarge = CreateFont(18, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");

        g_brBg     = CreateSolidBrush(C_BG);
        g_brPanel  = CreateSolidBrush(C_PANEL);
        g_brInput  = CreateSolidBrush(C_INPUT);
        g_brOutput = CreateSolidBrush(C_OUTPUT);
        g_brStat   = CreateSolidBrush(C_STAT_BG);
        g_brScroll = CreateSolidBrush(C_SCROLLBAR);

        for (int i = 0; i < NUM_TOOLS; i++)
            g_hToolBtns[i] = CreateWindow("BUTTON", g_szTools[i], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                0, 0, 110, 30, h, (HMENU)(LONG_PTR)(ID_TOOL_BASE + i), hi, NULL);

        g_hLive     = CreateWindow("Live",  "", WS_CHILD | WS_VISIBLE, 0, 0, 100, 45, h, (HMENU)ID_LIVE, hi, NULL);
        g_hStats    = CreateWindow("Stats", "", WS_CHILD | WS_VISIBLE, 0, 0, 175, 100, h, NULL, hi, NULL);
        g_hActivity = CreateWindow("Act",   "", WS_CHILD | WS_VISIBLE, 0, 0, 175, 85, h, NULL, hi, NULL);
        g_hGraph    = CreateWindow("Graph", "", WS_CHILD | WS_VISIBLE, 0, 0, 175, 110, h, NULL, hi, NULL);
        g_hQuality  = CreateWindow("Qual",  "", WS_CHILD | WS_VISIBLE, 0, 0, 85, 70, h, NULL, hi, NULL);
        g_hJitter   = CreateWindow("Jit",   "", WS_CHILD | WS_VISIBLE, 0, 0, 85, 70, h, NULL, hi, NULL);
        g_hSysInfo  = CreateWindow("Sys",   "", WS_CHILD | WS_VISIBLE, 0, 0, 175, 75, h, NULL, hi, NULL);
        g_hHistory  = CreateWindow("Hist",  "", WS_CHILD | WS_VISIBLE, 0, 0, 175, 90, h, NULL, hi, NULL);

        g_hLblHost   = CreateWindow("STATIC", "Target:", WS_CHILD | WS_VISIBLE, 0, 0, 80, 16, h, NULL, hi, NULL);
        g_hInputHost = CreateWindowEx(0, "EDIT", "", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 400, 32, h, (HMENU)ID_INPUT_HOST, hi, NULL);
        g_hLblPort   = CreateWindow("STATIC", "Start:", WS_CHILD | WS_VISIBLE, 0, 0, 50, 16, h, NULL, hi, NULL);
        g_hInputPort = CreateWindowEx(0, "EDIT", "1", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 70, 32, h, (HMENU)ID_INPUT_PORT, hi, NULL);
        g_hLblPort2  = CreateWindow("STATIC", "End:", WS_CHILD | WS_VISIBLE, 0, 0, 50, 16, h, NULL, hi, NULL);
        g_hInputPort2 = CreateWindowEx(0, "EDIT", "1024", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 70, 32, h, (HMENU)ID_INPUT_PORT2, hi, NULL);

        SendMessage(g_hLblHost, WM_SETFONT, (WPARAM)g_fSmall, TRUE);
        SendMessage(g_hLblPort, WM_SETFONT, (WPARAM)g_fSmall, TRUE);
        SendMessage(g_hLblPort2, WM_SETFONT, (WPARAM)g_fSmall, TRUE);
        SendMessage(g_hInputHost, WM_SETFONT, (WPARAM)g_fUI, TRUE);
        SendMessage(g_hInputPort, WM_SETFONT, (WPARAM)g_fUI, TRUE);
        SendMessage(g_hInputPort2, WM_SETFONT, (WPARAM)g_fUI, TRUE);

        g_hBtnRun      = CreateWindow("BUTTON", "RUN",      WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 80, 40, h, (HMENU)ID_BTN_RUN, hi, NULL);
        g_hBtnStop     = CreateWindow("BUTTON", "STOP",     WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_DISABLED, 0, 0, 80, 40, h, (HMENU)ID_BTN_STOP, hi, NULL);
        g_hBtnClear    = CreateWindow("BUTTON", "CLEAR",    WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 65, 40, h, (HMENU)ID_BTN_CLEAR, hi, NULL);
        g_hBtnExport   = CreateWindow("BUTTON", "EXPORT",   WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 65, 40, h, (HMENU)ID_BTN_EXPORT, hi, NULL);
        g_hBtnPreset   = CreateWindow("BUTTON", "PRESETS",  WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 65, 40, h, (HMENU)ID_BTN_PRESET, hi, NULL);
        g_hBtnSettings = CreateWindow("BUTTON", "SETTINGS", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 75, 40, h, (HMENU)ID_BTN_SETTINGS, hi, NULL);
        g_hProgress    = CreateWindow("Prog", "", WS_CHILD | WS_VISIBLE, 0, 0, 200, 30, h, (HMENU)ID_PROGRESS, hi, NULL);

        /* Try Msftedit class first, fall back to RichEdit20A */
        g_hOutput = CreateWindowEx(0, "RICHEDIT50W", "",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY | ES_NOHIDESEL,
            0, 0, 400, 300, h, (HMENU)ID_OUTPUT, hi, NULL);
        if (!g_hOutput)
            g_hOutput = CreateWindowEx(0, "RichEdit20A", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY | ES_NOHIDESEL,
                0, 0, 400, 300, h, (HMENU)ID_OUTPUT, hi, NULL);
        SendMessage(g_hOutput, WM_SETFONT, (WPARAM)g_fMono, TRUE);
        SendMessage(g_hOutput, EM_SETBKGNDCOLOR, 0, (LPARAM)C_OUTPUT);
        {
            CHARFORMAT cf = {0};
            cf.cbSize = sizeof(CHARFORMAT);
            cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
            cf.crTextColor = C_TEXT;
            cf.yHeight = 200;
            strcpy(cf.szFaceName, "Consolas");
            SendMessage(g_hOutput, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        }
        SendMessage(g_hOutput, EM_SETLIMITTEXT, MAX_OUTPUT, 0);

        /* Dark scrollbars on all controls */
        ApplyDarkTheme(g_hOutput);
        /* Set word break proc so double-click selects full IPs */
        SendMessage(g_hOutput, EM_SETWORDBREAKPROC, 0, (LPARAM)OutputWordBreak);
        ApplyDarkTheme(g_hInputHost);
        ApplyDarkTheme(g_hInputPort);
        ApplyDarkTheme(g_hInputPort2);

        LoadSettings();
        SetDarkTitleBar(h);
        /* Breathing accent border (matches RhinoSniff). Set up once at
         * startup — endpoints recompute on theme change, and the tick
         * timer runs until WM_DESTROY. */
        g_bGlowWin11 = DetectWin11();
        ComputeGlowEndpoints();
        RegisterGlowWindow(h);
        SetTimer(h, ID_TIMER_GLOW, GLOW_TICK_MS, NULL);
        SetTimer(h, ID_TIMER, 100, NULL);
        UpdateLabels();
        return 0;
    }
    case WM_SIZE: {
        RECT rc;
        GetClientRect(h, &rc);
        LayoutControls(rc.right, rc.bottom);
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)l;
        mmi->ptMinTrackSize.x = MIN_WIDTH;
        mmi->ptMinTrackSize.y = MIN_HEIGHT;
        return 0;
    }
    case WM_TIMER:
        if (w == ID_TIMER) UpdateAll();
        else if (w == ID_TIMER_GLOW) GlowTick();
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(w);
        int notif = HIWORD(w);

        /* v12.1 — track focus on the 3 input edits so WM_ERASEBKGND can
         * paint an accent ring around the focused one. Full-rect invalidate
         * (3px margin so the entire 2px-out frame is guaranteed inside the
         * dirty region; child edit paint won't race against strip edges). */
        if ((id == ID_INPUT_HOST || id == ID_INPUT_PORT || id == ID_INPUT_PORT2) &&
            (notif == EN_SETFOCUS || notif == EN_KILLFOCUS))
        {
            HWND prev = g_hFocusedEdit;
            g_hFocusedEdit = (notif == EN_SETFOCUS) ? (HWND)l : NULL;
            HWND targets[2] = { prev, g_hFocusedEdit };
            for (int k = 0; k < 2; k++) {
                if (!targets[k] || !IsWindow(targets[k])) continue;
                RECT er; GetWindowRect(targets[k], &er);
                MapWindowPoints(NULL, h, (POINT*)&er, 2);
                InflateRect(&er, 3, 3);
                InvalidateRect(h, &er, TRUE);
            }
        }

        if (id >= ID_TOOL_BASE && id < ID_TOOL_BASE + NUM_TOOLS) {
            g_nTool = id - ID_TOOL_BASE;
            UpdateLabels();
            UpdateAll();
            UpdateUI(g_nTool);
        }
        else if (id == ID_BTN_RUN)      StartTool();
        else if (id == ID_BTN_STOP)     g_Tools[g_nTool].bStop = TRUE;
        else if (id == ID_BTN_CLEAR)    Tool_Clear(g_nTool);
        else if (id == ID_BTN_EXPORT)   ExportResults();
        else if (id == ID_BTN_PRESET)   ShowPresetMenu();
        else if (id == ID_BTN_SETTINGS) ShowSettingsDialog();
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)w;
        HWND hc = (HWND)l;
        (void)hc;
        SetTextColor(hdc, C_TEXT);
        SetBkColor(hdc, C_INPUT);
        return (LRESULT)g_brInput;
    }
    case WM_CTLCOLORSTATIC: {
        /* v12.1: the three input labels (Target / Port / Port-range) get
         * an accent-dim tint so the caption / field reads as a grouped
         * "field" region rather than free-floating text. Other statics
         * keep the standard foreground color. */
        HDC hdc = (HDC)w;
        HWND hc = (HWND)l;
        SetBkMode(hdc, TRANSPARENT);
        if (hc == g_hLblHost || hc == g_hLblPort || hc == g_hLblPort2) {
            SetTextColor(hdc, T.accentLt);
        } else {
            SetTextColor(hdc, C_TEXT);
        }
        return (LRESULT)g_brPanel;
    }
    case WM_CTLCOLORSCROLLBAR:
        return (LRESULT)g_brScroll;
    case WM_ERASEBKGND: {
        HDC hdc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(hdc, &rc, g_brBg);

        /* v12.1: title header band removed — title bar already carries the
         * app name. The main content panel now starts 4px from the top. */
        RECT rp = {10, 4, rc.right - 10, rc.bottom - 10};
        FillRect(hdc, &rp, g_brPanel);

        /* v12.1 focus ring — 2px clearance so the Rectangle() stroke lives
         * fully outside the edit control. At 1px the bottom/right edges
         * landed on the edit's window-rect boundary and got wiped when
         * the child's WM_PAINT ran after the parent's WM_ERASEBKGND, which
         * is what produced the U-shape. */
        HWND edits[3] = { g_hInputHost, g_hInputPort, g_hInputPort2 };
        COLORREF subtleFrame = RGB(38, 28, 48);
        for (int k = 0; k < 3; k++) {
            if (!edits[k] || !IsWindowVisible(edits[k])) continue;
            RECT er; GetWindowRect(edits[k], &er);
            MapWindowPoints(NULL, h, (POINT*)&er, 2);
            InflateRect(&er, 2, 2);
            COLORREF frameC = (edits[k] == g_hFocusedEdit)
                              ? T.accentLt
                              : subtleFrame;
            HPEN fp = CreatePen(PS_SOLID, 1, frameC);
            HGDIOBJ op = SelectObject(hdc, fp);
            HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, er.left, er.top, er.right, er.bottom);
            SelectObject(hdc, op);
            SelectObject(hdc, ob);
            DeleteObject(fp);
        }
        return 1;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT ds = (LPDRAWITEMSTRUCT)l;
        int id = ds->CtlID;
        HDC hdc = ds->hDC;
        RECT rc = ds->rcItem;
        BOOL dis = ds->itemState & ODS_DISABLED;

        if (id >= ID_TOOL_BASE && id < ID_TOOL_BASE + NUM_TOOLS) {
            int idx = id - ID_TOOL_BASE;
            BOOL sel = (idx == g_nTool), run = g_Tools[idx].bRunning;

            /* v12.1 flat tab design:
             *   inactive  — panel-colored bg (blends in), dim text
             *   active    — slightly tinted bg, full-strength text, 2px
             *               accent underline at the bottom
             *   running   — panel-colored bg, running-green text, 2px
             *               running-green underline, pulsing LED dot
             *               to the left of the label
             * The old "top accent strip" is moved to the bottom so the
             * active tab visually connects to the content area below. */
            COLORREF bgc = sel ? T.btnSel : C_PANEL;
            HBRUSH hb = CreateSolidBrush(bgc);
            FillRect(hdc, &rc, hb); DeleteObject(hb);

            if (sel || run) {
                RECT rt = {rc.left, rc.bottom - 2, rc.right, rc.bottom};
                HBRUSH ub = CreateSolidBrush(run ? C_TEXT_RUN : T.accentLt);
                FillRect(hdc, &rt, ub); DeleteObject(ub);
            }

            int textShift = 0;
            if (run) {
                /* Pulsing running dot — independent phase from the DWM border
                 * so the two animations don't feel mechanically locked. */
                DWORD tick = GetTickCount() % 1200;
                double pt = (sin((double)tick / 1200.0 * 6.2831853) + 1.0) * 0.5;
                COLORREF dotC = GlowLerp(RGB(28, 90, 40), C_TEXT_RUN, pt);
                int cy = (rc.top + rc.bottom) / 2;
                /* soft outer halo */
                COLORREF halo = RGB(
                    (GetRValue(dotC) + GetRValue(bgc) * 2) / 3,
                    (GetGValue(dotC) + GetGValue(bgc) * 2) / 3,
                    (GetBValue(dotC) + GetBValue(bgc) * 2) / 3);
                HBRUSH hBr = CreateSolidBrush(halo);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                SelectObject(hdc, hBr);
                Ellipse(hdc, rc.left + 6, cy - 6, rc.left + 18, cy + 6);
                DeleteObject(hBr);
                /* inner dot */
                HBRUSH dBr = CreateSolidBrush(dotC);
                SelectObject(hdc, dBr);
                Ellipse(hdc, rc.left + 8, cy - 4, rc.left + 16, cy + 4);
                DeleteObject(dBr);
                textShift = 8;
            }

            SetTextColor(hdc, run ? C_TEXT_RUN : (sel ? C_TEXT : C_TEXT_DIM));
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fTool);
            RECT rtx = rc;
            rtx.left += textShift;
            DrawText(hdc, g_szTools[idx], -1, &rtx, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        if (id == ID_BTN_RUN) {
            /* Primary action. Vertical gradient + 1px top inner highlight
             * for a subtle raised feel. No outer border — the contrast
             * against the panel bg is enough. */
            COLORREF top = dis ? RGB(28, 62, 38)  : C_BTN_RUN_LT;
            COLORREF bot = dis ? RGB(14, 36, 22)  : C_BTN_RUN;
            DrawGrad(hdc, &rc, top, bot, TRUE);
            if (!dis) {
                COLORREF hi = RGB(
                    (GetRValue(top) + 40 > 255) ? 255 : GetRValue(top) + 40,
                    (GetGValue(top) + 40 > 255) ? 255 : GetGValue(top) + 40,
                    (GetBValue(top) + 40 > 255) ? 255 : GetBValue(top) + 40);
                HPEN hl = CreatePen(PS_SOLID, 1, hi);
                SelectObject(hdc, hl);
                MoveToEx(hdc, rc.left, rc.top, NULL);
                LineTo(hdc, rc.right, rc.top);
                DeleteObject(hl);
            }
            SetTextColor(hdc, dis ? C_TEXT_DIM : C_TEXT);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fUI);
            DrawText(hdc, "RUN", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        if (id == ID_BTN_STOP) {
            /* Danger variant, same structure as RUN. */
            COLORREF top = dis ? RGB(58, 30, 30)  : RGB(175, 55, 55);
            COLORREF bot = dis ? RGB(34, 18, 18)  : C_BTN_STOP;
            DrawGrad(hdc, &rc, top, bot, TRUE);
            if (!dis) {
                COLORREF hi = RGB(
                    (GetRValue(top) + 40 > 255) ? 255 : GetRValue(top) + 40,
                    GetGValue(top) + 20,
                    GetBValue(top) + 20);
                HPEN hl = CreatePen(PS_SOLID, 1, hi);
                SelectObject(hdc, hl);
                MoveToEx(hdc, rc.left, rc.top, NULL);
                LineTo(hdc, rc.right, rc.top);
                DeleteObject(hl);
            }
            SetTextColor(hdc, dis ? C_TEXT_DIM : C_TEXT);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fUI);
            DrawText(hdc, "STOP", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        if (id == ID_BTN_CLEAR || id == ID_BTN_EXPORT || id == ID_BTN_PRESET || id == ID_BTN_SETTINGS) {
            /* All four secondaries identical — no special-cased SETTINGS.
             * Unified flat look with a single 1px subtle border and a
             * 1px top inner highlight for the same raised feel as RUN/STOP. */
            HBRUSH hb = CreateSolidBrush(C_BTN_NORM);
            FillRect(hdc, &rc, hb); DeleteObject(hb);
            COLORREF hi = RGB(
                GetRValue(C_BTN_NORM) + 22,
                GetGValue(C_BTN_NORM) + 14,
                GetBValue(C_BTN_NORM) + 18);
            HPEN hl = CreatePen(PS_SOLID, 1, hi);
            SelectObject(hdc, hl);
            MoveToEx(hdc, rc.left, rc.top, NULL);
            LineTo(hdc, rc.right, rc.top);
            DeleteObject(hl);
            HPEN hp = CreatePen(PS_SOLID, 1, C_STAT_BD);
            SelectObject(hdc, hp);
            SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, 0, 0, rc.right, rc.bottom);
            DeleteObject(hp);
            SetTextColor(hdc, C_TEXT);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fSmall);
            const char* txt = id == ID_BTN_CLEAR ? "CLEAR" : id == ID_BTN_EXPORT ? "EXPORT" :
                              id == ID_BTN_PRESET ? "PRESETS" : "SETTINGS";
            DrawText(hdc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        return 0;
    }
    case WM_CONTEXTMENU: {
        HWND target = (HWND)w;
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        HMENU hMenu = CreatePopupMenu();
        if (target == g_hOutput) {
            /* Output: Copy + Select All */
            DWORD selStart = 0, selEnd = 0;
            SendMessage(g_hOutput, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
            BOOL hasSel = (selStart != selEnd);
            AppendMenu(hMenu, MF_STRING | (hasSel ? 0 : MF_GRAYED), 1, "Copy\tCtrl+C");
            AppendMenu(hMenu, MF_SEPARATOR, 0, NULL);
            AppendMenu(hMenu, MF_STRING, 2, "Select All\tCtrl+A");
            int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, NULL);
            if (cmd == 1) SendMessage(g_hOutput, WM_COPY, 0, 0);
            else if (cmd == 2) SendMessage(g_hOutput, EM_SETSEL, 0, -1);
        } else if (target == g_hInputHost || target == g_hInputPort || target == g_hInputPort2) {
            /* Input fields: Cut, Copy, Paste, Select All */
            DWORD selStart = 0, selEnd = 0;
            SendMessage(target, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
            BOOL hasSel = (selStart != selEnd);
            BOOL canPaste = IsClipboardFormatAvailable(CF_TEXT);
            AppendMenu(hMenu, MF_STRING | (hasSel ? 0 : MF_GRAYED), 1, "Cut\tCtrl+X");
            AppendMenu(hMenu, MF_STRING | (hasSel ? 0 : MF_GRAYED), 2, "Copy\tCtrl+C");
            AppendMenu(hMenu, MF_STRING | (canPaste ? 0 : MF_GRAYED), 3, "Paste\tCtrl+V");
            AppendMenu(hMenu, MF_SEPARATOR, 0, NULL);
            AppendMenu(hMenu, MF_STRING, 4, "Select All\tCtrl+A");
            int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, NULL);
            if (cmd == 1) SendMessage(target, WM_CUT, 0, 0);
            else if (cmd == 2) SendMessage(target, WM_COPY, 0, 0);
            else if (cmd == 3) SendMessage(target, WM_PASTE, 0, 0);
            else if (cmd == 4) SendMessage(target, EM_SETSEL, 0, -1);
        }
        DestroyMenu(hMenu);
        return 0;
    }
    case WM_DESTROY: {
        SaveSettings();
        KillTimer(h, ID_TIMER);
        KillTimer(h, ID_TIMER_GLOW);
        UnregisterGlowWindow(h);
        for (int i = 0; i < NUM_TOOLS; i++) {
            g_Tools[i].bStop = TRUE;
            if (g_Tools[i].hThread) {
                WaitForSingleObject(g_Tools[i].hThread, 1000);
                CloseHandle(g_Tools[i].hThread);
            }
            DeleteCriticalSection(&g_Tools[i].cs);
        }
        DeleteCriticalSection(&g_csScan);
        DeleteObject(g_fUI); DeleteObject(g_fMono); DeleteObject(g_fTitle);
        DeleteObject(g_fTool); DeleteObject(g_fSmall); DeleteObject(g_fTiny);
        DeleteObject(g_fBig); DeleteObject(g_fStats); DeleteObject(g_fLarge);
        DeleteObject(g_brBg); DeleteObject(g_brPanel); DeleteObject(g_brInput);
        DeleteObject(g_brOutput); DeleteObject(g_brStat); DeleteObject(g_brScroll);
        WSACleanup();
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProc(h, m, w, l);
}

/* ==== ENTRY POINT ==== */

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    /* Wipe the crash-trace log at startup so each session gets a fresh
     * file. Location: %TEMP%\rhinomt.log */
    {
        char path[MAX_PATH];
        if (GetTempPathA(MAX_PATH, path)) {
            strncat(path, "rhinomt.log", MAX_PATH - strlen(path) - 1);
            FILE* f = fopen(path, "w");
            if (f) fclose(f);
        }
    }
    Trace("=== Rhino Multi Tool v12.1 startup ===");
    INITCOMMONCONTROLSEX ic = {sizeof(ic), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&ic);
    /* Load RichEdit control */
    HMODULE hRich = LoadLibrary("Msftedit.dll");
    if (!hRich) hRich = LoadLibrary("Riched20.dll");
    EnableDarkScrollbars();
    WSADATA ws;
    if (WSAStartup(MAKEWORD(2, 2), &ws) != 0) {
        MessageBox(NULL, "Winsock initialization failed", "Error", MB_ICONERROR);
        return 1;
    }
    WNDCLASSEX wc = {sizeof(wc), CS_HREDRAW | CS_VREDRAW, WndProc, 0, 0, hi,
        LoadIcon(hi, MAKEINTRESOURCE(101)), LoadCursor(NULL, IDC_ARROW), NULL, NULL, "RhinoMT", NULL};
    RegisterClassEx(&wc);
    int x = (GetSystemMetrics(SM_CXSCREEN) - APP_WIDTH) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - APP_HEIGHT) / 2;
    HWND h = CreateWindowEx(0, "RhinoMT", "Rhino's Multi Tool v12.1",
        WS_OVERLAPPEDWINDOW, x, y, APP_WIDTH, APP_HEIGHT, NULL, NULL, hi, NULL);
    /* Set window icons (taskbar + title bar) */
    HICON hIconBig = LoadIcon(hi, MAKEINTRESOURCE(101));
    HICON hIconSmall = (HICON)LoadImage(hi, MAKEINTRESOURCE(101), IMAGE_ICON, 16, 16, 0);
    if (hIconBig) SendMessage(h, WM_SETICON, ICON_BIG, (LPARAM)hIconBig);
    if (hIconSmall) SendMessage(h, WM_SETICON, ICON_SMALL, (LPARAM)hIconSmall);
    ShowWindow(h, show);
    UpdateWindow(h);
    MSG m;
    while (GetMessage(&m, NULL, 0, 0)) {
        /* Ctrl+A in RichEdit = select all */
        if (m.message == WM_KEYDOWN && m.wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000) && m.hwnd == g_hOutput) {
            SendMessage(g_hOutput, EM_SETSEL, 0, -1);
            continue;
        }
        if (!IsDialogMessage(h, &m)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
    }
    return (int)m.wParam;
}