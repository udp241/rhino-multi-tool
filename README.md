# rhino-multi-tool

GUI network multi-tool written in C for Windows and Linux. Bundles six utilities into one window with no external runtime.

## Tools

| Tool | What it does |
|---|---|
| PORT SCAN | Multi-threaded TCP port scan with banner grabbing |
| TCP PING | TCP reachability check on any port |
| ICMP PING | ICMP echo with latency stats |
| DNS | A/AAAA/MX/NS/TXT/CNAME lookups over DoH (1.1.1.1) |
| ISP/GEO | IP geolocation, ASN, ISP, and org info |
| UPSTREAM | BGP upstream and transit lookup |

On Windows it uses native Win32 with a dark title bar (Win10+), a pulsing accent border (Win11+), 6 color themes, a collapsible sidebar below 1150px, and saved settings for your last tool, theme, and inputs. ISP/GEO resolves API hostnames over DNS-over-HTTPS to 1.1.1.1 so it still works if your hosts file blocks geolocation endpoints.

## Download

Windows: grab `RhinoMultiTool.exe` from the [Releases](https://github.com/udp241/rhino-multi-tool/releases) page and run it. No installer or extra DLLs needed.

Linux: grab `rhino-multi-tool-linux-amd64` from the same page, run `chmod +x rhino-multi-tool-linux-amd64` and start it. It needs GTK 3 and glibc 2.34 or newer (Ubuntu 22.04, Debian 12 and up).

## Build from source

Windows (MinGW-w64):

```bat
windres rhino.rc -o rhino.o
gcc NetworkPanel.c rhino.o -o RhinoMultiTool.exe ^
    -static -lws2_32 -liphlpapi -lcomctl32 -lgdi32 ^
    -lwininet -ldwmapi -luxtheme -mwindows -O2
```

Linux (GTK 3, `NetworkPanelGtk.c`):

```
sudo apt install build-essential pkg-config libgtk-3-dev
make
./rhino-multi-tool
```

`sudo make install` adds it to your applications menu. Settings are saved in `~/.config/RhinoMultiTool`.

If ICMP PING fails to start on Linux, your distro restricts raw/ping sockets for normal users. You can allow it with `sudo sysctl -w net.ipv4.ping_group_range="0 2147483647"`. ISP/GEO and UPSTREAM also need `glib-networking`, which most desktops already have.

Discord: https://discord.gg/icmp
Telegram: https://t.me/ncahq
