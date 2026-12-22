# Linux build. Needs gcc, pkg-config and the GTK 3 development files.
CFLAGS ?= -O2
ALL_CFLAGS = $(CFLAGS) -D_GNU_SOURCE -Wall -Wextra -Wno-missing-field-initializers -Isrc $(shell pkg-config --cflags gtk+-3.0)
LIBS = src/third_party/qrcodegen/qrcodegen.c $(shell pkg-config --libs gtk+-3.0) -lpthread
SOURCES = $(shell find src -name '*.[ch]')
PREFIX ?= /usr/local

virtual-bill: $(SOURCES)
	$(CC) $(ALL_CFLAGS) -o $@ src/platform/linux/main.c $(LIBS)

build/print-test: $(SOURCES)
	mkdir -p build
	$(CC) $(ALL_CFLAGS) -Wno-unused-function -o $@ src/tests/print_test.c $(LIBS)

test: build/print-test
	build/print-test

install: virtual-bill
	install -Dm755 virtual-bill $(DESTDIR)$(PREFIX)/bin/virtual-bill
	install -Dm644 src/res/virtual-bill.desktop $(DESTDIR)$(PREFIX)/share/applications/virtual-bill.desktop

clean:
	rm -rf virtual-bill build

.PHONY: test install clean
