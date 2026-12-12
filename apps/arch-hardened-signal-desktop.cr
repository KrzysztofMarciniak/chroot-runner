# Hardened Signal Desktop on Arch:
#  - its own nested X server (needs Xephyr on the host): no view of your other
#    windows, keystrokes or clipboard
#  - seccomp on, memory/process/cpu limits
#  - attachments you save go into a drop box: the app can add files but not
#    read or list the host dir /srv/cr/arch-hardened-signal-desktop
#    (use SHARE=read+write if you want to send files from the host)
#  - the Signal profile persists in the chroot (/home/app/.config/Signal)
# --no-sandbox: electron's own sandbox needs mount/chroot syscalls, which the
# seccomp filter denies; the app is already sandboxed by cr.
CHROOT_BASE=arch
NETWORK=yes
X11=isolated
SHARE=write
MEMLIMIT=2gb
PIDLIMIT=1024
CPULIMIT=2

first_run() {
    install_packages signal-desktop ttf-dejavu noto-fonts-emoji
}

running() {
    guest /usr/bin/signal-desktop --no-sandbox --disable-gpu --password-store=basic
}

cr_exit() {
    echo "Signal exited"
}
