ifeq ($(OS),Windows_NT)

RhinoMultiTool.exe: NetworkPanel.c rhino.rc rhino.ico rhino.manifest
	windres rhino.rc -o rhino.o
	gcc NetworkPanel.c rhino.o -o $@ -static -lws2_32 -liphlpapi -lcomctl32 -lgdi32 -lwininet -ldwmapi -luxtheme -lwinmm -mwindows -O2

else

PREFIX ?= /usr/local
DEST = $(DESTDIR)$(PREFIX)

rhino-multi-tool: NetworkPanelGtk.c rhino_preview.png
	$(CC) NetworkPanelGtk.c -o $@ -O2 -Wall $(shell pkg-config --cflags --libs gtk+-3.0) -lm

install:
	install -Dm755 rhino-multi-tool $(DEST)/bin/rhino-multi-tool
	install -Dm644 rhino-multi-tool.desktop $(DEST)/share/applications/rhino-multi-tool.desktop
	install -Dm644 rhino_preview.png $(DEST)/share/icons/hicolor/256x256/apps/rhino-multi-tool.png

uninstall:
	rm -f $(DEST)/bin/rhino-multi-tool $(DEST)/share/applications/rhino-multi-tool.desktop \
		$(DEST)/share/icons/hicolor/256x256/apps/rhino-multi-tool.png

.PHONY: install uninstall

endif
