# Linux build. Needs gcc, pkg-config and the GTK 3 development files.
CFLAGS ?= -O2
ALL_CFLAGS = $(CFLAGS) -D_GNU_SOURCE -Wall -Wextra -Wno-missing-field-initializers -Isrc $(shell pkg-config --cflags gtk+-3.0)
LIBS = src/third_party/qrcodegen/qrcodegen.c $(shell pkg-config --libs gtk+-3.0) -lpthread
SOURCES = $(shell find src -name '*.[ch]')
PREFIX ?= /usr/local
VERSION = $(shell cat VERSION)
ARCH = $(shell dpkg --print-architecture)
DIST = virtual-bill-$(VERSION)-linux-$(shell uname -m)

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

dist: virtual-bill
	rm -rf build/$(DIST) && mkdir -p build/$(DIST) dist
	cp virtual-bill LICENSE.md THIRD_PARTY.txt src/res/virtual-bill.desktop build/$(DIST)
	tar -C build --owner=0 --group=0 -czf dist/$(DIST).tar.gz $(DIST)

# For Debian, Ubuntu and relatives. The libc6 version is that of the release build, see build.yml.
deb: virtual-bill
	mkdir -p build/deb/DEBIAN dist
	$(MAKE) install DESTDIR=build/deb PREFIX=/usr
	install -Dm644 LICENSE.md build/deb/usr/share/doc/virtual-bill/copyright
	install -m644 THIRD_PARTY.txt build/deb/usr/share/doc/virtual-bill/
	printf '%s\n' 'Package: virtual-bill' 'Version: $(VERSION)' 'Architecture: $(ARCH)' \
		'Maintainer: Illya1123 <Illya1123@users.noreply.github.com>' 'Section: utils' 'Priority: optional' \
		'Depends: libc6 (>= 2.36), libgtk-3-0 | libgtk-3-0t64' 'Suggests: cups, usbip | linux-tools-generic, pkexec' \
		'Homepage: https://github.com/Illya1123/virtual-thermal-printer-emulator' \
		'Description: Virtual ESC/POS receipt and TSPL label printer' \
		' Listens on TCP port 9100 like a network printer and shows the bills on screen.' > build/deb/DEBIAN/control
	dpkg-deb --root-owner-group --build build/deb dist/virtual-bill_$(VERSION)_$(ARCH).deb

clean:
	rm -rf virtual-bill build dist

.PHONY: test install dist deb clean
