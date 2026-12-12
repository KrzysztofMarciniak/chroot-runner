# Go in a bare rootfs: busybox + the official Go toolchain (static binaries).
# Work in /home/app/share (host: /srv/cr/minimal-go).
# Modules need the network: set NETWORK=yes.
CHROOT_BASE=minimal
NETWORK=no
SHARE=read+write
FIFO=yes
MEMLIMIT=2gb
PIDLIMIT=256

first_run() {
    ver=$(curl -fsSL 'https://go.dev/VERSION?m=text' | head -1)
    [ -n "$ver" ] || { echo "cr: cannot find the go version" >&2; return 1; }
    fetch_extract "https://go.dev/dl/$ver.linux-amd64.tar.gz" /usr/local || return 1
    ln -sf ../go/bin/go "$ROOTFS/usr/local/bin/go"
    ln -sf ../go/bin/gofmt "$ROOTFS/usr/local/bin/gofmt"
}

running() {
    guest_shell
}
