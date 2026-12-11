#include "daemon.h"
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <sched.h>

#define MAXMNT 32

static char mnts[MAXMNT][PATH_MAX];
static int nmnts;

/* private mount namespace; optionally a private (empty) network namespace */
int enter_ns(int net)
{
    if (unshare(CLONE_NEWNS)) { perror("daemon: unshare mnt"); return 1; }
    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL)) {
        perror("daemon: make-private");
        return 1;
    }
    if (net) return 0;

    if (unshare(CLONE_NEWNET)) { perror("daemon: unshare net"); return 1; }

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strcpy(ifr.ifr_name, "lo");
    if (s >= 0 && ioctl(s, SIOCGIFFLAGS, &ifr) == 0) {
        ifr.ifr_flags |= IFF_UP;
        ioctl(s, SIOCSIFFLAGS, &ifr);
    }
    if (s >= 0) close(s);
    return 0;
}

static int gmount(const char *src, const char *rel, const char *type,
                  unsigned long flags, const char *data)
{
    char p[PATH_MAX];
    if (nmnts >= MAXMNT) return -1;
    guest_path(p, sizeof(p), rel);
    mkdir_p(p);
    if (mount(src, p, type, flags, data)) {
        fprintf(stderr, "daemon: mount %s: %s\n", rel, strerror(errno));
        return -1;
    }
    strcpy(mnts[nmnts++], p);
    return 0;
}

static int gbind_node(const char *host, const char *rel)
{
    char p[PATH_MAX];
    if (nmnts >= MAXMNT) return -1;
    guest_path(p, sizeof(p), rel);
    int fd = open(p, O_CREAT | O_WRONLY, 0666);
    if (fd < 0) return -1;
    close(fd);
    if (mount(host, p, NULL, MS_BIND, NULL)) {
        fprintf(stderr, "daemon: bind %s: %s\n", host, strerror(errno));
        return -1;
    }
    strcpy(mnts[nmnts++], p);
    return 0;
}

int share_path(const struct cfg *c, char *out, size_t size)
{
    if (c->share_dir[0])
        snprintf(out, size, "%s", c->share_dir);
    else
        snprintf(out, size, "%s/%s", SHAREROOT, appname);
    return 0;
}

/* host directory -> /home/app/share, nosuid/nodev, optionally read-only */
static int mount_share(const struct cfg *c)
{
    char host[PATH_MAX], target[PATH_MAX];
    struct stat st;

    share_path(c, host, sizeof(host));
    if (stat(host, &st)) {
        if (c->share_dir[0]) {
            fprintf(stderr, "daemon: share dir missing: %s\n", host);
            return 1;
        }
        if (mkdir_p(host) || chown(host, GUEST_UID, GUEST_GID)) {
            perror(host);
            return 1;
        }
    }

    if (gmount(host, "home/app/share", NULL, MS_BIND, NULL)) return 1;

    guest_path(target, sizeof(target), "home/app/share");
    unsigned long fl = MS_BIND | MS_REMOUNT | MS_NOSUID | MS_NODEV;
    if (!strcmp(c->share, "ro")) fl |= MS_RDONLY;
    if (mount(NULL, target, NULL, fl, NULL)) {
        perror("daemon: remount share");
        return 1;
    }
    return 0;
}

int mount_guest(const struct cfg *c)
{
    static const char *nodes[] = {
        "null", "zero", "full", "random", "urandom", "tty", NULL
    };
    char host[64], rel[64], p[PATH_MAX];

    /* make the rootfs a mount point so the guest's /proc/mounts has a "/"
       (pacman's disk-space check needs it; arch-chroot does the same) */
    if (mount(root, root, NULL, MS_BIND, NULL)) {
        perror("daemon: bind rootfs");
        return 1;
    }
    strcpy(mnts[nmnts++], root);

    if (gmount("proc", "proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL))
        return 1;
    if (gmount("sysfs", "sys", "sysfs",
               MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL))
        return 1;

    /* minimal /dev: host disks and other devices are not visible */
    if (gmount("tmpfs", "dev", "tmpfs", MS_NOSUID, "mode=755,size=1m"))
        return 1;
    for (int i = 0; nodes[i]; i++) {
        snprintf(host, sizeof(host), "/dev/%s", nodes[i]);
        snprintf(rel, sizeof(rel), "dev/%s", nodes[i]);
        if (gbind_node(host, rel)) return 1;
    }
    if (gmount("devpts", "dev/pts", "devpts", MS_NOSUID | MS_NOEXEC,
               "newinstance,ptmxmode=0666,mode=620,gid=5"))
        return 1;
    if (gmount("tmpfs", "dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777"))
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

    if (c->x11 &&
        gmount("/tmp/.X11-unix", "tmp/.X11-unix", NULL, MS_BIND, NULL))
        return 1;

    if (c->share[0] && mount_share(c)) return 1;
    return 0;
}

void unmount_guest(void)
{
    while (nmnts > 0)
        umount2(mnts[--nmnts], MNT_DETACH);
}

/* the guest gets the host's resolver config as a real file (no symlink) */
void setup_dns(int net)
{
    char p[PATH_MAX];
    guest_path(p, sizeof(p), "etc/resolv.conf");
    unlink(p);
    if (net && copy_file("/etc/resolv.conf", p, 0644, 0) == 0)
        return;
    FILE *fp = fopen(p, "w");
    if (fp) fclose(fp);
    if (net)
        fprintf(stderr, "daemon: warning: could not copy /etc/resolv.conf\n");
}

void setup_xauth(void)
{
    char src[PATH_MAX], dst[PATH_MAX];
    const char *x = getenv("XAUTHORITY");
    const char *u = getenv("SUDO_USER");

    if (x && *x) snprintf(src, sizeof(src), "%s", x);
    else if (u && valid(u))
        snprintf(src, sizeof(src), "/home/%s/.Xauthority", u);
    else return;

    guest_path(dst, sizeof(dst), "home/app/.Xauthority");
    if (copy_file(src, dst, 0600, 1))
        fprintf(stderr, "daemon: note: no Xauthority copied (%s)\n", src);
}
