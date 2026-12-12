
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c99
PREFIX ?= /usr/local

all: daemon

SRC := $(wildcard src/*.c)
OBJ := $(SRC:src/%.c=build/%.o)

daemon: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

build/%.o: src/%.c src/daemon.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

install: daemon
	[ ! -f $(DESTDIR)$(PREFIX)/bin/daemon ] || rm -f $(DESTDIR)$(PREFIX)/bin/daemon
	install -Dm755 daemon $(DESTDIR)$(PREFIX)/sbin/daemon
	install -d $(DESTDIR)$(PREFIX)/bin/daemon
	install -Dm644 profile.sh $(DESTDIR)/etc/profile.d/daemon.sh
	install -d /etc/daemon/apps
	install -d /var/lib/daemon/rootfs
	install -d /var/cache/daemon
	install -d /srv/daemon
	install -d -m700 /var/lib/daemon/images
	install -d /etc/daemon/chrootbase
	install -m644 apps/*.daemon /etc/daemon/apps/
	install -m644 chrootbase/*.chroot_daemon /etc/daemon/chrootbase/

clean:
	rm -rf daemon build

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/sbin/daemon
	rm -rf $(DESTDIR)$(PREFIX)/bin/daemon
	rm -f $(DESTDIR)/etc/profile.d/daemon.sh
	rm -rf /etc/daemon
	rm -rf /var/lib/daemon
	rm -rf /var/cache/daemon

.PHONY: all install clean uninstall

