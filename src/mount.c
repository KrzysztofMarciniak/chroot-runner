#include <net/if.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sysmacros.h>

#include "cr.h"

#define MAXMNT 32

static char mnts[MAXMNT][PATH_MAX];
static int nmnts;

/* private mount namespace; full = also own pid/ipc/uts namespaces (the
   caller must fork next: the child becomes pid 1); net=0 = empty network */
int enter_ns(int net, int full) {
        int fl = CLONE_NEWNS;
        int s;
        struct ifreq ifr;
        if (full) fl |= CLONE_NEWPID | CLONE_NEWIPC | CLONE_NEWUTS;
        if (!net) fl |= CLONE_NEWNET;

        if (unshare(fl)) {
                perror("cr: unshare");
                return 1;
        }
        if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL)) {
                perror("cr: make-private");
                return 1;
        }
        if (net) return 0;

        s = socket(AF_INET, SOCK_DGRAM, 0);
        memset(&ifr, 0, sizeof(ifr));
        strcpy(ifr.ifr_name, "lo");
        if (s >= 0 && ioctl(s, SIOCGIFFLAGS, &ifr) == 0) {
                ifr.ifr_flags |= IFF_UP;
                ioctl(s, SIOCSIFFLAGS, &ifr);
        }
        if (s >= 0) close(s);
        return 0;
}

static int gmount(const char* src, const char* rel, const char* type,
                  unsigned long flags, const char* data) {
        char p[PATH_MAX];
        if (nmnts >= MAXMNT) return -1;
        guest_path(p, sizeof(p), rel);
        mkdir_p(p);
        if (mount(src, p, type, flags, data)) {
                fprintf(stderr, "cr: mount %s: %s\n", rel, strerror(errno));
                return -1;
        }
        strcpy(mnts[nmnts++], p);
        return 0;
}

/* /dev/NAME in the guest: a bind of the host node when that is the real
   device (it cannot be unlinked), else a fresh node, so a damaged host
   /dev cannot break the guest */
static int gdev_node(const char* name, unsigned maj, unsigned min) {
        char host[64], rel[64], p[PATH_MAX];
        struct stat st;
        int fd;

        snprintf(host, sizeof(host), "/dev/%s", name);
        snprintf(rel, sizeof(rel), "dev/%s", name);
        guest_path(p, sizeof(p), rel);

        if (stat(host, &st) == 0 && S_ISCHR(st.st_mode) &&
            st.st_rdev == makedev(maj, min)) {
                if (nmnts >= MAXMNT) return -1;
                fd = open(p, O_CREAT | O_WRONLY, 0666);
                if (fd < 0) return -1;
                close(fd);
                if (mount(host, p, NULL, MS_BIND, NULL)) {
                        fprintf(stderr, "cr: bind %s: %s\n", host,
                                strerror(errno));
                        return -1;
                }
                strcpy(mnts[nmnts++], p);
                return 0;
        }

        fprintf(stderr,
                "cr: warning: host %s is not the device %u:%u; "
                "using a new node (fix it: rm %s; mknod -m 666 %s c %u %u)\n",
                host, maj, min, host, host, maj, min);
        if (mknod(p, S_IFCHR | 0666, makedev(maj, min))) {
                perror(p);
                return -1;
        }
        chmod(p, 0666);
        return 0;
}

/* make sure the host dir exists; default dirs get their owner and mode */
void xauth_path(char* out, size_t size) {
        snprintf(out, size, "%s/%.255s.xauth", FIFODIR, appname);
}

void fifo_path(char* out, size_t size) {
        snprintf(out, size, "%s/%.255s.fifo", FIFODIR, appname);
}

/* host fifo -> /run/cmd.fifo in the app; "cr send" writes into it */
static int mount_fifo(void) {
        char host[PATH_MAX], target[PATH_MAX];
        int fd;

        fifo_path(host, sizeof(host));
        if (mkdir_p(FIFODIR)) {
                perror(FIFODIR);
                return 1;
        }
        unlink(host);
        if (mkfifo(host, 0600) || chown(host, GUEST_UID, GUEST_GID)) {
                perror(host);
                return 1;
        }

        guest_path(target, sizeof(target), "run/cmd.fifo");
        fd = open(target, O_CREAT | O_WRONLY, 0600);
        if (fd < 0) return 1;
        close(fd);
        if (nmnts >= MAXMNT || mount(host, target, NULL, MS_BIND, NULL)) {
                perror("cr: bind fifo");
                return 1;
        }
        strcpy(mnts[nmnts++], target);
        return 0;
}

int share_prepare(const struct share* s) {
        struct stat st;
        if (stat(s->host, &st)) {
                if (!s->dflt) {
                        fprintf(stderr, "cr: share dir missing: %s\n", s->host);
                        return 1;
                }
                if (mkdir_p(s->host)) {
                        perror(s->host);
                        return 1;
                }
        }
        if (s->dflt) {
                if (s->mode == SH_WRITE) {
                        /* drop box: the app can add files but not list the
                         * directory */
                        (void)!chown(s->host, 0, 0);
                        chmod(s->host, 01733);
                } else {
                        (void)!chown(s->host, GUEST_UID, GUEST_GID);
                }
        } else if (s->mode == SH_WRITE) {
                fprintf(stderr,
                        "cr: note: write-only is only enforced for the "
                        "default dir; %s stays readable\n",
                        s->host);
        }
        return 0;
}

/* host dir -> guest path, nosuid/nodev, read-only when mode is read */
static int mount_shares(const struct cfg* c) {
        int i;
        for (i = 0; i < c->nshare; i++) {
                const struct share* s = &c->share[i];
                char target[PATH_MAX];
                unsigned long fl;

                if (share_prepare(s)) return 1;
                if (gmount(s->host, s->guest + 1, NULL, MS_BIND, NULL))
                        return 1;

                guest_path(target, sizeof(target), s->guest + 1);
                fl = MS_BIND | MS_REMOUNT | MS_NOSUID | MS_NODEV;
                if (s->mode == SH_READ) fl |= MS_RDONLY;
                if (mount(NULL, target, NULL, fl, NULL)) {
                        perror("cr: remount share");
                        return 1;
                }
        }
        return 0;
}

int mount_guest(const struct cfg* c) {
        static const struct {
                const char* name;
                unsigned maj, min;
        } nodes[] = {
            {"null", 1, 3},   {"zero", 1, 5},    {"full", 1, 7},
            {"random", 1, 8}, {"urandom", 1, 9}, {"tty", 5, 0},
        };

        char p[PATH_MAX];
        struct stat st;
        size_t i;

        /* make the rootfs a mount point so the guest's /proc/mounts has a "/"
           (pacman's disk-space check needs it; arch-chroot does the same) */
        if (mount(root, root, NULL, MS_BIND, NULL)) {
                perror("cr: bind rootfs");
                return 1;
        }
        strcpy(mnts[nmnts++], root);

        if (gmount("proc", "proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC,
                   NULL))
                return 1;
        if (gmount("sysfs", "sys", "sysfs",
                   MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL))
                return 1;

        /* minimal /dev: host disks and other devices are not visible */
        if (gmount("tmpfs", "dev", "tmpfs", MS_NOSUID, "mode=755,size=1m"))
                return 1;
        for (i = 0; i < sizeof(nodes) / sizeof(nodes[0]); i++)
                if (gdev_node(nodes[i].name, nodes[i].maj, nodes[i].min))
                        return 1;
        if (gmount("devpts", "dev/pts", "devpts", MS_NOSUID | MS_NOEXEC,
                   "newinstance,ptmxmode=0666,mode=620,gid=5"))
                return 1;
        if (gmount("tmpfs", "dev/shm", "tmpfs", MS_NOSUID | MS_NODEV,
                   "mode=1777"))
                return 1;

        guest_path(p, sizeof(p), "dev/ptmx");
        (void)!symlink("pts/ptmx", p);
        guest_path(p, sizeof(p), "dev/fd");
        (void)!symlink("/proc/self/fd", p);
        guest_path(p, sizeof(p), "dev/stdin");
        (void)!symlink("/proc/self/fd/0", p);
        guest_path(p, sizeof(p), "dev/stdout");
        (void)!symlink("/proc/self/fd/1", p);
        guest_path(p, sizeof(p), "dev/stderr");
        (void)!symlink("/proc/self/fd/2", p);

        if (gmount("tmpfs", "run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=755"))
                return 1;
        if (gmount("tmpfs", "tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777"))
                return 1;

        if (c->fifo && mount_fifo()) return 1;

        if (c->x11 == X11_YES &&
            gmount("/tmp/.X11-unix", "tmp/.X11-unix", NULL, MS_BIND, NULL))
                return 1;

        if (c->x11 == X11_ISOLATED) {
                /* only the nested server's socket, never the host display's */
                char host[64], p[PATH_MAX];
                int fd;
                snprintf(host, sizeof(host), "/tmp/.X11-unix/X%d", c->xdisplay);
                guest_path(p, sizeof(p), "tmp/.X11-unix");
                mkdir_p(p);
                snprintf(p + strlen(p), sizeof(p) - strlen(p), "/X%d",
                         c->xdisplay);
                fd = open(p, O_CREAT | O_WRONLY, 0600);
                if (fd < 0) return 1;
                close(fd);
                if (nmnts >= MAXMNT || mount(host, p, NULL, MS_BIND, NULL)) {
                        perror("cr: bind x socket");
                        return 1;
                }
                strcpy(mnts[nmnts++], p);
        }

        /* portage and others refuse to work when this is not a real device */
        guest_path(p, sizeof(p), "dev/null");
        if (stat(p, &st) || !S_ISCHR(st.st_mode)) {
                fprintf(stderr,
                        "cr: %s is not a character device after mounting\n", p);
                return 1;
        }

        return mount_shares(c);
}

void unmount_guest(void) {
        while (nmnts > 0) umount2(mnts[--nmnts], MNT_DETACH);
}

/* the guest gets the host's resolver config as a real file (no symlink) */
void setup_dns(int net) {
        char p[PATH_MAX];
        FILE* fp;
        guest_path(p, sizeof(p), "etc/resolv.conf");
        unlink(p);
        if (net && copy_file("/etc/resolv.conf", p, 0644, 0) == 0) return;
        fp = fopen(p, "w");
        if (fp) fclose(fp);
        if (net)
                fprintf(stderr,
                        "cr: warning: could not copy /etc/resolv.conf\n");
}

void setup_xauth(const struct cfg* c) {
        char src[PATH_MAX], dst[PATH_MAX];

        if (c->x11 == X11_ISOLATED) {
                xauth_path(src, sizeof(src)); /* cookie of the nested server */
        } else {
                const char* x = getenv("XAUTHORITY");
                const char* u = getenv("SUDO_USER");

                if (x && *x)
                        snprintf(src, sizeof(src), "%s", x);
                else if (u && valid(u))
                        snprintf(src, sizeof(src), "/home/%s/.Xauthority", u);
                else
                        return;
        }

        guest_path(dst, sizeof(dst), "home/app/.Xauthority");
        if (copy_file(src, dst, 0600, 1))
                fprintf(stderr, "cr: note: no Xauthority copied (%s)\n", src);
}
