# Tor Browser on Arch, via torbrowser-launcher, in an encrypted volume.
# The launcher downloads and verifies Tor Browser on the first run.
# Downloads go to the share: /srv/cr/arch-torbrowser-launcher
CHROOT_BASE=arch
NETWORK=yes
X11=isolated               # own X server (needs Xephyr on the host)
SHARE=write
MEMLIMIT=2gb
PIDLIMIT=1024              # firefox-based, many threads
CPULIMIT=2
SECCOMP=no                 # its content sandbox needs chroot/mount syscalls
ENCRYPTION=yes
ENCRYPTION_SIZE=4gb        # sparse; rootfs plus Tor Browser needs about 2-3gb

first_run() {
    install_packages torbrowser-launcher ttf-dejavu gtk3 libxt dbus-glib alsa-lib nss
}

running() {
    guest /bin/sh -c 'torbrowser-launcher; sleep 10; while grep -qs "^firefox" /proc/[0-9]*/comm; do sleep 2; done'
}

cr_exit() {
    echo "Tor Browser exited"
}
