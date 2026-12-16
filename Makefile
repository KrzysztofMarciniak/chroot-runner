
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c89 -pedantic -Wdeclaration-after-statement -D_GNU_SOURCE
PREFIX ?= /usr/local

all: cr

SRC := $(wildcard src/*.c)
OBJ := $(SRC:src/%.c=build/%.o)

cr: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

build/%.o: src/%.c src/cr.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

install: cr
	[ ! -f $(DESTDIR)$(PREFIX)/bin/cr ] || rm -f $(DESTDIR)$(PREFIX)/bin/cr
	install -Dm755 cr $(DESTDIR)$(PREFIX)/sbin/cr
	install -d $(DESTDIR)$(PREFIX)/bin/cr
	install -Dm644 profile.sh $(DESTDIR)/etc/profile.d/cr.sh
	install -d /etc/cr/apps
	install -d /var/lib/cr/rootfs
	install -d /var/cache/cr
	install -d /srv/cr
	install -d -m700 /var/lib/cr/images
	install -d /etc/cr/chrootbase
	install -m644 apps/*.cr /etc/cr/apps/
	install -m644 chrootbase/*.chroot_cr /etc/cr/chrootbase/

clean:
	rm -rf cr build

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/sbin/cr
	rm -rf $(DESTDIR)$(PREFIX)/bin/cr
	rm -f $(DESTDIR)/etc/profile.d/cr.sh
	rm -rf /etc/cr
	rm -rf /var/lib/cr
	rm -rf /var/cache/cr

.PHONY: all install clean uninstall

