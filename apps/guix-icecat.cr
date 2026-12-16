# GNU IceCat from Guix, no distro underneath
CHROOT_BASE=guix
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=4gb
PIDLIMIT=1024
SECCOMP=no

first_run() { install_packages icecat font-dejavu; }
running()   { guest /usr/local/bin/icecat; }
