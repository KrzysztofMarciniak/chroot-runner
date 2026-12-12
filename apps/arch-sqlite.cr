# sqlite3 shell on Arch. Database: /home/app/share/main.db,
# on the host: /srv/cr/arch-sqlite/main.db
CHROOT_BASE=arch
NETWORK=no
SHARE=read+write
MEMLIMIT=256mb

first_run() {
    install_packages sqlite
}

running() {
    guest /usr/bin/sqlite3 /home/app/share/main.db
}
