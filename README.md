# cr (chroot runner)

A small chroot application runner. Each app lives in its own rootfs (Arch,
Gentoo, or your own files) and is described by a short shell script. The app
only sees its own rootfs and the share points you give it, not the host.

## Build and install

    make
    sudo make install      # binary   -> /usr/local/sbin/cr
                           # commands -> /usr/local/bin/cr/ (put on PATH by
                           #             /etc/profile.d/cr.sh; log in again)
                           # apps     -> /etc/cr/apps/
                           # bases    -> /etc/cr/chrootbase/
                           # rootfs   -> /var/lib/cr/rootfs/APP
                           # shares   -> /srv/cr/APP

Needs: a C89 compiler, `wget` (or another `FETCHER`), `tar` (with zstd/xz for
the archives you use), root privileges. Cgroup limits need cgroup v2.

Source layout (`src/`): `main.c` (commands), `app.c` (install, run, remove,
list, add, bin, share), `mount.c` (namespaces, mounts, dns, shares),
`isolate.c` (cgroups, seccomp, the app process), `config.c` (reads APP.cr
and the base), `guest.c` (shell lifecycle), `util.c` (helpers). No heap
allocation: everything is on the stack or in fixed buffers.

## Usage

    cr list [bases|apps|chroots]
                                show bases, apps and chroots with their locations
    cr help                 short usage
    cr add FILE             copy FILE.cr to /etc/cr/apps/ or
                                FILE.chroot_cr to /etc/cr/chrootbase/
    cr install APP          create the rootfs from the app's base, run
                                base_setup and first_run
    cr run APP              run the app
    cr bin APP              create the command /usr/local/bin/cr/APP
    cr send APP CMD...      run CMD inside a running app (needs FIFO=yes)
    cr enter APP            root shell in the chroot, mounted, with network
                                (to inspect or fix an install)
    cr share APP            print the host dirs of the app's share points
    cr encrypt-key APP      set or change the passphrase (ENCRYPTION=yes)
    cr remove APP           delete the app's rootfs and its command

## App config

A config is a shell script named `APP.cr`: settings are variables, the
lifecycle is functions.

    CHROOT_BASE=arch     # arch (default) | gentoo | minimal | your own base
    CHROOT_LOCAL=/path   # use this tarball or directory instead of downloading
    NETWORK=yes          # yes | no (default no): no = loopback only
    X11=no               # no (default) | yes | isolated
    X11_SIZE=1280x800    # window size of the isolated X server
    SHARE=read+write     # read | write | read+write | no (default no)
    SHAREDIR_HOST=/srv/cr/a,/home/you/b     # optional, comma separated
    SHAREDIR_GUEST=/mnt/a,/mnt/b                # optional, comma separated
    MEMLIMIT=512mb       # default 512mb; k, mb, gb; max = unlimited
    PIDLIMIT=512         # default 512 processes; 0 = unlimited
    CPULIMIT=0           # cores, e.g. 1.5; 0 = unlimited (default)
    SECCOMP=yes          # yes (default) | no
    ENCRYPTION=yes       # yes | no (default): rootfs in a LUKS2 image
    ENCRYPTION_KEY=/path # optional keyfile (created if missing); default: ask
    ENCRYPTION_SIZE=8gb  # image size, sparse (default 8gb)
    FIFO=no              # yes: command fifo for "cr send", see below

    first_run() {       # once, at install (network always on, no limits)
        install_packages firefox
    }

    init() { :; }        # optional, before every run

    running() {          # the app itself
        guest /usr/bin/firefox
    }

    cr_exit() { :; } # optional, after every run

Helpers available in the config:

    install_packages PKG...   the base's package manager (pacman, emerge, ...)
    update_packages           update everything in the rootfs
    guest CMD...              run CMD as the unprivileged user `app`
    guest_shell               a shell as `app` (with FIFO=yes it also runs
                              commands sent with `cr send`)
    fetch URL                 download into /var/cache/cr, prints the path
    fetch_extract URL DIR [N] download and unpack into DIR of the rootfs,
                              dropping N leading path parts
    fetch_cat URL             print the body of URL to stdout (uses FETCHER)
    $ROOTFS                   path of the app's rootfs on the host

Package names belong to the base: `firefox` on Arch, `www-client/firefox-bin`
on Gentoo. Examples are in `apps/`.

## Chroot bases

A base decides where the rootfs comes from and how packages are installed.
Bases live in `/etc/cr/chrootbase/NAME.chroot_cr` (sources in
`chrootbase/`) and are selected with `CHROOT_BASE=NAME`.

    arch      Arch Linux bootstrap, pacman
    gentoo    latest Gentoo stage3 (openrc), emerge with binary packages
    minimal   bare: one static busybox, directories, users. No package
              manager, no libc. Apps fetch their own tools (see apps/)
    debian    Debian (debootstrap on the host), apt
    guix      busybox + official Guix binary tarball, guix packages
    nixos     busybox + official Nix tarball (single-user), nixpkgs attributes

Add your own with `cr add mybase.chroot_cr`. A base file is a shell
script:

    BASE_URL=https://example.org/rootfs.tar.xz   # or define base_url() { echo URL; }
    BASE_LOCAL=/path/to/rootfs.tar.zst           # local file or directory instead
    BASE_SUBDIR=root.x86_64                      # only this dir of the archive
    BASE_STRIP=1                                 # path parts to strip

    pkg_install() { chroot "$ROOTFS" /usr/bin/apk add "$@"; }
    pkg_update()  { chroot "$ROOTFS" /usr/bin/apk upgrade; }
    base_setup()  { add_guest_user; }            # once, after extraction

`base_setup` must create the guest user `app` (uid 1000, home /home/app):
use `useradd` inside the rootfs, or the built-in `add_guest_user` when the
rootfs has no shadow tools.

### Local files instead of a download

    CHROOT_BASE=minimal
    CHROOT_LOCAL=/home/you/rootfs.tar.zst     # any tar archive, or a directory

`CHROOT_LOCAL` in the app config wins over `BASE_LOCAL` in the base, which
wins over the download. It works with every base, so a local Arch or Gentoo
tarball is fine. Downloads are cached in `/var/cache/cr`; delete the
file there to fetch a newer one.

## X11

    X11=yes        the app uses your X display (socket + Xauthority)
    X11=isolated   the app gets its own nested X server (Xephyr), shown as one
                   window on your desktop

With `isolated` the app cannot see your other windows, log your keystrokes or
read your clipboard, and your display's socket is not in the chroot. It needs
Xephyr on the host (`xorg-server-xephyr` on Arch, `xserver-xephyr` on Debian)
and a running X session. Copy and paste between the app and your desktop does
not work. Each run uses a fresh cookie; Xephyr's output goes to
`/run/cr/APP.xlog`.

## Command fifo

With `FIFO=yes` the app gets a fifo, `/run/cmd.fifo` inside and
`/run/cr/APP.fifo` on the host. `guest_shell` starts a background shell in
the app that runs every line written to it, next to the normal interactive
shell. Output appears in the terminal of `cr run`.

    cr run minimal-c-compiler                   # terminal 1
    cr send minimal-c-compiler cc -o hello hello.c    # terminal 2
    cr send minimal-c-compiler ./hello
    cr send minimal-c-compiler exit             # ends the background shell

`cr send` fails with a message when the app is not running, or when
nothing reads the fifo. The fifo is owned by uid 1000, so a host user with
that uid can also write to it; the app itself can read it. The fifo is
removed when the app exits.

## Share points

Apps cannot see your files. To pass files in or out, share directories:

    SHARE=read+write
    SHAREDIR_HOST=/srv/cr/firefox,/home/you/docs
    SHAREDIR_GUEST=/mnt/out,/mnt/docs

Each host dir is mounted at its guest path (`nosuid,nodev`). `SHARE` is one
mode for all shares, or one per share (`SHARE=read+write,read`).

    read         read-only mount
    read+write   read and write
    write        a drop box: the app can add files but not list the dir.
                 Enforced for the default dir only; for your own dirs
                 you set the permissions

With only `SHARE` set, one default share is used: host `/srv/cr/APP`
(created for you) at `/home/app/share`. Host dirs of your own must exist;
the guest user is uid 1000, so it needs permission on them for writing.

    cp report.pdf "$(cr share firefox)"/       # host -> app
    ls "$(cr share firefox)"                   # app -> host

## Example: guix-custom-icecat

A privacy-hardened GNU IceCat from Guix with its own DNS server and ad blocking. `guix-default-icecat` is the same browser with stock settings.

    cr add guix.chroot_cr
    cr add guix-custom-icecat.cr
    cr install guix-custom-icecat    # about 1 GB, mostly Guix itself
    cr bin guix-custom-icecat
    ln -s /usr/local/bin/cr/guix-custom-icecat /usr/local/bin/icecat
    icecat

Needs on the host: `tar` with xz, `wget`, root. Add `Xephyr` only if you
switch it to `X11=isolated`.

What it sets up:

- **Base:** `guix` (busybox + the official Guix binary tarball). `icecat` and
  its fonts come from the Guix substitute servers; without them Guix would
  build IceCat from source.
- **Local DNS:** `unbound` runs inside the chroot on `127.77.77.1:53` and ends
  with the app. It blocks the domains of the StevenBlack fakenews-gambling-
  porn-social list plus Google and YouTube (`DNS_BLOCK`), answers blocked
  names with `0.0.0.0`, and sends everything else over DNS-over-TLS to
  LibreDNS no-ads. There is no fallback to plain DNS. The list is refreshed
  when older than 7 days. `LOCAL_DNS=no` uses browser DoH to
  `https://doh.libredns.gr/noads` instead.
- **Add-ons** (from gnuzilla.gnu.org, installed by policy and sideloaded):
  uBlock Origin with extra filter lists, LocalCDN, Dark Background and Light
  Text, Kiwix, Save Page WE. `EXT_LATEST=yes` fetches the newest versions
  from addons.mozilla.org instead of the GNU-vetted files.
- **Browser:** letterboxing and resistFingerprinting, dark theme, HTTPS-only,
  cookie protection, tracking protection. WebGL, geolocation, telemetry,
  autofill, picture-in-picture and web fonts are off. The profile lives in
  tmpfs and is deleted on exit (`PROFILE_DIR=/home/app/profile` keeps it).
- **Start page and bookmarks:** both are generated from the `links()` list in
  the config. The start page (home page, Alt+Home) has a search box, the
  links and a short text about the DNS server and add-ons. New tabs are blank.

Settings at the top of the file: `LOCAL_DNS`, `DNS_ADDR`, `DNS_UPSTREAM`,
`DNS_BLOCKLISTS`, `DNS_BLOCK`, `DNS_ALLOW`, `DNS_REFRESH_DAYS`, `EXT_LATEST`,
`PROFILE_DIR`. A site that does not load may be blocked on purpose: check
the blocklist, then `DNS_ALLOW`. Because `NETWORK=yes` shares the host
network, the DNS server is reachable from the host's loopback only.

## Use cases

**Untrusted browser.** Browse risky sites in a separate rootfs that has no
access to your home directory, ssh keys or browser profile.

    cr add firefox.cr
    cr install firefox
    cr bin firefox
    firefox

**Offline tool for sensitive files.** Convert or edit a file with a program
that has no network at all, so it cannot send the file anywhere.

    NETWORK=no
    SHARE=read+write
    first_run() { install_packages ghostscript imagemagick; }
    running()    { guest /usr/bin/bash; }

**Read-only viewer.** Open documents you do not trust without letting the
viewer change or delete them.

    NETWORK=no
    X11=isolate
    SHARE=read
    SHAREDIR_HOST=/home/you/inbox

**A toolchain without a distro.** `minimal-go` is a rootfs of about 250 MB
with Go and busybox and nothing else: no package manager, no libc, no
network. Build in `/home/app/share`, copy the result out of
`/srv/cr/minimal-go`.

**A different distro for one app.** Software that is easy to get on Gentoo
or needs old libraries gets its own base, and the rest stays on Arch.

**Try software without polluting the host.** Install it in its own rootfs,
delete it with `cr remove APP`.

**Same app, separate identities.** Copy a config under another name for a
second rootfs, for example `firefox-work` and `firefox-personal`.

## Isolation

Every run gets:

- private mount, pid, ipc and uts namespaces; the app sees only its own
  processes, and everything in it is killed when the app exits
- a private, empty network namespace when `NETWORK=no`
- `pivot_root` into the rootfs: the host root is unmounted for the app, so
  there is no chroot escape
- all capabilities dropped, uid 1000, `no_new_privs`, clean environment
- a seccomp filter that denies mount, module loading, bpf, perf, keyctl,
  reboot, clock changes and similar (`SECCOMP=no` turns it off)
- cgroup v2 limits: memory (default 512mb, no swap), processes, cpu
- a minimal `/dev`, tmpfs `/tmp` and `/run`, read-only `/sys`
- a real copy of the host `/etc/resolv.conf` when `NETWORK=yes`
- the X11 socket and Xauthority only when `X11=yes`; with `X11=isolated` only
  the socket of a private nested X server
- only the share points from the host

Not isolated: `X11=yes` lets the app see other X11 clients' windows and
keystrokes (use `X11=isolated`). Installing (`first_run`, `base_setup`) runs as root without
limits, so only install packages you trust. The kernel is shared, so kernel
bugs apply. Not provided: GPU, audio, D-Bus.

## Troubleshooting

**`'/dev/null' is not a character device`** (portage, or cr itself): the
host's `/dev/null` was replaced by a regular file, usually by gpg running in
a chroot that had the host `/dev` bind-mounted (older versions did that).
cr now works around it with a fresh node and prints a warning; fix the
host with `rm /dev/null; mknod -m 666 /dev/null c 1 3`.

**Install failed halfway:** `cr enter APP` opens a root shell in the
chroot with the same mounts and network, to look around or finish by hand.

## License

See LICENSE.

## Encryption at rest

With `ENCRYPTION=yes` the app's rootfs lives in a LUKS2 image,
`/var/lib/cr/images/APP.luks`. `cr install` creates it and asks for a
passphrase; `cr run` and `cr enter` ask for it again. The decrypted
tree is mounted only inside the app's private mount namespace and is closed
when the command ends. `cr encrypt-key APP` changes the passphrase (with
`ENCRYPTION_KEY` set it adds a passphrase next to the keyfile). Needs
`cryptsetup` and `mkfs.ext4` on the host. Shares (`SHAREDIR_HOST`) are not
encrypted. Lose the passphrase or keyfile and the data is gone.

## Fetching

All downloads (base archives, `fetch`, `fetch_extract`, `fetch_cat`) go through
one fetcher. The default is `wget -qO-`. To use something else, set `FETCHER`
in the app config or the environment to any command that takes a URL as its
last argument and prints the body to stdout:

    FETCHER="curl -fsSL"
    FETCHER="fetch -qo -"
    FETCHER="busybox wget -qO-"

Set `FETCHER=` (empty) to use no external tool: cr then does a plain HTTP/1.0
GET over bash's `/dev/tcp` (http only, no https, needs bash).
