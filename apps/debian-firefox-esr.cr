# Firefox ESR on Debian. Downloads go to /srv/cr/debian-firefox-esr
CHROOT_BASE=debian
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=2gb
PIDLIMIT=1024
SECCOMP=no

first_run() { install_packages firefox-esr fonts-dejavu; }
running()   { guest /usr/bin/firefox-esr; }
