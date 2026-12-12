# A C compiler in a bare rootfs: busybox + zig (zig cc, bundles its own libc).
# `cc` and `c++` work in the shell. Work in /home/app/share
# (host: /srv/cr/minimal-c-compiler). Send commands from the host:
#   cr send minimal-c-compiler cc -o hello hello.c
CHROOT_BASE=minimal
NETWORK=no
SHARE=read+write
FIFO=yes
MEMLIMIT=2gb
PIDLIMIT=256

first_run() {
    # newest release of x86_64-linux from ziglang.org
    url=$(curl -fsSL https://ziglang.org/download/index.json | tr -d ' \n\t' |
        grep -o '"x86_64-linux":{"tarball":"[^"]*"' | grep '/download/' |
        head -1 | cut -d'"' -f6)
    [ -n "$url" ] || { echo "cr: cannot find the zig download" >&2; return 1; }
    fetch_extract "$url" /opt/zig 1 || return 1

    for t in cc:cc c++:c++; do
        printf '#!/bin/sh\nexec /opt/zig/zig %s "$@"\n' "${t%%:*}" \
            > "$ROOTFS/usr/local/bin/${t#*:}"
        chmod 755 "$ROOTFS/usr/local/bin/${t#*:}"
    done
}

running() {
    guest_shell
}
