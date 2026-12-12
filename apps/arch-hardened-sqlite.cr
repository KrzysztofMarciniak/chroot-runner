CHROOT_BASE=arch
NETWORK=no
ENCRYPTION=yes
ENCRYPTION_SIZE=2gb
SHARE=read
SHAREDIR_HOST=/srv/cr/arch-hardened-sqlite/in
SHAREDIR_GUEST=/mnt/in
MEMLIMIT=128mb
PIDLIMIT=16
CPULIMIT=1

first_run() {
    install_packages sqlite
}

running() {
    guest /usr/bin/sqlite3 -safe /home/app/main.db
}
