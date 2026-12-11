# daemon

A small chroot application runner. Each app lives in its own Arch Linux
rootfs and is described by a short shell script. The app only sees its own
rootfs and an optional share point, not the host filesystem.

## Build and install

    make
    sudo make install      # binary   -> /usr/local/sbin/daemon
                           # commands -> /usr/local/bin/daemon/ (put on PATH by
                           #             /etc/profile.d/daemon.sh; log in again)
                           # configs  -> /etc/daemon/apps/
                           # rootfs   -> /var/lib/daemon/rootfs/APP
                           # shares   -> /srv/daemon/APP

Needs: a C compiler, `curl`, `tar` with zstd support, root privileges.

Source layout (`src/`): `main.c` (commands), `app.c` (install, run, remove,
list, add, bin, share), `mount.c` (namespaces, mounts, dns, share),
`config.c` (reads APP.daemon), `guest.c` (runs things in the rootfs),
`util.c` (helpers). No heap allocation: everything is on the stack or in
fixed buffers.

## Usage

    daemon list                 list known apps and whether they are installed
    daemon add FILE.daemon      copy an app config into /etc/daemon/apps/
    daemon install APP          bootstrap Arch, create the rootfs, run first_time
    daemon run APP              run the app
    daemon bin APP              create the command /usr/local/bin/daemon/APP
    daemon share APP            print the host path of the app's share point
    daemon remove APP           delete the app's rootfs and its command

## App config

A config is a shell script named `APP.daemon`. It declares capabilities with
variables and the lifecycle with functions.

    NETWORK=yes          # yes | no (default no): no = loopback only
    X11=no               # yes | no (default no): yes = X11 socket + Xauthority
    SHARE=no             # no | ro | rw (default no): share point, see below
    SHARE_DIR=/some/dir  # optional host dir for the share point

    first_time() {       # once, at install (network always on)
        install_packages nodejs npm
    }

    init() { :; }        # optional, before every run

    running() {          # the app itself
        guest /usr/bin/myapp
    }

    daemon_exit() {      # optional, after every run
        echo "bye"
    }

Helpers available in the config:

    install_packages PKG...   pacman -Syu --needed inside the rootfs
    update_packages           pacman -Syu inside the rootfs
    guest CMD...              run CMD as the unprivileged user `app`
                              (home /home/app, clean environment)
    $ROOTFS                   path of the app's rootfs on the host

Examples are in `apps/` (`firefox`, `busybox`).

## Share point

Apps cannot see your files. To pass files in or out, give the app a share
point: one host directory mounted at `/home/app/share` inside the app.

    SHARE=rw     app can read and write it
    SHARE=ro     app can only read it
    SHARE=no     nothing is shared (default)

By default the host directory is `/srv/daemon/APP` (created on first use and
owned by uid 1000, the guest user). To share a directory of yours instead,
set `SHARE_DIR=/home/you/Downloads` in the config. It must exist, and for
`rw` the guest user (uid 1000) needs write permission on it. The share is
mounted `nosuid,nodev`. Nothing else on the host is reachable.

    cp report.pdf "$(daemon share firefox)"/       # host -> app
    ls "$(daemon share firefox)"                   # app -> host

## Use cases

**Untrusted browser.** Browse risky sites in a separate rootfs that has no
access to your home directory, ssh keys or browser profile.

    daemon add firefox.daemon
    daemon install firefox
    daemon bin firefox
    firefox                     # NETWORK=yes X11=yes SHARE=rw

Downloads end up in `/srv/daemon/firefox`.

**Offline tool for sensitive files.** Convert, view or edit a file with a
program that has no network at all, so it cannot send the file anywhere.

    NETWORK=no
    SHARE=rw
    first_time() { install_packages ghostscript imagemagick; }
    running()    { guest /usr/bin/bash; }

Put the file in the share, run the app, work on it in `~/share`.

**Read-only viewer.** Open documents you do not trust without letting the
viewer change or delete them.

    NETWORK=no
    X11=yes
    SHARE=ro
    SHARE_DIR=/home/you/inbox

**Try software without polluting the host.** Different library versions,
a tool you only need once, or a build that wants lots of packages. Install
it in its own rootfs and delete it afterwards with `daemon remove APP`.

**Running closed-source apps.** Chat clients, game launchers and similar
programs get their own filesystem and a clean environment (no host
variables, no API keys), only the network and display they are given.

**Same app, separate identities.** Copy a config under another name to get
a second rootfs, for example `firefox-work` and `firefox-personal`, each with
its own profile and share.

## Isolation

Every run gets:

- a private mount namespace (mounts disappear when the app exits)
- a private, empty network namespace when `NETWORK=no`
- a minimal `/dev` (null, zero, full, random, urandom, tty, pts, shm)
- tmpfs `/tmp` and `/run`, read-only `/sys`
- a real copy of the host `/etc/resolv.conf` (when `NETWORK=yes`)
- the X11 socket and Xauthority only when `X11=yes`
- only the share point from the host, and only when `SHARE` is set
- an unprivileged user (`guest`), with the host environment stripped

chroot is not a hard security boundary: code running as root inside can
escape. Use `guest` for the app itself and keep `first_time` for trusted
package installs only. X11 apps can read other X11 clients' windows and
keystrokes; do not treat `X11=yes` as isolated from your desktop.

Not provided: GPU, audio, D-Bus.

## License

See LICENSE.
