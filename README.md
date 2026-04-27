# rhino-multi-tool

```
*****************************************************
*  rhino-multi-tool                                  *
*  Windows GUI network multi-tool                    *
*****************************************************
```

A single-file C/Win32 GUI app bundling six network utilities into one
panel. **v12.1 - Streamlined Edition.**

`Copyright (c) 2026 @rhino241  ·  discord.gg/nca`

## Tools

| Tool        | What it does                                        |
|-------------|-----------------------------------------------------|
| PORT SCAN   | Multi-threaded TCP port scan with banner grabbing   |
| TCP PING    | TCP-based reachability check on any port            |
| ICMP PING   | Classic ICMP echo with latency stats                |
| DNS         | A/AAAA/MX/NS/TXT/CNAME records via DoH (1.1.1.1)    |
| ISP/GEO     | IP geolocation, ASN, ISP, org info                  |
| UPSTREAM    | BGP upstream / transit lookup                       |

## Features

- Single-file C source (`NetworkPanel.c` — ~3,650 lines), no external runtime
- Native Win32 GUI — no .NET, no Python, no Electron
- **Dark title bar** via DWM (Win10+)
- **Breathing accent border** that pulses with the active theme colour —
  same algorithm as `RhinoSniff`'s `BreathingBorderManager`, Win11+
- **6 theme variants**: red, blue, green, purple, orange, cyan
- **Persistent settings** with magic header `0x52484E4F` (`"RHNO"`) —
  remembers your last-used tool, theme, and inputs
- **Collapsible sidebar** below 1150px window width
- **Flat tool tabs**, unified action buttons, accent-dot status bar,
  gradient progress, empty-state watermarks, polished input chrome
- **DoH-aware ISP/GEO**: resolves API hostnames via DNS-over-HTTPS to
  Cloudflare 1.1.1.1 and fetches over a raw socket — bypasses the
  hosts-file block that RhinoGPS installs on common geolocation
  endpoints
- Statically linked, single .exe. No installer, no DLL hunt.

## Quick start

Grab `RhinoMultiTool.exe` from the repo and run it. That's it — no
install, no dependencies. Windows 10 or 11 recommended for the full
visual treatment (dark titlebar + breathing border).

## Build from source

Toolchain: **MinGW-w64 GCC 15.2.0** (works with any recent MinGW).
Headers and libs come from `winlibs.com` (e.g. `C:\winlibs\mingw64`).

```bat
windres rhino.rc -o rhino.o
gcc NetworkPanel.c rhino.o -o RhinoMultiTool.exe ^
    -static -lws2_32 -liphlpapi -lcomctl32 -lgdi32 ^
    -lwininet -ldwmapi -luxtheme -mwindows -O2
```

The `-mwindows` flag suppresses the console window so the GUI runs
clean.  `-static` produces a self-contained binary — no `libgcc_s_seh-1.dll`
or other MinGW runtime dependencies on the target machine.

## Project structure

```
rhino-multi-tool/
├── NetworkPanel.c       single-file source (~3,650 lines)
├── rhino.rc             resource definitions (icon)
├── rhino.o              compiled resource object (windres output)
├── rhino.ico            app icon
├── rhino_preview.png    icon/preview image
└── RhinoMultiTool.exe   compiled binary (PE32+, x86-64, GUI subsystem)
```

## Brand consistency

Shares its visual identity with the rest of the Rhino tool family
(RhinoSniff, RhinoSSH, RhinoGPS, isp / icmp / paping / nsl,
rhino-selfbot):

- 6-colour accent palette with breathing animation matching `RhinoSniff`
- Window title `Rhino's Multi Tool v12.1`
- Persistent settings header magic `RHNO` (0x52484E4F)
- Single static binary, MinGW-w64 GCC toolchain, `-static -mwindows -O2`
- `Copyright (c) 2026 @rhino241`

---

`discord.gg/nca`  ·  `t.me/ncaheadquarters`  ·  `@rhino241`
