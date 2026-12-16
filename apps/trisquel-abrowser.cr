# Abrowser (Trisquel's free Firefox) on Trisquel
CHROOT_BASE=trisquel
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=2gb
PIDLIMIT=1024
SECCOMP=no

first_run() { install_packages abrowser fonts-dejavu; }
running()   { guest /usr/bin/abrowser; }
