# Firefox on Arch. Downloads go to the share: /srv/cr/arch-firefox
CHROOT_BASE=arch
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=2gb
PIDLIMIT=1024              # firefox uses many threads
SECCOMP=no                 # firefox's own sandbox needs chroot/mount syscalls

first_run() {
    install_packages firefox ttf-dejavu
}

running() {
    guest /usr/bin/firefox
}

cr_exit() {
    echo "Firefox exited"
}
