# GNU IceCat from Guix with its stock settings. Nothing is changed in the browser.
# The profile is kept (/home/app in the rootfs). Downloads: /srv/cr/guix-default-icecat
# The first install downloads ~1 GB (Guix itself) plus IceCat from the substitute servers.
CHROOT_BASE=guix
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=4gb
PIDLIMIT=1024
SECCOMP=no               # IceCat's own content sandbox needs mount/chroot

first_run() {
    install_packages icecat font-dejavu
}

running() {
    guest /usr/bin/env XDG_DATA_DIRS=/var/guix/profiles/apps/share \
        /usr/local/bin/icecat
}
