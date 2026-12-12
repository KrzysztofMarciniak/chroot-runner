# PHP in a bare rootfs: busybox + a static php-cli (static-php-cli builds).
# Work in /home/app/share (host: /srv/cr/minimal-php).
# If the download fails, set PHP_URL to a php-*-cli-linux-x86_64.tar.gz.
CHROOT_BASE=minimal
NETWORK=no
SHARE=read+write
FIFO=yes
MEMLIMIT=512mb
PIDLIMIT=64

first_run() {
    list=https://dl.static-php.dev/static-php-cli/common
    url=${PHP_URL:-}
    if [ -z "$url" ]; then
        name=$(curl -fsSL "$list/?format=json" | tr ',' '\n' |
            grep -o 'php-[0-9.]*-cli-linux-x86_64\.tar\.gz' | sort -uV | tail -1)
        [ -n "$name" ] && url=$list/$name
    fi
    [ -n "$url" ] || { echo "cr: cannot find a php download; set PHP_URL" >&2; return 1; }
    fetch_extract "$url" /usr/local/bin || return 1
    chmod 755 "$ROOTFS/usr/local/bin/php"
}

running() {
    guest_shell
}
