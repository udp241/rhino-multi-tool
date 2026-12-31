#define _WIN32_WINNT 0x0600
#define WINVER 0x0600

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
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
#pragma comment(lib, "winmm.lib")

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

#define APP_WIDTH       1160
#define APP_HEIGHT      740
#define MIN_WIDTH       760
#define MIN_HEIGHT      520
#define SIDEBAR_WIDTH   216
#define SIDEBAR_THRESHOLD 960
#define NUM_TOOLS       6
#define MAX_OUTPUT      65000
#define MAX_PROBES      500
#define PING_HISTORY    100
#define SETTINGS_MAGIC  0x52484E4F
#define WINSTATE_MAGIC  0x5248574E

typedef struct {
    int nTheme, nPortTimeout, nPingTimeout, nScanDelay;
    BOOL bShowGraph, bShowHistory, bSoundOnComplete;
    BOOL bToolVisible[NUM_TOOLS];
} Settings;

Settings g_Settings = {3, 500, 1000, 15, TRUE, TRUE, FALSE, {TRUE,TRUE,TRUE,TRUE,TRUE,TRUE}};
BOOL g_bSettingsOpen = FALSE;
HWND g_hSettingsWnd = NULL;
typedef struct {
    int x, y, w, h;
    BOOL maximized;
    BOOL valid;
} WinState;

WinState g_WinState = {0};
int g_nDpi = 96;
static HICON g_hLogoIcon = NULL;
static RECT g_rcCtrlCard = {0};
static RECT g_rcOutCard = {0};
BOOL g_bSidebarVisible = TRUE;
int g_nWinWidth = APP_WIDTH, g_nWinHeight = APP_HEIGHT;

static int S(int px) {
    return MulDiv(px, g_nDpi, 96);
}

static int QueryDpi(HWND h) {
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32) {
        if (h) {
            typedef UINT (WINAPI *fnGetDpiForWindow)(HWND);
            fnGetDpiForWindow p = (fnGetDpiForWindow)GetProcAddress(u32, "GetDpiForWindow");
            if (p) {
                UINT d = p(h);
                if (d >= 72) return (int)d;
            }
        }
        typedef UINT (WINAPI *fnGetDpiForSystem)(void);
        fnGetDpiForSystem ps = (fnGetDpiForSystem)GetProcAddress(u32, "GetDpiForSystem");
        if (ps) {
            UINT d = ps();
            if (d >= 72) return (int)d;
        }
    }
    HDC dc = GetDC(h);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(h, dc);
    return dpi >= 72 ? dpi : 96;
}

typedef struct { COLORREF accent, accentLt, accentGlow, header, header2, btnSel, btnAct, progFg, progGlow, graphLine, liveBg, titleBar; } Theme;
Theme g_Themes[] = {
    {RGB(150,28,42), RGB(210,55,75), RGB(255,85,105), RGB(70,10,20), RGB(40,6,12), RGB(105,25,40), RGB(28,75,42), RGB(155,38,58), RGB(215,58,78), RGB(195,55,75), RGB(28,8,15), RGB(60,12,20)},
    {RGB(28,80,150), RGB(55,120,210), RGB(85,150,255), RGB(10,30,70), RGB(6,18,40), RGB(25,60,105), RGB(28,75,42), RGB(38,90,155), RGB(58,120,215), RGB(55,120,195), RGB(8,15,28), RGB(12,25,55)},
    {RGB(28,130,60), RGB(55,180,85), RGB(85,220,115), RGB(10,50,20), RGB(6,30,12), RGB(25,90,45), RGB(28,75,42), RGB(38,130,68), RGB(58,180,98), RGB(55,160,85), RGB(8,22,12), RGB(12,45,20)},
    {RGB(138,43,226), RGB(168,85,247), RGB(192,132,252), RGB(48,20,76), RGB(26,12,44), RGB(107,33,168), RGB(28,75,42), RGB(138,43,226), RGB(168,85,247), RGB(168,85,247), RGB(24,16,38), RGB(42,20,66)},
    {RGB(180,80,20), RGB(220,120,40), RGB(255,160,70), RGB(70,30,8), RGB(45,18,4), RGB(130,60,20), RGB(28,75,42), RGB(180,90,30), RGB(220,130,50), RGB(200,100,40), RGB(25,12,6), RGB(60,25,10)},
    {RGB(20,130,150), RGB(40,180,200), RGB(70,220,240), RGB(8,50,60), RGB(4,30,38), RGB(18,100,115), RGB(28,75,42), RGB(30,140,160), RGB(50,190,210), RGB(40,170,190), RGB(6,20,24), RGB(10,45,55)}
};

#define C_BG            RGB(13,9,20)
#define C_PANEL         RGB(22,16,32)
#define C_INPUT         RGB(28,21,42)
#define C_OUTPUT        RGB(11,8,17)
#define C_BTN_RUN       RGB(26,122,56)
#define C_BTN_RUN_LT    RGB(38,152,74)
#define C_BTN_STOP      RGB(150,32,42)
#define C_BTN_NORM      RGB(36,27,54)
#define C_TEXT          RGB(240,236,248)
#define C_TEXT_DIM      RGB(148,138,174)
#define C_TEXT_LIVE     RGB(252,206,72)
#define C_TEXT_RUN      RGB(92,244,138)
#define C_TEXT_CYAN     RGB(192,132,252)
#define C_TEXT_OK       RGB(72,232,118)
#define C_PROG_BG       RGB(26,20,38)
#define C_STAT_BG       RGB(22,16,32)
#define C_STAT_BD       RGB(52,38,76)
#define C_GRAPH_BG      RGB(17,12,26)
#define C_GRAPH_GRID    RGB(42,31,62)
#define C_QUAL_LOW      RGB(246,90,98)
#define C_QUAL_MED      RGB(248,198,66)
#define C_QUAL_HIGH     RGB(72,232,118)
#define C_HIDDEN_BG     RGB(26,19,38)
#define C_HIDDEN_TEXT   RGB(148,138,174)
#define C_SETTINGS_BG   RGB(18,13,28)
#define C_SCROLLBAR    RGB(35,20,28)

#define T g_Themes[g_Settings.nTheme]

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
#define ID_TIMER_GLOW   3002

#define GLOW_CYCLE_MS   1800
#define GLOW_TICK_MS    50

typedef struct {
    volatile BOOL bRunning, bStop;
    HANDLE hThread;
    CRITICAL_SECTION cs;
    char szOutput[MAX_OUTPUT];
    int nOutLen;
    char szLive[256], szTarget[128], szResolvedIP[64];
    int nProgress, nCurPort, nOpenPorts, nScanned, nTotal, nPingSeq, nPingOK, nRunState;
    double dProgress;
    double dLastPing, dMinPing, dMaxPing, dAvgPing, dJitter, dSpeed, dUpstreamAvg;
    DWORD dwStart, dwElapsed;
    int nUpstreamOK, nUpstreamTotal;
} ToolState;

HWND g_hWnd, g_hToolBtns[NUM_TOOLS], g_hInputHost, g_hInputPort, g_hInputPort2;
HWND g_hFocusedEdit = NULL;
HWND g_hLblHost, g_hLblPort, g_hLblPort2;
HWND g_hBtnRun, g_hBtnStop, g_hBtnClear, g_hBtnExport, g_hBtnPreset, g_hBtnSettings;
HWND g_hOutput, g_hProgress, g_hLive, g_hStats, g_hActivity, g_hGraph, g_hSysInfo, g_hQuality, g_hJitter, g_hHistory, g_hStatusBar;
HFONT g_fUI, g_fMono, g_fTool, g_fSmall, g_fBig, g_fStats, g_fLarge, g_fTiny;
HBRUSH g_brBg, g_brPanel, g_brInput, g_brOutput, g_brStat, g_brScroll;

int g_nTool = 0;
ToolState g_Tools[NUM_TOOLS];
double g_dPingHist[PING_HISTORY] = {0};
int g_nPingIdx = 0;
char g_szLocalIP[64] = "???", g_szHostname[128] = "???", g_szGateway[64] = "???", g_szDNS[64] = "???";
BOOL g_bSysInfoRevealed = FALSE;

typedef struct { char target[64], tool[16], result[32], time[20]; } HistoryEntry;
HistoryEntry g_History[10];
int g_nHistoryCount = 0;

const char* g_szTools[] = {"Port Scan", "TCP Ping", "ICMP Ping", "DNS", "ISP / Geo", "Upstream"};
const char* g_szThemes[] = {"Red", "Blue", "Green", "Purple", "Orange", "Cyan"};

typedef struct { const char* name; int start, end; } PortPreset;
PortPreset g_Presets[] = {{"Common",1,1024}, {"Web",80,8443}, {"DB",3306,5432}, {"Full",1,65535}, {"Top100",1,100}, {"SSH",20,22}};


void UpdateUI(int t);
static char* FetchAPI(HINTERNET hNet, const char* url, DWORD maxSize);
static void  GetHolderName(HINTERNET hNet, int asn, char* name, int nameSz);
static void  JsonStr(const char* start, const char* end, const char* key, char* out, int sz);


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

#define GLOW_MAX_WINDOWS 4
typedef struct {
    HWND hwnd;
    DWORD lastColorref;
} GlowReg;

static GlowReg g_Glow[GLOW_MAX_WINDOWS];
static int g_nGlow = 0;
static COLORREF g_glowDim    = RGB(0, 0, 0);
static COLORREF g_glowBright = RGB(0, 0, 0);
static COLORREF g_glowCurrent = RGB(0, 0, 0);
static BOOL g_bGlowWin11 = FALSE;

static BOOL DetectWin11(void) {
    /* RtlGetVersion takes RTL_OSVERSIONINFOW*, same layout as OSVERSIONINFOW, so void* avoids winternl.h */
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

static void ComputeGlowEndpoints(void) {
    COLORREF a = T.accent;
    BYTE ar = GetRValue(a), ag = GetGValue(a), ab = GetBValue(a);
    g_glowDim    = RGB(ar / 2, ag / 2, ab / 2);
    g_glowBright = RGB(ar + (255 - ar) / 2,
                       ag + (255 - ag) / 2,
                       ab + (255 - ab) / 2);
    for (int i = 0; i < g_nGlow; i++) g_Glow[i].lastColorref = 0xFFFFFFFF;
}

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

static void GlowTick(void) {
    COLORREF lit = GlowLerp(g_glowDim, g_glowBright, GlowSine01());
    g_glowCurrent = lit;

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

#define TC_DEFAULT  RGB(248, 244, 252)
#define TC_DIM      RGB(140, 140, 150)
#define TC_CYAN     RGB(100, 220, 240)
#define TC_YELLOW   RGB(255, 215,  75)
#define TC_GREEN    RGB( 95, 255, 125)
#define TC_RED      RGB(255, 100, 100)
#define TC_BLUE     RGB(100, 170, 255)
#define TC_MAGENTA  RGB(200, 140, 255)
#define TC_ORANGE   RGB(255, 175, 100)

/* split "\x01" and the letter so \x01C isn't parsed as one hex char */
#define CC "\x01" "C"
#define CY "\x01" "Y"
#define CG "\x01" "G"
#define CR "\x01" "R"
#define CB "\x01" "B"
#define CM "\x01" "M"
#define CO "\x01" "O"
#define CD "\x01" "D"
#define CW "\x01" "W"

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

static int ColorIdxForEsc(char c) {
    switch (c) {
        case 'W': return 1;
        case 'D': return 2;
        case 'C': return 3;
        case 'Y': return 4;
        case 'G': return 5;
        case 'R': return 6;
        case 'B': return 7;
        case 'M': return 8;
        case 'O': return 9;
        default:  return 1;
    }
}

static void WriteColoredChunk(const char* src, int len, COLORREF color) {
    (void)src; (void)len; (void)color;
}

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

static void RenderColored(const char* s) {
    if (!s || !*s || !g_hOutput) return;

    size_t srcLen = strlen(s);
    size_t cap = 1024 + srcLen * 8;
    char* rtf = (char*)malloc(cap);
    if (!rtf) return;

    int n = snprintf(rtf, cap,
        "{\\rtf1\\ansi\\ansicpg1252\\deff0"
        "{\\fonttbl{\\f0\\fmodern\\fcharset0 Consolas;}}"
        "{\\colortbl;"
        "\\red248\\green244\\blue252;"
        "\\red140\\green140\\blue150;"
        "\\red100\\green220\\blue240;"
        "\\red255\\green215\\blue75;"
        "\\red95\\green255\\blue125;"
        "\\red255\\green100\\blue100;"
        "\\red100\\green170\\blue255;"
        "\\red200\\green140\\blue255;"
        "\\red255\\green175\\blue100;"
        "}"
        "\\f0\\fs20\\cf1 ");

    int cur = 1;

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

        if (b == 0x01 && i + 1 < srcLen) {
            int idx = ColorIdxForEsc(s[i + 1]);
            if (idx != cur) {
                char sw[16];
                int sl = snprintf(sw, sizeof(sw), "\\cf%d ", idx);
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
            i++;
            continue;
        }

        if (b == '\r') continue;
        if (b == '\n') { PUTS("\\par\n"); continue; }

        if (b == '\\' || b == '{' || b == '}') { PUTC('\\'); PUTC((char)b); continue; }

        if (b >= 0x20 && b < 0x80) { PUTC((char)b); continue; }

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

    if ((size_t)(n + 4) >= cap) {
        cap = (size_t)(n + 4) + 8;
        char* t = (char*)realloc(rtf, cap);
        if (!t) { free(rtf); return; }
        rtf = t;
    }
    rtf[n++] = '}';
    rtf[n]   = 0;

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



// returns TRUE if the oldest lines had to go to make room
static BOOL AddOutput(int t, const char* s) {
    ToolState* ts = &g_Tools[t];
    int n = strlen(s), cut = 0;
    EnterCriticalSection(&ts->cs);
    if (ts->nOutLen + n >= MAX_OUTPUT - 1 && ts->nOutLen > MAX_OUTPUT / 4) {
        char* line = strchr(ts->szOutput + MAX_OUTPUT / 4, '\n');
        cut = line ? line + 1 - ts->szOutput : ts->nOutLen;
        ts->nOutLen -= cut;
        memmove(ts->szOutput, ts->szOutput + cut, ts->nOutLen + 1);
    }
    if (ts->nOutLen + n < MAX_OUTPUT - 1) {
        strcpy(ts->szOutput + ts->nOutLen, s);
        ts->nOutLen += n;
    }
    LeaveCriticalSection(&ts->cs);
    return cut > 0;
}

void Tool_Append(int t, const char* s) {
    BOOL trimmed = AddOutput(t, s);
    if (t != g_nTool) return;
    if (trimmed) {
        UpdateUI(t);
    } else {
        RenderColored(s);
        SendMessage(g_hOutput, WM_VSCROLL, SB_BOTTOM, 0);
    }
}

void Tool_AppendQuiet(int t, const char* s) {
    AddOutput(t, s);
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
    for (int i = 0; i < NUM_TOOLS; i++) {
        if (!g_Tools[i].bRunning && g_Tools[i].nRunState == 1) {
            g_Tools[i].nRunState = g_Tools[i].bStop ? 3 : 2;
            if (g_Tools[i].dwStart) g_Tools[i].dwElapsed = GetTickCount() - g_Tools[i].dwStart;
        }
    }
    EnableWindow(g_hBtnRun, !g_Tools[g_nTool].bRunning);
    EnableWindow(g_hBtnStop, g_Tools[g_nTool].bRunning);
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
    if (g_hStatusBar) InvalidateRect(g_hStatusBar, NULL, FALSE);
}

static void ShowWatermarkIfEmpty(int t) {
    if (g_Tools[t].nOutLen > 0) return;
    if (g_Tools[t].bRunning) return;
    if (!g_hOutput) return;

    SetWindowText(g_hOutput, "");

    char buf[256];
    snprintf(buf, sizeof(buf), "\r\n  %s: enter a target above and press Run.", g_szTools[t]);

    SendMessage(g_hOutput, EM_SETSEL, 0, 0);

    PARAFORMAT pf = {0};
    pf.cbSize = sizeof(pf);
    pf.dwMask = PFM_ALIGNMENT;
    pf.wAlignment = PFA_LEFT;
    SendMessage(g_hOutput, EM_SETPARAFORMAT, 0, (LPARAM)&pf);

    CHARFORMAT cf = {0};
    cf.cbSize = sizeof(CHARFORMAT);
    cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
    cf.crTextColor = C_TEXT_DIM;
    cf.yHeight = 200;
    strcpy(cf.szFaceName, "Consolas");
    SendMessage(g_hOutput, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

    SendMessage(g_hOutput, EM_REPLACESEL, FALSE, (LPARAM)buf);
    SendMessage(g_hOutput, EM_SETSEL, 0, 0);
}

void UpdateUI(int t) {
    SetWindowText(g_hOutput, "");
    if (g_Tools[t].nOutLen > 0) {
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
    if (c[0] == '[') {
        char* close = strchr(c, ']');
        if (close) { *close = 0; memmove(c, c + 1, strlen(c + 1) + 1); }
    } else {
        s = strchr(c, ':');
        if (s && !strchr(s + 1, ':')) *s = 0;
    }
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
    fd_set ws, es;
    FD_ZERO(&ws); FD_ZERO(&es);
    FD_SET(s, &ws); FD_SET(s, &es);
    struct timeval tv = {timeout / 1000, (timeout % 1000) * 1000};
    double result = -1;
    if (select(0, NULL, &ws, &es, &tv) > 0 && FD_ISSET(s, &ws) && !FD_ISSET(s, &es)) {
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
        if (g_WinState.valid) {
            DWORD wmagic = WINSTATE_MAGIC;
            fwrite(&wmagic, sizeof(DWORD), 1, f);
            fwrite(&g_WinState, sizeof(WinState), 1, f);
        }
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
                    tmp.nScanDelay >= 0 && tmp.nScanDelay <= 200) {
                    g_Settings = tmp;
                }
            }
            DWORD wmagic = 0;
            WinState ws;
            if (fread(&wmagic, sizeof(DWORD), 1, f) == 1 && wmagic == WINSTATE_MAGIC &&
                fread(&ws, sizeof(WinState), 1, f) == 1 && ws.valid &&
                ws.w >= 400 && ws.h >= 300 && ws.w <= 8192 && ws.h <= 8192) {
                g_WinState = ws;
            }
        }
        fclose(f);
    }
}

static void SaveWinState(HWND h) {
    WINDOWPLACEMENT wp = {sizeof(wp)};
    if (!GetWindowPlacement(h, &wp)) return;
    RECT r = wp.rcNormalPosition;
    if (r.right - r.left >= 400 && r.bottom - r.top >= 300) {
        g_WinState.x = r.left;
        g_WinState.y = r.top;
        g_WinState.w = r.right - r.left;
        g_WinState.h = r.bottom - r.top;
        g_WinState.maximized = (wp.showCmd == SW_SHOWMAXIMIZED);
        g_WinState.valid = TRUE;
    }
}

static void CalcInitialWindowRect(RECT* out, BOOL* outMax) {
    POINT pt = {0, 0};
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)};
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfo(mon, &mi)) work = mi.rcWork;

    *outMax = FALSE;
    if (g_WinState.valid) {
        RECT saved = {g_WinState.x, g_WinState.y, g_WinState.x + g_WinState.w, g_WinState.y + g_WinState.h};
        HMONITOR sm = MonitorFromRect(&saved, MONITOR_DEFAULTTONULL);
        if (sm && GetMonitorInfo(sm, &mi)) {
            RECT sw = mi.rcWork;
            int maxW = sw.right - sw.left;
            int maxH = sw.bottom - sw.top;
            int w = min(max(g_WinState.w, S(MIN_WIDTH)), maxW);
            int h = min(max(g_WinState.h, S(MIN_HEIGHT)), maxH);
            int x = max(sw.left, min(g_WinState.x, sw.right - w));
            int y = max(sw.top, min(g_WinState.y, sw.bottom - h));
            out->left = x; out->top = y; out->right = x + w; out->bottom = y + h;
            *outMax = g_WinState.maximized;
            return;
        }
    }

    int workW = work.right - work.left;
    int workH = work.bottom - work.top;
    int w = workW * 70 / 100;
    int h = workH * 70 / 100;
    if (w < S(1000)) w = S(1000);
    if (w > S(1240)) w = S(1240);
    if (h < S(640)) h = S(640);
    if (h > S(800)) h = S(800);
    if (w > workW - S(32)) w = max(workW - S(32), min(workW, S(MIN_WIDTH)));
    if (h > workH - S(32)) h = max(workH - S(32), min(workH, S(MIN_HEIGHT)));
    if (w > workW) w = workW;
    if (h > workH) h = workH;
    int x = work.left + (workW - w) / 2;
    int y = work.top + (workH - h) / 2;
    out->left = x; out->top = y; out->right = x + w; out->bottom = y + h;
}


static BOOL GraphHasData(void) {
    for (int i = 0; i < PING_HISTORY; i++) if (g_dPingHist[i] > 0.0) return TRUE;
    return FALSE;
}

static BOOL AnyToolRunning(void) {
    for (int i = 0; i < NUM_TOOLS; i++) if (g_Tools[i].bRunning) return TRUE;
    return FALSE;
}

void LayoutControls(int w, int h) {
    if (w < S(400) || h < S(300)) return;
    g_nWinWidth = w;
    g_nWinHeight = h;
    g_bSidebarVisible = (w >= S(SIDEBAR_THRESHOLD));
    BOOL showRight = g_bSidebarVisible;
    int pad = S(16);
    int gap = S(8);
    int rw = showRight ? S(248) : 0;
    int lw = w - pad * 2 - (showRight ? (rw + gap) : 0);

    int hdrY = S(12), hdrH = S(40);
    int tabY = hdrY + hdrH + gap, tabH = S(32);

    int nVis = 0;
    for (int i = 0; i < NUM_TOOLS; i++) if (g_Settings.bToolVisible[i]) nVis++;
    if (nVis == 0) nVis = 1;
    int tabW = (w - pad * 2 - (nVis - 1) * gap) / nVis;
    int tx = pad;
    for (int i = 0; i < NUM_TOOLS; i++) {
        if (g_Settings.bToolVisible[i]) {
            ShowWindow(g_hToolBtns[i], SW_SHOW);
            MoveWindow(g_hToolBtns[i], tx, tabY, tabW, tabH, TRUE);
            tx += tabW + gap;
        } else {
            ShowWindow(g_hToolBtns[i], SW_HIDE);
        }
    }

    int ctrlY = tabY + tabH + gap;
    int ctrlPad = S(12);
    int row1Y = ctrlY + ctrlPad;
    int row2Y = row1Y + S(18) + S(4);
    int inH = S(30);
    int btnH = S(32);
    int btnRowY = row2Y + inH + gap;
    int liveH = S(28);
    int liveY = btnRowY + btnH + gap;
    int ctrlH = (liveY + liveH + ctrlPad) - ctrlY;
    g_rcCtrlCard.left = pad; g_rcCtrlCard.top = ctrlY;
    g_rcCtrlCard.right = pad + lw; g_rcCtrlCard.bottom = ctrlY + ctrlH;

    int ix = pad + ctrlPad;
    int iw = lw - ctrlPad * 2;
    int p1w = (g_nTool == 0 || g_nTool == 1) ? S(80) : 0;
    int p2w = (g_nTool == 0) ? S(80) : 0;
    int portBlock = (p1w ? p1w + gap : 0) + (p2w ? p2w + gap : 0);
    int hostW = iw - portBlock;
    if (hostW < S(140)) hostW = S(140);

    MoveWindow(g_hLblHost, ix, row1Y, hostW, S(18), TRUE);
    MoveWindow(g_hInputHost, ix, row2Y, hostW, inH, TRUE);
    int cx = ix + hostW + gap;
    if (p1w) {
        MoveWindow(g_hLblPort, cx, row1Y, p1w, S(18), TRUE);
        MoveWindow(g_hInputPort, cx, row2Y, p1w, inH, TRUE);
        cx += p1w + gap;
    }
    if (p2w) {
        MoveWindow(g_hLblPort2, cx, row1Y, p2w, S(18), TRUE);
        MoveWindow(g_hInputPort2, cx, row2Y, p2w, inH, TRUE);
    }

    int btnRunW = S(84), btnStopW = S(84), btnActW = S(86), btnSetW = S(92);
    int totalBtnW = btnRunW + btnStopW + btnActW * 3 + btnSetW + gap * 5;
    if (totalBtnW > iw) {
        double sc = (double)(iw - gap * 5) / (double)(btnRunW + btnStopW + btnActW * 3 + btnSetW);
        btnRunW = (int)(btnRunW * sc);
        btnStopW = (int)(btnStopW * sc);
        btnActW = (int)(btnActW * sc);
        btnSetW = (int)(btnSetW * sc);
    }
    int bx = ix;
    MoveWindow(g_hBtnRun, bx, btnRowY, btnRunW, btnH, TRUE); bx += btnRunW + gap;
    MoveWindow(g_hBtnStop, bx, btnRowY, btnStopW, btnH, TRUE); bx += btnStopW + gap;
    MoveWindow(g_hBtnClear, bx, btnRowY, btnActW, btnH, TRUE); bx += btnActW + gap;
    MoveWindow(g_hBtnExport, bx, btnRowY, btnActW, btnH, TRUE); bx += btnActW + gap;
    MoveWindow(g_hBtnPreset, bx, btnRowY, btnActW, btnH, TRUE); bx += btnActW + gap;
    MoveWindow(g_hBtnSettings, bx, btnRowY, btnSetW, btnH, TRUE);

    int progW = S(160);
    if (progW > iw / 3) progW = iw / 3;
    int liveW = iw - progW - gap;
    if (liveW < S(120)) liveW = S(120);
    MoveWindow(g_hLive, ix, liveY, liveW, liveH, TRUE);
    MoveWindow(g_hProgress, ix + liveW + gap, liveY, progW, liveH, TRUE);

    int outY = ctrlY + ctrlH + gap;
    int statusH = S(28);
    int bottomY = h - pad - statusH - gap;
    if (g_hStatusBar) MoveWindow(g_hStatusBar, pad, h - pad - statusH, w - pad * 2, statusH, TRUE);
    int outH = bottomY - outY;
    if (outH < S(100)) outH = S(100);
    g_rcOutCard.left = pad; g_rcOutCard.top = outY;
    g_rcOutCard.right = pad + lw; g_rcOutCard.bottom = outY + outH;
    MoveWindow(g_hOutput, pad + S(6), outY + S(6), lw - S(12), outH - S(12), TRUE);

    HWND rPanels[] = { g_hStats, g_hActivity, g_hGraph, g_hQuality, g_hJitter, g_hSysInfo, g_hHistory };
    for (int i = 0; i < 7; i++) ShowWindow(rPanels[i], showRight ? SW_SHOW : SW_HIDE);
    if (!showRight) return;

    int rx = pad + lw + gap;
    int ry = ctrlY;
    int avail = bottomY - ry;
    int colH = S(32);

    BOOL actOpen = AnyToolRunning();
    BOOL graphOpen = g_Settings.bShowGraph && GraphHasData();
    BOOL pingActive = (g_nTool == 1 || g_nTool == 2) && g_Tools[g_nTool].nPingSeq > 0;
    BOOL sysOpen = g_bSysInfoRevealed;
    BOOL histOpen = g_Settings.bShowHistory && g_nHistoryCount > 0;

    int statsH = S(132);
    int actH = actOpen ? S(76) : colH;
    int graphH = g_Settings.bShowGraph ? (graphOpen ? S(112) : colH) : 0;
    int qjH = pingActive ? S(76) : colH;
    int sysH = sysOpen ? S(92) : colH;
    int histH = g_Settings.bShowHistory ? (histOpen ? S(96) : colH) : 0;

    int visibleGaps = 3 + (g_Settings.bShowGraph ? 1 : 0) + (g_Settings.bShowHistory ? 1 : 0);
    int totalH = statsH + actH + graphH + qjH + sysH + histH + visibleGaps * gap;
    int extra = avail - totalH;
    if (extra > 0) {
        if (histOpen) histH += extra;
        else if (graphOpen) graphH += extra;
        else statsH += extra;
    }

    int cy = ry;
    MoveWindow(g_hStats, rx, cy, rw, statsH, TRUE); cy += statsH + gap;
    MoveWindow(g_hActivity, rx, cy, rw, actH, TRUE); cy += actH + gap;
    if (g_Settings.bShowGraph) {
        ShowWindow(g_hGraph, SW_SHOW);
        MoveWindow(g_hGraph, rx, cy, rw, graphH, TRUE); cy += graphH + gap;
    } else {
        ShowWindow(g_hGraph, SW_HIDE);
    }
    int hw = (rw - gap) / 2;
    MoveWindow(g_hQuality, rx, cy, hw, qjH, TRUE);
    MoveWindow(g_hJitter, rx + hw + gap, cy, rw - hw - gap, qjH, TRUE); cy += qjH + gap;
    MoveWindow(g_hSysInfo, rx, cy, rw, sysH, TRUE); cy += sysH + gap;
    if (g_Settings.bShowHistory) {
        ShowWindow(g_hHistory, SW_SHOW);
        MoveWindow(g_hHistory, rx, cy, rw, histH, TRUE);
    } else {
        ShowWindow(g_hHistory, SW_HIDE);
    }
}


static double Now(void) {
    LARGE_INTEGER freq, t;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / freq.QuadPart;
}

static SOCKET StartConnect(const char* ip, int port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    u_long mode = 1;
    ioctlsocket(s, FIONBIO, &mode);
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = inet_addr(ip);
    sa.sin_port = htons(port);
    if (connect(s, (struct sockaddr*)&sa, sizeof(sa)) == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

static BOOL Connected(SOCKET s) {
    int err = 0, len = sizeof(err);
    return getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &len) == 0 && err == 0;
}

typedef struct {
    int tool;
    ToolState* ts;
    const char* ip;
    int p2, timeout;
    volatile LONG nextPort;
    volatile LONG scanned;
    volatile LONG openCount;
    volatile LONG curPort;
    CRITICAL_SECTION cs;
} ScanPoolCtx;

static DWORD WINAPI PortScanWorker(LPVOID lp) {
    ScanPoolCtx* ctx = (ScanPoolCtx*)lp;
    struct { SOCKET s; int port; double deadline; } probes[32];
    char buf[512];
    int n = 0;

    while (n || (!ctx->ts->bStop && ctx->nextPort <= ctx->p2)) {
        if (ctx->ts->bStop && !IsWindowVisible(g_hWnd)) break;
        int launched = 0;
        while (!ctx->ts->bStop && n < 32 && launched < 8) {
            LONG p = InterlockedIncrement(&ctx->nextPort);
            if (p > ctx->p2) break;
            InterlockedExchange(&ctx->curPort, p);
            SOCKET s = StartConnect(ctx->ip, (int)p);
            if (s != INVALID_SOCKET) {
                probes[n].s = s;
                probes[n].port = (int)p;
                probes[n++].deadline = Now() + ctx->timeout;
            } else {
                InterlockedIncrement(&ctx->scanned);
            }
            launched++;
        }
        if (n == 0) break;

        fd_set ws, es;
        FD_ZERO(&ws); FD_ZERO(&es);
        for (int i = 0; i < n; i++) {
            FD_SET(probes[i].s, &ws);
            FD_SET(probes[i].s, &es);
        }
        struct timeval tv = {0, (n < 32 && !ctx->ts->bStop && ctx->nextPort < ctx->p2) ? 0 : 10000};
        int r = select(0, NULL, &ws, &es, &tv);
        double now = Now();
        for (int i = n - 1; i >= 0; i--) {
            int isW = (r > 0) && FD_ISSET(probes[i].s, &ws);
            int isE = (r > 0) && FD_ISSET(probes[i].s, &es);
            if (!isW && !isE && now < probes[i].deadline && !ctx->ts->bStop) continue;
            if (!ctx->ts->bStop && isW && !isE && Connected(probes[i].s)) {
                const char* svc = SvcName(probes[i].port);
                InterlockedIncrement(&ctx->openCount);
                if (svc[0])
                    snprintf(buf, sizeof(buf), "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW " (" CM "%s" CW ")\r\n", ctx->ip, probes[i].port, svc);
                else
                    snprintf(buf, sizeof(buf), "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW "\r\n", ctx->ip, probes[i].port);
                EnterCriticalSection(&ctx->cs);
                Tool_Append(ctx->tool, buf);
                LeaveCriticalSection(&ctx->cs);
            }
            closesocket(probes[i].s);
            InterlockedIncrement(&ctx->scanned);
            probes[i] = probes[--n];
        }
    }
    for (int i = 0; i < n; i++) closesocket(probes[i].s);
    return 0;
}

DWORD WINAPI PortScanThread(LPVOID lp) {
    int t = (int)(INT_PTR)lp;
    ToolState* ts = &g_Tools[t];
    char hbuf[256], ip[64], buf[512];
    int p1, p2, scanned = 0, open = 0;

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
    strncpy(ts->szResolvedIP, ip, sizeof(ts->szResolvedIP) - 1);

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                     Rhino's Port Scanner                     " CC "*\r\n"
        CC "  ****************************************************************\r\n\r\n");
    sprintf(buf, "  Target: " CY "%s" CW "\r\n", h); Tool_Append(t, buf);
    sprintf(buf, "  IP: " CY "%s" CW " | Ports: " CY "%d-%d" CW " | Timeout: " CB "%dms" CW " | Rate: " CB "%dms" CW "\r\n\r\n",
            ip, p1, p2, g_Settings.nPortTimeout, g_Settings.nScanDelay);
    Tool_Append(t, buf);

    ts->nTotal = p2 - p1 + 1;
    ts->nScanned = 0; ts->nOpenPorts = 0;
    ts->dwStart = GetTickCount();

    int delay = g_Settings.nScanDelay;
    BOOL closing = FALSE;
    timeBeginPeriod(1);

    if (delay == 0) {
        int nWorkers = (ts->nTotal + 31) / 32;
        if (nWorkers < 1) nWorkers = 1;
        if (nWorkers > 16) nWorkers = 16;

        ScanPoolCtx ctx = {0};
        ctx.tool = t;
        ctx.ts = ts;
        ctx.ip = ip;
        ctx.p2 = p2;
        ctx.timeout = g_Settings.nPortTimeout;
        ctx.nextPort = p1 - 1;
        ctx.curPort = p1;
        InitializeCriticalSection(&ctx.cs);

        HANDLE workers[16];
        int started = 0;
        for (int i = 0; i < nWorkers; i++) {
            HANDLE w = CreateThread(NULL, 0, PortScanWorker, &ctx, 0, NULL);
            if (w) workers[started++] = w;
        }
        if (started == 0) PortScanWorker(&ctx);

        while (started > 0) {
            DWORD wr = WaitForMultipleObjects(started, workers, TRUE, 50);
            scanned = (int)ctx.scanned;
            open = (int)ctx.openCount;
            ts->nScanned = scanned;
            ts->nOpenPorts = open;
            ts->nCurPort = (int)ctx.curPort;
            DWORD el = GetTickCount() - ts->dwStart;
            ts->dSpeed = el > 0 ? (double)scanned * 1000.0 / el : 0;
            ts->nProgress = (scanned * 100) / ts->nTotal;
            ts->dProgress = (double)scanned / (double)ts->nTotal;
            if (!ts->bStop) {
                sprintf(buf, "[Scan] -> Trying %s | %d  (%d/%d, %d open)", ip, ts->nCurPort, scanned, ts->nTotal, open);
                Tool_Live(t, buf);
            }
            if (wr == WAIT_OBJECT_0 || wr == WAIT_FAILED) break;
        }
        for (int i = 0; i < started; i++) CloseHandle(workers[i]);
        scanned = (int)ctx.scanned;
        open = (int)ctx.openCount;
        ts->nScanned = scanned;
        ts->nOpenPorts = open;
        DeleteCriticalSection(&ctx.cs);
        if (ts->bStop && !IsWindowVisible(g_hWnd)) closing = TRUE;
    } else {
        struct { SOCKET s; int port; double deadline; } probes[MAX_PROBES];
        int n = 0, port = p1;
        double now = Now(), next = now;

        while (n || (port <= p2 && !ts->bStop)) {
            if (ts->bStop && !IsWindowVisible(g_hWnd)) { closing = TRUE; break; }

            int wait = 10;
            while (port <= p2 && !ts->bStop && n < MAX_PROBES && now >= next) {
                SOCKET s = StartConnect(ip, port);
                if (s != INVALID_SOCKET) {
                    probes[n].s = s;
                    probes[n].port = port;
                    probes[n++].deadline = Now() + g_Settings.nPortTimeout;
                } else scanned++;
                ts->nCurPort = port++;
                next += delay;
                if (next < now - delay) next = now + delay;
            }
            if (port <= p2 && !ts->bStop && n < MAX_PROBES) {
                int left = (int)ceil(next - Now());
                wait = min(wait, max(left, 0));
            }
            if (n > 0) {
                int chunks = (n + 63) / 64;
                int perWait = wait / chunks;
                if (perWait < 1 && wait > 0) perWait = 1;
                int anyReady = 0, i = 0;
                while (i < n) {
                    int end = i + 64;
                    if (end > n) end = n;
                    fd_set ws, es;
                    FD_ZERO(&ws); FD_ZERO(&es);
                    for (int j = i; j < end; j++) {
                        FD_SET(probes[j].s, &ws);
                        FD_SET(probes[j].s, &es);
                    }
                    struct timeval tv = {0, anyReady ? 0 : perWait * 1000};
                    int r = select(0, NULL, &ws, &es, &tv);
                    now = Now();
                    for (int j = end - 1; j >= i; j--) {
                        int isW = (r > 0) && FD_ISSET(probes[j].s, &ws);
                        int isE = (r > 0) && FD_ISSET(probes[j].s, &es);
                        if (!isW && !isE && now < probes[j].deadline) continue;
                        anyReady = 1;
                        if (isW && !isE && Connected(probes[j].s)) {
                            const char* svc = SvcName(probes[j].port);
                            open++;
                            if (svc[0])
                                snprintf(buf, sizeof(buf), "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW " (" CM "%s" CW ")\r\n", ip, probes[j].port, svc);
                            else
                                snprintf(buf, sizeof(buf), "  " CG "[+] Port open" CW " -> " CY "%s" CW " | " CG "%d" CW "\r\n", ip, probes[j].port);
                            Tool_Append(t, buf);
                        }
                        closesocket(probes[j].s);
                        scanned++;
                        n--;
                        probes[j] = probes[n];
                        if (end > n) end = n;
                    }
                    i = end;
                }
            } else if (wait > 0) {
                Sleep(wait);
            }
            now = Now();

            ts->nScanned = scanned;
            ts->nOpenPorts = open;
            if (port <= p2 && !ts->bStop) {
                DWORD el = GetTickCount() - ts->dwStart;
                ts->dSpeed = el > 0 ? (double)scanned * 1000.0 / el : 0;
                ts->nProgress = ((port - p1) * 100) / ts->nTotal;
                ts->dProgress = (double)(port - p1) / (double)ts->nTotal;
                sprintf(buf, "[Scan] -> Trying %s | %d  (%d/%d, %d open)", ip, ts->nCurPort, scanned, ts->nTotal, open);
            } else {
                ts->nProgress = (scanned * 100) / ts->nTotal;
                ts->dProgress = (double)scanned / (double)ts->nTotal;
                sprintf(buf, "Waiting... %d/%d scanned", scanned, ts->nTotal);
            }
            Tool_Live(t, buf);
        }
        for (int i = 0; i < n; i++) closesocket(probes[i].s);
    }

    timeEndPeriod(1);
    if (closing) return 0;

    DWORD tt = GetTickCount() - ts->dwStart;

    Tool_Append(t, "\r\n" CD "  ----------------------------------------" CW "\r\n");
    sprintf(buf, "  " CC "Scan Complete!" CW " " CY "%d" CW " scanned, " CG "%d" CW " open, " CO "%.2fs" CW "\r\n",
            scanned, open, tt / 1000.0);
    Tool_Append(t, buf);

    if (g_Settings.bSoundOnComplete) MessageBeep(MB_OK);
    sprintf(buf, "%d open", open);
    AddHistory(h, "SCAN", buf);
    Tool_Live(t, "Complete");
    Tool_Prog(t, 100);
    ts->bRunning = FALSE;
    UpdateAll();
    if (t == g_nTool) UpdateUI(t);
    return 0;
}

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
    strncpy(ts->szResolvedIP, ip, sizeof(ts->szResolvedIP) - 1);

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

        /* SO_RCVTIMEO/SO_SNDTIMEO don't affect connect() on Windows */
        u_long nbMode = 1;
        ioctlsocket(s, FIONBIO, &nbMode);

        struct sockaddr_in sa = {0};
        sa.sin_family = AF_INET;
        sa.sin_addr.s_addr = inet_addr(ip);
        sa.sin_port = htons(port);

        LARGE_INTEGER t1, t2;
        QueryPerformanceCounter(&t1);
        connect(s, (struct sockaddr*)&sa, sizeof(sa));

        fd_set writeSet, errSet;
        FD_ZERO(&writeSet); FD_ZERO(&errSet);
        FD_SET(s, &writeSet); FD_SET(s, &errSet);
        struct timeval tv;
        tv.tv_sec = g_Settings.nPingTimeout / 1000;
        tv.tv_usec = (g_Settings.nPingTimeout % 1000) * 1000;

        int selResult = select(0, NULL, &writeSet, &errSet, &tv);
        QueryPerformanceCounter(&t2);
        double ms = (double)(t2.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
        ts->dLastPing = ms;

        int r = -1;
        if (selResult > 0 && FD_ISSET(s, &writeSet) && !FD_ISSET(s, &errSet)) {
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
    strncpy(ts->szResolvedIP, ip, sizeof(ts->szResolvedIP) - 1);

    HANDLE hIcmp = IcmpCreateFile();
    if (hIcmp == INVALID_HANDLE_VALUE) {
        Tool_Append(t, CR "  [!] ICMP init failed" CW CD " - try running as Admin" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }

    Tool_Append(t,
        "\r\n"
        CC "  ****************************************************************\r\n"
        CC "  *" CW "                     Rhino's ICMP Ping Tool                    " CC "*\r\n"
        CC "  ****************************************************************\r\n"
        CD "    icmp v1.0 - Copyright (c) 2026 @rhino241" CW "\r\n\r\n");

    if (strcmp(h, ip) != 0)
        snprintf(buf, sizeof(buf), "  Pinging " CY "%s" CW " [" CY "%s" CW "] with " CY "32" CW " bytes of data:\r\n\r\n", h, ip);
    else
        snprintf(buf, sizeof(buf), "  Pinging " CY "%s" CW " with " CY "32" CW " bytes of data:\r\n\r\n", ip);
    Tool_Append(t, buf);

    char sd[32] = "RhinoPing";
    DWORD rsz = sizeof(ICMP_ECHO_REPLY) + 40;
    char* rb = (char*)malloc(rsz);
    if (!rb) {
        Tool_Append(t, CR "  [!] Out of memory" CW "\r\n");
        IcmpCloseHandle(hIcmp);
        ts->bRunning = FALSE; UpdateAll(); return 0;
    }
    IPAddr da = inet_addr(ip);

    ts->nPingSeq = 0; ts->nPingOK = 0;
    ts->dMinPing = 999999; ts->dMaxPing = 0; ts->dJitter = 0; ts->dAvgPing = 0;
    ts->dwStart = GetTickCount();
    DWORD total = 0, lastPing = 0;
    memset(g_dPingHist, 0, sizeof(g_dPingHist));

    while (!ts->bStop) {
        ts->nPingSeq++;
        DWORD ret = IcmpSendEcho(hIcmp, da, sd, 32, NULL, rb, rsz, g_Settings.nPingTimeout);

        if (ret > 0 && ((PICMP_ECHO_REPLY)rb)->Status == IP_SUCCESS) {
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
            char addr[INET_ADDRSTRLEN], prev[INET_ADDRSTRLEN];
            BOOL dup = FALSE;
            struct addrinfo* q;
            inet_ntop(AF_INET, &((struct sockaddr_in*)p->ai_addr)->sin_addr, addr, sizeof(addr));
            for (q = res; q != p; q = q->ai_next) {
                if (q->ai_family != AF_INET) continue;
                inet_ntop(AF_INET, &((struct sockaddr_in*)q->ai_addr)->sin_addr, prev, sizeof(prev));
                if (strcmp(prev, addr) == 0) { dup = TRUE; break; }
            }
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
                break;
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


/* ip-api.com is often sinkholed in hosts, so resolve it over DoH to 1.1.1.1 */

static int DohResolveA(const char* hostname, char* out, int outSize) {
    char url[512];
    snprintf(url, sizeof(url),
        "https://1.1.1.1/dns-query?name=%s&type=A", hostname);

    HINTERNET hNet = InternetOpen("RhinoMT-DoH/1.0",
        INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hNet) { return -1; }

    const char* hdrs = "Accept: application/dns-json\r\n";
    HINTERNET hUrl = InternetOpenUrl(hNet, url, hdrs, (DWORD)strlen(hdrs),
        INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD |
        INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
    if (!hUrl) { InternetCloseHandle(hNet); return -1; }

    char resp[4096] = {0};
    DWORD br = 0, tot = 0;
    while (InternetReadFile(hUrl, resp + tot, sizeof(resp) - tot - 1, &br) && br > 0 && tot < sizeof(resp) - 1)
        tot += br;
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    if (tot == 0) return -1;

    const char* p = strstr(resp, "\"Answer\"");
    if (!p) { return -1; }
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
            return 0;
        }
    }
    return -1;
}

/* SO_RCVTIMEO/SO_SNDTIMEO don't cover connect() on Windows */
static char* HttpGetViaIP(const char* ip, const char* host, const char* path, DWORD maxSize) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { return NULL; }

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port   = htons(80);
    sa.sin_addr.s_addr = inet_addr(ip);

    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    connect(s, (struct sockaddr*)&sa, sizeof(sa));

    fd_set wr, ex;
    FD_ZERO(&wr); FD_SET(s, &wr);
    FD_ZERO(&ex); FD_SET(s, &ex);
    struct timeval tv = {5, 0};
    int sel = select(0, NULL, &wr, &ex, &tv);
    if (sel <= 0 || !FD_ISSET(s, &wr)) {
        closesocket(s); return NULL;
    }

    int optVal = 0; int optLen = sizeof(optVal);
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&optVal, &optLen) != 0 || optVal != 0) {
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
    if (tot == 0) { free(raw); return NULL; }

    char* body = strstr(raw, "\r\n\r\n");
    if (!body) { free(raw); return NULL; }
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
    GetWindowText(g_hInputHost, hbuf, 256);
    char* h = CleanHost(hbuf);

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
        Tool_Append(t, CR "  [!] DNS resolution failed" CW "\r\n");
        ts->bRunning = FALSE; UpdateAll();
        if (t == g_nTool) UpdateUI(t);
        return 0;
    }
    strncpy(ts->szResolvedIP, ip, sizeof(ts->szResolvedIP) - 1);

    if (strcmp(h, ip) != 0) {
        sprintf(buf, "  Resolved: " CY "%s" CW " -> " CY "%s" CW "\r\n\r\n", h, ip);
        Tool_Append(t, buf);
    } else {
        sprintf(buf, "  Target: " CY "%s" CW "\r\n\r\n", ip);
        Tool_Append(t, buf);
    }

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

    Tool_Live(t, "Fetching prefix...");
    ts->nProgress = 85;

    char v_prefix[64] = "";
    {
        HINTERNET hNet = InternetOpen("Rhino/12.2", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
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
    return 0;
}


static char* FetchAPI(HINTERNET hNet, const char* url, DWORD maxSize) {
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
    if (buf[0] != '{' && buf[0] != '[') { free(buf); return NULL; }
    return buf;
}

static void Sanitize(char* s) {
    char* r = s, *w = s;
    while (*r) {
        if (*r >= 32 && *r <= 126) *w++ = *r;
        r++;
    }
    *w = 0;
}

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

static void GetHolderName(HINTERNET hNet, int asn, char* name, int nameSz) {
    name[0] = 0;
    char url[256];
    snprintf(url, sizeof(url), "https://stat.ripe.net/data/as-overview/data.json?resource=AS%d", asn);
    char* json = FetchAPI(hNet, url, 16384);
    if (!json) return;

    char* data = strstr(json, "\"data\"");
    if (data) {
        char* block = strchr(data, '{');
        if (block) {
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

static int PrefixSize24(const char* prefix) {
    const char* slash = strchr(prefix, '/');
    if (!slash) return 0;
    int mask = atoi(slash + 1);
    if (mask <= 0 || mask > 24) return 0;
    return 1 << (24 - mask);
}

/* AS6939 (HE) is IPv6-only tier 1, excluded for IPv4 */
static const int g_Tier1[] = {
    174,
    701,
    1299,
    2914,
    3257,
    3320,
    3356,
    3491,
    5511,
    6453,
    6461,
    6762,
    6830,
    7018,
    12956,
    0
};

static int IsTier1(int asn) {
    for (int i = 0; g_Tier1[i]; i++)
        if (g_Tier1[i] == asn) return 1;
    return 0;
}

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
            int hasTier1 = 0;
            for (int i = 0; i < pathLen; i++) {
                if (IsTier1(path[i])) { hasTier1 = 1; break; }
            }

            if (hasTier1) {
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

typedef struct {
    HINTERNET hNet;
    ToolState* ts;
    int* asns;
    char (*names)[80];
    int count;
    volatile LONG nextIdx;
    volatile LONG doneCount;
} AsnResolveCtx;

static DWORD WINAPI AsnResolveWorker(LPVOID lp) {
    AsnResolveCtx* ctx = (AsnResolveCtx*)lp;
    while (!ctx->ts->bStop) {
        LONG i = InterlockedIncrement(&ctx->nextIdx) - 1;
        if (i >= ctx->count) break;
        GetHolderName(ctx->hNet, ctx->asns[i], ctx->names[i], 70);
        if (!ctx->names[i][0]) strcpy(ctx->names[i], "---");
        InterlockedIncrement(&ctx->doneCount);
    }
    return 0;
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
    strncpy(ts->szResolvedIP, ip, sizeof(ts->szResolvedIP) - 1);

    sprintf(buf, "  Target:    " CY "%s" CW "\r\n", h); Tool_Append(t, buf);
    if (strcmp(h, ip) != 0) { sprintf(buf, "  Address:   " CY "%s" CW "\r\n", ip); Tool_Append(t, buf); }

    HINTERNET hNet = InternetOpen("Rhino/12.2", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hNet) { Tool_Append(t, CR "  [!] Network init failed" CW "\r\n"); ts->bRunning = FALSE; UpdateAll(); return 0; }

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

    Tool_Live(t, "Looking up ASN holder...");
    ts->nProgress = 15;
    char holderName[128] = "";
    GetHolderName(hNet, originASN, holderName, 120);

    ts->nOpenPorts = originASN;
    int num24s = PrefixSize24(prefix);

    Tool_Append(t, "\r\n  " CC "ORIGIN" CW "\r\n");
    Tool_Append(t, CD "  ============================================" CW "\r\n");
    sprintf(buf, "  Prefix:    " CY "%s" CW "\r\n", prefix); Tool_Append(t, buf);
    sprintf(buf, "  ASN:       " CY "AS%d" CW "\r\n", originASN); Tool_Append(t, buf);
    if (*holderName) { sprintf(buf, "  Holder:    " CM "%s" CW "\r\n", holderName); Tool_Append(t, buf); }
    if (num24s > 0) { sprintf(buf, "  Size:      " CB "%d /24's" CW "\r\n", num24s); Tool_Append(t, buf); }
    Tool_Append(t, CD "  ============================================" CW "\r\n\r\n");

    if (ts->bStop) { InternetCloseHandle(hNet); ts->bRunning = FALSE; UpdateAll(); return 0; }

    Tool_Live(t, "Fetching BGP paths...");
    ts->nProgress = 25;

    snprintf(url, sizeof(url), "https://stat.ripe.net/data/bgp-state/data.json?resource=%s&data_overload_limit=ignore", prefix);
    json = FetchAPI(hNet, url, 8388608);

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
        char names[25][80];
        memset(names, 0, sizeof(names));
        AsnResolveCtx actx = { hNet, ts, upstreams, names, show, 0, 0 };
        int nW = show < 4 ? show : 4;
        HANDLE aw[4];
        int aStarted = 0;
        for (int i = 0; i < nW; i++) {
            HANDLE w = CreateThread(NULL, 0, AsnResolveWorker, &actx, 0, NULL);
            if (w) aw[aStarted++] = w;
        }
        if (aStarted == 0) AsnResolveWorker(&actx);
        while (aStarted > 0) {
            DWORD wr = WaitForMultipleObjects(aStarted, aw, TRUE, 50);
            int d = (int)actx.doneCount;
            ts->nProgress = 35 + (d * 60) / (show > 0 ? show : 1);
            sprintf(buf, "Resolving... %d/%d", d, show);
            Tool_Live(t, buf);
            if (wr == WAIT_OBJECT_0 || wr == WAIT_FAILED) break;
        }
        for (int i = 0; i < aStarted; i++) CloseHandle(aw[i]);
        for (int i = 0; i < show && !ts->bStop; i++) {
            sprintf(buf, "    " CY "AS%-7d" CW "  " CM "%s" CW "\r\n", upstreams[i], names[i][0] ? names[i] : "---");
            Tool_Append(t, buf);
        }
        if (nUp > 25) {
            sprintf(buf, "    ... +%d more\r\n", nUp - 25);
            Tool_Append(t, buf);
        }
        Tool_Append(t, "  --------------------------------------------\r\n");
    }

    InternetCloseHandle(hNet);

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


void ExportResults(void) {
    ToolState* ts = &g_Tools[g_nTool];
    if (ts->nOutLen == 0) { MessageBox(g_hWnd, "No results to export", "Export", MB_OK); return; }
    char fn[MAX_PATH];
    time_t now = time(NULL);
    struct tm* tm = localtime(&now);
    sprintf(fn, "Rhino_%s_%04d%02d%02d_%02d%02d%02d.txt", g_szTools[g_nTool],
            tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
    for (char* p = fn; *p; p++) if (*p == '/') *p = '-';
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
            for (int i = 0; i < ts->nOutLen; i++) {
                if ((unsigned char)ts->szOutput[i] == 0x01 && i + 1 < ts->nOutLen) {
                    i++;
                    continue;
                }
                fputc(ts->szOutput[i], f);
            }
            fclose(f);
            MessageBox(g_hWnd, "Results saved!", "Export", MB_OK);
        } else {
            MessageBox(g_hWnd, "Could not save results", "Export", MB_OK | MB_ICONERROR);
        }
    }
}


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


void StartTool(void) {
    int t = g_nTool;
    ToolState* ts = &g_Tools[t];
    if (ts->bRunning) return;

    ts->bStop = FALSE;
    ts->nProgress = 0;
    ts->dProgress = -1.0;
    ts->szLive[0] = 0;
    ts->szResolvedIP[0] = 0;
    ts->nRunState = 1;
    ts->dwStart = GetTickCount();
    ts->dwElapsed = 0;
    ts->dSpeed = 0;
    ts->dJitter = 0;
    ts->dMinPing = 999999;
    ts->dMaxPing = 0;

    Tool_Clear(t);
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


LRESULT CALLBACK SettingsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HWND hThemeBtns[6], hPortSlider, hPingSlider, hThreadSlider;
    static HWND hChkGraph, hChkHist, hChkSound, hPortLabel, hPingLabel, hThreadLabel;
    static HWND hToolChks[NUM_TOOLS];
    /* needs a real brush, NULL_BRUSH leaves trackbar smears */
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
        SendMessage(hThreadSlider, TBM_SETRANGE, TRUE, MAKELPARAM(0, 200));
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
        if (id == 4040) {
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
            ComputeGlowEndpoints();
            GlowTick();
            LayoutControls(g_nWinWidth, g_nWinHeight);
            InvalidateRect(g_hWnd, NULL, TRUE);
        }
        else if (id == 4041) {
            g_Settings.nTheme = 3;
            g_Settings.nPortTimeout = 500;
            g_Settings.nPingTimeout = 1000;
            g_Settings.nScanDelay = 15;
            g_Settings.bShowGraph = TRUE;
            g_Settings.bShowHistory = TRUE;
            g_Settings.bSoundOnComplete = FALSE;
            for (int i = 0; i < NUM_TOOLS; i++) g_Settings.bToolVisible[i] = TRUE;
            for (int i = 0; i < 6; i++) SendMessage(hThemeBtns[i], BM_SETCHECK, i == 3 ? BST_CHECKED : BST_UNCHECKED, 0);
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
        COLORREF bc = (GetForegroundWindow() == h) ? g_glowCurrent : g_glowDim;
        if (bc == RGB(0,0,0)) bc = T.accent;
        HPEN hp = CreatePen(PS_SOLID, 2, bc);
        SelectObject(hdc, hp);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 0, 0, rc.right, rc.bottom);
        DeleteObject(hp);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: {
        HDC hdc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        if (!s_brBg) s_brBg = CreateSolidBrush(C_SETTINGS_BG);
        FillRect(hdc, &rc, s_brBg);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        /* needs a real brush, NULL_BRUSH leaves trackbar smears */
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


static void FillRoundRect(HDC hdc, const RECT* rc, int r, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = border == (COLORREF)-1 ? (HPEN)GetStockObject(NULL_PEN) : CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, r * 2, r * 2);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    if (border != (COLORREF)-1) DeleteObject(pen);
}

static void DrawBtnIcon(HDC hdc, int id, int x, int y, COLORREF color) {
    HPEN pen = CreatePen(PS_SOLID, max(1, S(1)), color);
    HBRUSH br = CreateSolidBrush(color);
    HGDIOBJ op = SelectObject(hdc, pen);
    HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    int sz = S(12);
    if (id == ID_TOOL_BASE + 0) {
        Ellipse(hdc, x, y, x + sz, y + sz);
        Ellipse(hdc, x + S(3), y + S(3), x + sz - S(3), y + sz - S(3));
        MoveToEx(hdc, x + sz / 2, y + sz / 2, NULL);
        LineTo(hdc, x + sz - S(1), y + S(2));
    } else if (id == ID_TOOL_BASE + 1) {
        POINT pts[6] = {{x+S(7),y},{x+S(2),y+S(7)},{x+S(6),y+S(7)},{x+S(5),y+sz},{x+S(10),y+S(5)},{x+S(6),y+S(5)}};
        SelectObject(hdc, br);
        Polygon(hdc, pts, 6);
    } else if (id == ID_TOOL_BASE + 2) {
        MoveToEx(hdc, x, y + S(6), NULL);
        LineTo(hdc, x + S(3), y + S(6));
        LineTo(hdc, x + S(5), y + S(2));
        LineTo(hdc, x + S(7), y + S(10));
        LineTo(hdc, x + S(9), y + S(6));
        LineTo(hdc, x + sz, y + S(6));
    } else if (id == ID_TOOL_BASE + 3) {
        Ellipse(hdc, x, y, x + sz, y + sz);
        MoveToEx(hdc, x + S(1), y + sz / 2, NULL); LineTo(hdc, x + sz - S(1), y + sz / 2);
        MoveToEx(hdc, x + sz / 2, y + S(1), NULL); LineTo(hdc, x + sz / 2, y + sz - S(1));
    } else if (id == ID_TOOL_BASE + 4) {
        Ellipse(hdc, x + S(2), y, x + sz - S(2), y + S(8));
        MoveToEx(hdc, x + S(3), y + S(7), NULL); LineTo(hdc, x + sz / 2, y + sz); LineTo(hdc, x + sz - S(3), y + S(7));
    } else if (id == ID_TOOL_BASE + 5) {
        MoveToEx(hdc, x + sz / 2, y + S(2), NULL); LineTo(hdc, x + S(2), y + S(10));
        MoveToEx(hdc, x + sz / 2, y + S(2), NULL); LineTo(hdc, x + sz - S(2), y + S(10));
        SelectObject(hdc, br);
        Ellipse(hdc, x + S(4), y, x + S(8), y + S(4));
        Ellipse(hdc, x, y + S(8), x + S(4), y + sz);
        Ellipse(hdc, x + S(8), y + S(8), x + sz, y + sz);
    } else if (id == ID_BTN_RUN) {
        POINT pts[3] = {{x + S(2), y + S(1)}, {x + S(10), y + S(6)}, {x + S(2), y + S(11)}};
        SelectObject(hdc, br);
        Polygon(hdc, pts, 3);
    } else if (id == ID_BTN_STOP) {
        RECT r = {x + S(2), y + S(2), x + S(10), y + S(10)};
        FillRect(hdc, &r, br);
    } else if (id == ID_BTN_CLEAR) {
        MoveToEx(hdc, x + S(2), y + S(2), NULL); LineTo(hdc, x + S(10), y + S(10));
        MoveToEx(hdc, x + S(10), y + S(2), NULL); LineTo(hdc, x + S(2), y + S(10));
    } else if (id == ID_BTN_EXPORT) {
        MoveToEx(hdc, x + S(6), y + S(1), NULL); LineTo(hdc, x + S(6), y + S(8));
        MoveToEx(hdc, x + S(3), y + S(5), NULL); LineTo(hdc, x + S(6), y + S(8)); LineTo(hdc, x + S(9), y + S(5));
        MoveToEx(hdc, x + S(2), y + S(11), NULL); LineTo(hdc, x + S(10), y + S(11));
    } else if (id == ID_BTN_PRESET) {
        MoveToEx(hdc, x + S(2), y + S(3), NULL); LineTo(hdc, x + S(10), y + S(3));
        MoveToEx(hdc, x + S(2), y + S(6), NULL); LineTo(hdc, x + S(10), y + S(6));
        MoveToEx(hdc, x + S(2), y + S(9), NULL); LineTo(hdc, x + S(10), y + S(9));
    } else if (id == ID_BTN_SETTINGS) {
        Ellipse(hdc, x + S(2), y + S(2), x + S(10), y + S(10));
        SelectObject(hdc, br);
        Ellipse(hdc, x + S(5), y + S(5), x + S(7), y + S(7));
    }
    SelectObject(hdc, op);
    SelectObject(hdc, ob);
    DeleteObject(pen);
    DeleteObject(br);
}

static int DrawCard(HDC hdc, const RECT* rc, const char* title, const char* collapsedNote, COLORREF bg) {
    FillRect(hdc, rc, g_brBg);
    FillRoundRect(hdc, rc, S(6), bg, C_STAT_BD);

    int h = rc->bottom - rc->top;
    BOOL compact = h <= S(38);
    RECT lbar = {rc->left + 1, rc->top + S(6), rc->left + S(4), rc->bottom - S(6)};
    if (lbar.bottom > lbar.top) {
        HBRUSH abr = CreateSolidBrush(T.accentLt);
        FillRect(hdc, &lbar, abr);
        DeleteObject(abr);
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, T.accentLt);
    HGDIOBJ oldFont = SelectObject(hdc, g_fTool);
    if (compact) {
        RECT rt = {rc->left + S(10), rc->top, rc->right - S(8), rc->bottom};
        DrawText(hdc, title, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (collapsedNote) {
            SelectObject(hdc, g_fSmall);
            SetTextColor(hdc, C_TEXT_DIM);
            DrawText(hdc, collapsedNote, -1, &rt, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(hdc, oldFont);
        return rc->bottom;
    }

    RECT rt = {rc->left + S(10), rc->top + S(4), rc->right - S(8), rc->top + S(26)};
    DrawText(hdc, title, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);

    HPEN sep = CreatePen(PS_SOLID, 1, C_STAT_BD);
    HGDIOBJ oldPen = SelectObject(hdc, sep);
    MoveToEx(hdc, rc->left + S(8), rc->top + S(28), NULL);
    LineTo(hdc, rc->right - S(8), rc->top + S(28));
    SelectObject(hdc, oldPen);
    DeleteObject(sep);

    return rc->top + S(34);
}

LRESULT CALLBACK LiveProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(hdc, &rc, g_brPanel);
        FillRoundRect(hdc, &rc, S(6), T.liveBg, C_STAT_BD);

        ToolState* ts = &g_Tools[g_nTool];
        BOOL running = ts->bRunning;
        BOOL hasLive = *ts->szLive != 0;

        COLORREF dotC = T.accentLt;
        if (running) {
            DWORD tick = GetTickCount() % 1500;
            double pt = (sin((double)tick / 1500.0 * 6.2831853) + 1.0) * 0.5;
            dotC = GlowLerp(RGB(30, 100, 45), C_TEXT_RUN, pt);
        } else if (hasLive) {
            dotC = C_TEXT_LIVE;
        }
        int dotCx = S(18), dotCy = (rc.top + rc.bottom) / 2;
        COLORREF halo = RGB(
            (GetRValue(dotC) + GetRValue(T.liveBg) * 3) / 4,
            (GetGValue(dotC) + GetGValue(T.liveBg) * 3) / 4,
            (GetBValue(dotC) + GetBValue(T.liveBg) * 3) / 4);
        HBRUSH hBr = CreateSolidBrush(halo);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        SelectObject(hdc, hBr);
        Ellipse(hdc, dotCx - S(8), dotCy - S(8), dotCx + S(8), dotCy + S(8));
        DeleteObject(hBr);
        HBRUSH dBr = CreateSolidBrush(dotC);
        SelectObject(hdc, dBr);
        Ellipse(hdc, dotCx - S(4), dotCy - S(4), dotCx + S(4), dotCy + S(4));
        DeleteObject(dBr);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_fUI);
        rc.left = dotCx + S(14);
        SetTextColor(hdc, hasLive ? C_TEXT_LIVE : (running ? C_TEXT_RUN : C_TEXT_DIM));
        DrawText(hdc, hasLive ? ts->szLive : (running ? "Running..." : "Ready"),
                 -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK ProgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);

        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP mbm = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ oldBm = SelectObject(mdc, mbm);

        FillRect(mdc, &rc, g_brPanel);
        FillRoundRect(mdc, &rc, S(6), C_PROG_BG, C_STAT_BD);

        ToolState* ts = &g_Tools[g_nTool];
        double frac = (ts->dProgress >= 0.0) ? ts->dProgress : (ts->nProgress / 100.0);
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;

        if (frac > 0.0) {
            int fillW = (int)(rc.right * frac + 0.5);
            if (fillW < S(8)) fillW = S(8);
            if (fillW > rc.right - 2) fillW = rc.right - 2;
            RECT fr = {1, 1, fillW, rc.bottom - 1};
            FillRoundRect(mdc, &fr, S(5), T.progFg, (COLORREF)-1);
        }

        char txt[16];
        if (ts->dProgress >= 0.0 && frac < 0.1) snprintf(txt, sizeof(txt), "%.1f%%", frac * 100.0);
        else snprintf(txt, sizeof(txt), "%.0f%%", frac * 100.0);
        SetBkMode(mdc, TRANSPARENT);
        SelectObject(mdc, g_fSmall);
        SetTextColor(mdc, frac > 0.0 ? C_TEXT : C_TEXT_DIM);
        DrawText(mdc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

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
        int y = DrawCard(hdc, &rc, "Stats", NULL, C_STAT_BG);
        SelectObject(hdc, g_fStats);
        ToolState* ts = &g_Tools[g_nTool];
        char buf[64];
        int step = S(18), vx = S(78);
        if (g_nTool == 0) {
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Scan:", 5);
            SetTextColor(hdc, C_TEXT_CYAN); sprintf(buf, "%d/%d", ts->nScanned, ts->nTotal); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Open:", 5);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%d", ts->nOpenPorts); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Speed:", 6);
            SetTextColor(hdc, C_TEXT_LIVE); sprintf(buf, "%.0f/s", ts->dSpeed); TextOut(hdc, vx, y, buf, strlen(buf));
        } else if (g_nTool == 1 || g_nTool == 2) {
            vx = S(68);
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Sent:", 5);
            SetTextColor(hdc, C_TEXT_CYAN); sprintf(buf, "%d", ts->nPingSeq); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "OK:", 3);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%d", ts->nPingOK); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Avg:", 4);
            SetTextColor(hdc, C_TEXT); sprintf(buf, "%.0fms", ts->dAvgPing); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Min:", 4);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%.0fms", ts->nPingOK > 0 ? ts->dMinPing : 0); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Max:", 4);
            SetTextColor(hdc, C_QUAL_LOW); sprintf(buf, "%.0fms", ts->dMaxPing); TextOut(hdc, vx, y, buf, strlen(buf));
        } else if (g_nTool == 5) {
            vx = S(58);
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "ASN:", 4);
            SetTextColor(hdc, C_TEXT_CYAN);
            if (ts->nOpenPorts > 0) sprintf(buf, "AS%d", ts->nOpenPorts); else strcpy(buf, "-");
            TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Up:", 3);
            SetTextColor(hdc, C_TEXT_OK); sprintf(buf, "%d", ts->nUpstreamOK); TextOut(hdc, vx, y, buf, strlen(buf)); y += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "/24s:", 5);
            SetTextColor(hdc, C_TEXT_LIVE); sprintf(buf, "%d", ts->nUpstreamTotal); TextOut(hdc, vx, y, buf, strlen(buf));
        } else {
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Ready", 5);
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
        int y = DrawCard(hdc, &rc, "Active", "Idle", C_STAT_BG);
        if (rc.bottom - rc.top > S(38)) {
            SelectObject(hdc, g_fSmall);
            int n = 0;
            for (int i = 0; i < NUM_TOOLS; i++) {
                if (g_Tools[i].bRunning) {
                    RECT dr = {S(10), y + S(4) + n * S(16), S(16), y + S(10) + n * S(16)};
                    HBRUSH db = CreateSolidBrush(C_TEXT_RUN);
                    FillRect(hdc, &dr, db); DeleteObject(db);
                    SetTextColor(hdc, C_TEXT_RUN);
                    TextOut(hdc, S(22), y + n * S(16), g_szTools[i], strlen(g_szTools[i]));
                    n++;
                }
            }
            if (n == 0) { SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Idle", 4); }
        }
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
        int chartTop = DrawCard(hdc, &rc, "Graph", "No data", C_GRAPH_BG);
        if (rc.bottom - rc.top > S(38)) {
            int chartBot = rc.bottom - S(6);
            int gh = chartBot - chartTop;
            int gw = rc.right - S(16);
            HPEN gp = CreatePen(PS_SOLID, 1, C_GRAPH_GRID);
            SelectObject(hdc, gp);
            for (int i = 1; i < 4; i++) {
                int gy = chartTop + gh * i / 4;
                MoveToEx(hdc, S(8), gy, NULL); LineTo(hdc, rc.right - S(8), gy);
            }
            DeleteObject(gp);

            double mx = 1.0;
            for (int i = 0; i < PING_HISTORY; i++) if (g_dPingHist[i] > mx) mx = g_dPingHist[i];
            mx *= 1.2;

            HPEN lp = CreatePen(PS_SOLID, 2, T.graphLine);
            SelectObject(hdc, lp);
            POINT pts[PING_HISTORY];
            for (int i = 0; i < PING_HISTORY; i++) {
                int idx = (g_nPingIdx + i) % PING_HISTORY;
                pts[i].x = S(8) + (int)((double)i * gw / (PING_HISTORY - 1));
                pts[i].y = chartBot - (int)(g_dPingHist[idx] * gh / mx);
                if (pts[i].y < chartTop) pts[i].y = chartTop;
                if (pts[i].y > chartBot) pts[i].y = chartBot;
            }
            Polyline(hdc, pts, PING_HISTORY);
            DeleteObject(lp);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK SysProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_LBUTTONDOWN) {
        g_bSysInfoRevealed = !g_bSysInfoRevealed;
        RECT rc;
        GetClientRect(g_hWnd, &rc);
        LayoutControls(rc.right, rc.bottom);
        InvalidateRect(g_hWnd, NULL, TRUE);
        return 0;
    }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int cy = DrawCard(hdc, &rc, "System", "Show", g_bSysInfoRevealed ? C_STAT_BG : C_HIDDEN_BG);
        if (g_bSysInfoRevealed && rc.bottom - rc.top > S(38)) {
            SelectObject(hdc, g_fStats);
            int step = S(18), vx = S(48);
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), cy, "IP:", 3);
            SetTextColor(hdc, C_TEXT_CYAN); TextOut(hdc, vx, cy, g_szLocalIP, strlen(g_szLocalIP)); cy += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), cy, "GW:", 3);
            SetTextColor(hdc, C_TEXT); TextOut(hdc, vx, cy, g_szGateway, strlen(g_szGateway)); cy += step;
            SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), cy, "DNS:", 4);
            SetTextColor(hdc, C_TEXT); TextOut(hdc, vx, cy, g_szDNS, strlen(g_szDNS));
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
        int cy = DrawCard(hdc, &rc, "Quality", "--", C_STAT_BG);
        if (rc.bottom - rc.top > S(38)) {
            ToolState* ts = &g_Tools[g_nTool];
            RECT vr = {rc.left, cy, rc.right, rc.bottom - S(4)};
            if ((g_nTool == 1 || g_nTool == 2) && ts->nPingSeq > 0) {
                double loss = (1.0 - (double)ts->nPingOK / ts->nPingSeq) * 100;
                int q = 100 - (int)loss - (int)(ts->dAvgPing / 5);
                if (q < 0) q = 0;
                if (q > 100) q = 100;
                char buf[16]; sprintf(buf, "%d%%", q);
                SelectObject(hdc, g_fLarge);
                SetTextColor(hdc, q > 70 ? C_QUAL_HIGH : (q > 40 ? C_QUAL_MED : C_QUAL_LOW));
                DrawText(hdc, buf, -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                SelectObject(hdc, g_fSmall);
                SetTextColor(hdc, C_TEXT_DIM);
                DrawText(hdc, "--", -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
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
        int cy = DrawCard(hdc, &rc, "Jitter", "--", C_STAT_BG);
        if (rc.bottom - rc.top > S(38)) {
            ToolState* ts = &g_Tools[g_nTool];
            RECT vr = {rc.left, cy, rc.right, rc.bottom - S(4)};
            if ((g_nTool == 1 || g_nTool == 2) && ts->nPingSeq > 0) {
                char buf[16]; sprintf(buf, "%.0f", ts->dJitter);
                SelectObject(hdc, g_fLarge);
                SetTextColor(hdc, ts->dJitter < 10 ? C_QUAL_HIGH : (ts->dJitter < 30 ? C_QUAL_MED : C_QUAL_LOW));
                RECT nr = {rc.left, cy, rc.right, rc.bottom - S(16)};
                DrawText(hdc, buf, -1, &nr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(hdc, g_fSmall);
                SetTextColor(hdc, C_TEXT_DIM);
                RECT mr = {rc.left, rc.bottom - S(18), rc.right, rc.bottom - S(2)};
                DrawText(hdc, "ms", -1, &mr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                SelectObject(hdc, g_fSmall);
                SetTextColor(hdc, C_TEXT_DIM);
                DrawText(hdc, "--", -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

LRESULT CALLBACK StatusProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(hdc, &rc, g_brBg);
        FillRoundRect(hdc, &rc, S(6), C_STAT_BG, C_STAT_BD);

        ToolState* ts = &g_Tools[g_nTool];
        const char* st = ts->bRunning ? "Running" : (ts->nRunState == 2 ? "Done" : (ts->nRunState == 3 ? "Stopped" : "Ready"));
        COLORREF dotC = ts->bRunning ? C_TEXT_RUN : (ts->nRunState == 2 ? T.accentLt : (ts->nRunState == 3 ? C_TEXT_LIVE : C_TEXT_DIM));

        int cy = (rc.top + rc.bottom) / 2;
        HBRUSH db = CreateSolidBrush(dotC);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        SelectObject(hdc, db);
        Ellipse(hdc, S(12), cy - S(4), S(20), cy + S(4));
        DeleteObject(db);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_fSmall);
        SetTextColor(hdc, dotC);
        RECT r1 = {S(26), rc.top, S(100), rc.bottom};
        DrawText(hdc, st, -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        char ipBuf[96];
        snprintf(ipBuf, sizeof(ipBuf), "IP: %s", *ts->szResolvedIP ? ts->szResolvedIP : "-");
        SetTextColor(hdc, *ts->szResolvedIP ? C_TEXT_CYAN : C_TEXT_DIM);
        RECT r2 = {S(106), rc.top, S(286), rc.bottom};
        DrawText(hdc, ipBuf, -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        DWORD el = (ts->bRunning && ts->dwStart) ? (GetTickCount() - ts->dwStart) : ts->dwElapsed;
        char elBuf[48];
        snprintf(elBuf, sizeof(elBuf), "Elapsed: %.1fs", el / 1000.0);
        SetTextColor(hdc, C_TEXT_DIM);
        RECT r3 = {S(294), rc.top, S(460), rc.bottom};
        DrawText(hdc, elBuf, -1, &r3, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        char cntBuf[128];
        if (g_nTool == 0) snprintf(cntBuf, sizeof(cntBuf), "Scanned: %d/%d  Open: %d", ts->nScanned, ts->nTotal, ts->nOpenPorts);
        else if (g_nTool == 1 || g_nTool == 2) snprintf(cntBuf, sizeof(cntBuf), "Sent: %d  OK: %d  Avg: %.0fms", ts->nPingSeq, ts->nPingOK, ts->dAvgPing);
        else if (g_nTool == 5) snprintf(cntBuf, sizeof(cntBuf), "Upstreams: %d  /24s: %d", ts->nUpstreamOK, ts->nUpstreamTotal);
        else snprintf(cntBuf, sizeof(cntBuf), "Tool: %s", g_szTools[g_nTool]);
        SetTextColor(hdc, C_TEXT);
        RECT r4 = {S(466), rc.top, rc.right - S(12), rc.bottom};
        DrawText(hdc, cntBuf, -1, &r4, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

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
        int y = DrawCard(hdc, &rc, "History", "Empty", C_STAT_BG);
        if (rc.bottom - rc.top > S(38)) {
            SelectObject(hdc, g_fSmall);
            for (int i = 0; i < g_nHistoryCount && y + S(16) < rc.bottom; i++) {
                SetTextColor(hdc, C_TEXT_DIM);
                TextOut(hdc, S(10), y, g_History[i].time, strlen(g_History[i].time));
                SetTextColor(hdc, C_TEXT_CYAN);
                char buf[24];
                snprintf(buf, sizeof(buf), "%.16s", g_History[i].target);
                TextOut(hdc, S(68), y, buf, strlen(buf));
                y += S(17);
            }
            if (!g_nHistoryCount) { SetTextColor(hdc, C_TEXT_DIM); TextOut(hdc, S(10), y, "Empty", 5); }
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}


LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hWnd = h;
        HINSTANCE hi = ((LPCREATESTRUCT)l)->hInstance;

        for (int i = 0; i < NUM_TOOLS; i++) {
            memset(&g_Tools[i], 0, sizeof(ToolState));
            InitializeCriticalSection(&g_Tools[i].cs);
            g_Tools[i].dMinPing = 999999;
            g_Tools[i].dProgress = -1.0;
        }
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
        wc.lpfnWndProc = StatusProc; wc.lpszClassName = "StatusBar"; RegisterClass(&wc);

        g_hLogoIcon = (HICON)LoadImage(hi, MAKEINTRESOURCE(101), IMAGE_ICON, S(28), S(28), 0);
        g_fUI    = CreateFont(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fMono  = CreateFont(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
        g_fTool  = CreateFont(-S(12), 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fSmall = CreateFont(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fTiny  = CreateFont(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fBig   = CreateFont(-S(14), 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fStats = CreateFont(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        g_fLarge = CreateFont(-S(16), 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");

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
        g_hStatusBar = CreateWindow("StatusBar", "", WS_CHILD | WS_VISIBLE, 0, 0, 800, 28, h, NULL, hi, NULL);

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

        g_hBtnRun      = CreateWindow("BUTTON", "Run",      WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 84, 32, h, (HMENU)ID_BTN_RUN, hi, NULL);
        g_hBtnStop     = CreateWindow("BUTTON", "Stop",     WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_DISABLED, 0, 0, 84, 32, h, (HMENU)ID_BTN_STOP, hi, NULL);
        g_hBtnClear    = CreateWindow("BUTTON", "Clear",    WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 88, 32, h, (HMENU)ID_BTN_CLEAR, hi, NULL);
        g_hBtnExport   = CreateWindow("BUTTON", "Export",   WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 88, 32, h, (HMENU)ID_BTN_EXPORT, hi, NULL);
        g_hBtnPreset   = CreateWindow("BUTTON", "Presets",  WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 88, 32, h, (HMENU)ID_BTN_PRESET, hi, NULL);
        g_hBtnSettings = CreateWindow("BUTTON", "Settings", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 96, 32, h, (HMENU)ID_BTN_SETTINGS, hi, NULL);
        g_hProgress    = CreateWindow("Prog", "", WS_CHILD | WS_VISIBLE, 0, 0, 200, 30, h, (HMENU)ID_PROGRESS, hi, NULL);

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

        ApplyDarkTheme(g_hOutput);
        SendMessage(g_hOutput, EM_SETWORDBREAKPROC, 0, (LPARAM)OutputWordBreak);
        ApplyDarkTheme(g_hInputHost);
        ApplyDarkTheme(g_hInputPort);
        ApplyDarkTheme(g_hInputPort2);

        LoadSettings();
        SetDarkTitleBar(h);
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
        mmi->ptMinTrackSize.x = S(MIN_WIDTH);
        mmi->ptMinTrackSize.y = S(MIN_HEIGHT);
        return 0;
    }
    case WM_DPICHANGED: {
        g_nDpi = HIWORD(w);
        if (g_nDpi < 72) g_nDpi = 96;
        RECT* nr = (RECT*)l;
        SetWindowPos(h, NULL, nr->left, nr->top, nr->right - nr->left, nr->bottom - nr->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        RECT rc;
        GetClientRect(h, &rc);
        LayoutControls(rc.right, rc.bottom);
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_TIMER:
        if (w == ID_TIMER) UpdateAll();
        else if (w == ID_TIMER_GLOW) GlowTick();
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(w);
        int notif = HIWORD(w);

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
            RECT r; GetClientRect(h, &r); LayoutControls(r.right, r.bottom);
            UpdateAll();
            UpdateUI(g_nTool);
            InvalidateRect(h, NULL, TRUE);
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
        SetTextColor(hdc, C_TEXT);
        SetBkColor(hdc, C_INPUT);
        return (LRESULT)g_brInput;
    }
    case WM_CTLCOLORSTATIC: {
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

        RECT rh = {S(16), S(12), rc.right - S(16), S(52)};
        FillRoundRect(hdc, &rh, S(6), C_PANEL, C_STAT_BD);
        if (g_hLogoIcon) DrawIconEx(hdc, rh.left + S(10), rh.top + S(6), g_hLogoIcon, S(28), S(28), 0, NULL, DI_NORMAL);
        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_fBig);
        SetTextColor(hdc, C_TEXT);
        RECT rt = {rh.left + S(46), rh.top, rh.left + S(204), rh.bottom};
        DrawText(hdc, "Rhino's Multi Tool", -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT rb = {rh.left + S(206), rh.top + S(10), rh.left + S(254), rh.top + S(30)};
        FillRoundRect(hdc, &rb, S(10), T.btnSel, (COLORREF)-1);
        SelectObject(hdc, g_fSmall);
        DrawText(hdc, "v12.2", -1, &rb, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SetTextColor(hdc, C_TEXT_DIM);
        RECT rs = {rh.right - S(180), rh.top, rh.right - S(12), rh.bottom};
        DrawText(hdc, "Network Utility Panel", -1, &rs, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        if (g_rcCtrlCard.right > g_rcCtrlCard.left)
            FillRoundRect(hdc, &g_rcCtrlCard, S(6), C_PANEL, C_STAT_BD);
        if (g_rcOutCard.right > g_rcOutCard.left)
            FillRoundRect(hdc, &g_rcOutCard, S(6), C_PANEL, C_STAT_BD);

        HWND edits[3] = { g_hInputHost, g_hInputPort, g_hInputPort2 };
        for (int k = 0; k < 3; k++) {
            if (!edits[k] || !IsWindowVisible(edits[k])) continue;
            RECT er; GetWindowRect(edits[k], &er);
            MapWindowPoints(NULL, h, (POINT*)&er, 2);
            InflateRect(&er, 2, 2);
            COLORREF frameC = (edits[k] == g_hFocusedEdit) ? T.accentLt : C_STAT_BD;
            HPEN fp = CreatePen(PS_SOLID, 1, frameC);
            HGDIOBJ op = SelectObject(hdc, fp);
            HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            RoundRect(hdc, er.left, er.top, er.right, er.bottom, S(8), S(8));
            SelectObject(hdc, op);
            SelectObject(hdc, ob);
            DeleteObject(fp);
        }
        return 1;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* ds = (DRAWITEMSTRUCT*)l;
        int id = ds->CtlID;
        HDC hdc = ds->hDC;
        RECT rc = ds->rcItem;
        BOOL dis = (ds->itemState & ODS_DISABLED) != 0;

        if (id >= ID_TOOL_BASE && id < ID_TOOL_BASE + NUM_TOOLS) {
            int idx = id - ID_TOOL_BASE;
            BOOL sel = (idx == g_nTool), run = g_Tools[idx].bRunning;

            FillRect(hdc, &rc, g_brBg);
            COLORREF bgc = sel ? T.btnSel : C_STAT_BG;
            FillRoundRect(hdc, &rc, S(6), bgc, sel ? T.accentLt : C_STAT_BD);

            if (sel || run) {
                RECT rt = {rc.left + S(8), rc.bottom - S(3), rc.right - S(8), rc.bottom - 1};
                HBRUSH ub = CreateSolidBrush(run ? C_TEXT_RUN : T.accentLt);
                FillRect(hdc, &rt, ub); DeleteObject(ub);
            }

            COLORREF fg = run ? C_TEXT_RUN : (sel ? C_TEXT : C_TEXT_DIM);
            if (run) {
                DWORD tick = GetTickCount() % 1200;
                double pt = (sin((double)tick / 1200.0 * 6.2831853) + 1.0) * 0.5;
                COLORREF dotC = GlowLerp(RGB(28, 90, 40), C_TEXT_RUN, pt);
                int cy = (rc.top + rc.bottom) / 2;
                HBRUSH dBr = CreateSolidBrush(dotC);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                SelectObject(hdc, dBr);
                Ellipse(hdc, rc.left + S(10), cy - S(4), rc.left + S(18), cy + S(4));
                DeleteObject(dBr);
            } else {
                DrawBtnIcon(hdc, id, rc.left + S(10), (rc.top + rc.bottom - S(12)) / 2, fg);
            }

            SetTextColor(hdc, fg);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fTool);
            RECT rtx = {rc.left + S(26), rc.top, rc.right - S(4), rc.bottom};
            DrawText(hdc, g_szTools[idx], -1, &rtx, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        if (id == ID_BTN_RUN || id == ID_BTN_STOP) {
            FillRect(hdc, &rc, g_brPanel);
            COLORREF bgc = (id == ID_BTN_RUN) ? (dis ? RGB(22, 48, 32) : C_BTN_RUN) : (dis ? RGB(48, 24, 28) : C_BTN_STOP);
            COLORREF bdc = (id == ID_BTN_RUN) ? (dis ? C_STAT_BD : C_BTN_RUN_LT) : (dis ? C_STAT_BD : RGB(200, 68, 78));
            FillRoundRect(hdc, &rc, S(6), bgc, bdc);
            COLORREF fg = dis ? C_TEXT_DIM : C_TEXT;
            DrawBtnIcon(hdc, id, rc.left + S(12), (rc.top + rc.bottom - S(12)) / 2, fg);
            SetTextColor(hdc, fg);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fTool);
            RECT rtx = {rc.left + S(26), rc.top, rc.right - S(4), rc.bottom};
            DrawText(hdc, id == ID_BTN_RUN ? "Run" : "Stop", -1, &rtx, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        if (id == ID_BTN_CLEAR || id == ID_BTN_EXPORT || id == ID_BTN_PRESET || id == ID_BTN_SETTINGS) {
            FillRect(hdc, &rc, g_brPanel);
            FillRoundRect(hdc, &rc, S(6), C_BTN_NORM, C_STAT_BD);
            DrawBtnIcon(hdc, id, rc.left + S(10), (rc.top + rc.bottom - S(12)) / 2, T.accentLt);
            SetTextColor(hdc, C_TEXT);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, g_fSmall);
            const char* txt = id == ID_BTN_CLEAR ? "Clear" : id == ID_BTN_EXPORT ? "Export" :
                              id == ID_BTN_PRESET ? "Presets" : "Settings";
            RECT rtx = {rc.left + S(24), rc.top, rc.right - S(4), rc.bottom};
            DrawText(hdc, txt, -1, &rtx, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        return 0;
    }
    case WM_CONTEXTMENU: {
        HWND target = (HWND)w;
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        HMENU hMenu = CreatePopupMenu();
        if (target == g_hOutput) {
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
        SaveWinState(h);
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
        DeleteObject(g_fUI); DeleteObject(g_fMono);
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


int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    INITCOMMONCONTROLSEX ic = {sizeof(ic), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&ic);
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
    LoadSettings();
    g_nDpi = QueryDpi(NULL);
    RECT wr;
    BOOL startMax = FALSE;
    CalcInitialWindowRect(&wr, &startMax);
    HWND h = CreateWindowEx(0, "RhinoMT", "Rhino's Multi Tool v12.2",
        WS_OVERLAPPEDWINDOW, wr.left, wr.top, wr.right - wr.left, wr.bottom - wr.top, NULL, NULL, hi, NULL);
    g_nDpi = QueryDpi(h);
    HICON hIconBig = LoadIcon(hi, MAKEINTRESOURCE(101));
    HICON hIconSmall = (HICON)LoadImage(hi, MAKEINTRESOURCE(101), IMAGE_ICON, 16, 16, 0);
    if (hIconBig) SendMessage(h, WM_SETICON, ICON_BIG, (LPARAM)hIconBig);
    if (hIconSmall) SendMessage(h, WM_SETICON, ICON_SMALL, (LPARAM)hIconSmall);
    ShowWindow(h, startMax ? SW_SHOWMAXIMIZED : show);
    UpdateWindow(h);
    MSG m;
    while (GetMessage(&m, NULL, 0, 0)) {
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
