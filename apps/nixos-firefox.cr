# Firefox from nixpkgs, no distro underneath
CHROOT_BASE=nixos
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=4gb
PIDLIMIT=1024
SECCOMP=no

first_run() { install_packages firefox; }
running()   { guest /usr/local/bin/firefox; }
