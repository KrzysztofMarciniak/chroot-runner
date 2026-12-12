NETWORK=no
X11=no

first_run() {
    install_packages busybox
}

running() {
    guest /usr/bin/busybox sh
}

cr_exit() {
    echo "busybox exit"
}
