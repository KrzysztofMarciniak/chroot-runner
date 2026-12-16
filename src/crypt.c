#include <ctype.h>
#include <dirent.h>
#include <signal.h>

#include "cr.h"

/* ENCRYPTION=yes: the app's rootfs lives in a LUKS2 image file,
   IMGDIR/APP.luks, opened as /dev/mapper/cr-APP and mounted on the
   rootfs path inside the private mount namespace only: the host never sees
   the plaintext tree, and everything is closed again when the command ends.
   cryptsetup asks for the passphrase itself, unless ENCRYPTION_KEY names a
   keyfile. */

static void img_path(char* out, size_t n) {
        snprintf(out, n, "%s/%.255s.luks", IMGDIR, appname);
}

static void map_name(char* out, size_t n) {
        snprintf(out, n, "cr-%.255s", appname);
}

static void map_path(char* out, size_t n) {
        snprintf(out, n, "/dev/mapper/cr-%.255s", appname);
}

int crypt_is_open(void) {
        char mp[PATH_MAX];
        map_path(mp, sizeof(mp));
        return access(mp, F_OK) == 0;
}

void crypt_destroy(void) {
        char img[PATH_MAX];
        img_path(img, sizeof(img));
        unlink(img);
}

/* a missing keyfile is created from /dev/urandom: back it up, without it the
   data is gone */
static int make_keyfile(const char* key) {
        unsigned char buf[64];
        int fd, bad;
        int in = open("/dev/urandom", O_RDONLY);
        if (in < 0 || read(in, buf, sizeof(buf)) != (ssize_t)sizeof(buf)) {
                perror("cr: /dev/urandom");
                if (in >= 0) close(in);
                return 1;
        }
        close(in);
        fd = open(key, O_CREAT | O_EXCL | O_WRONLY, 0400);
        if (fd < 0) {
                perror(key);
                return 1;
        }
        bad = write(fd, buf, sizeof(buf)) != (ssize_t)sizeof(buf);
        close(fd);
        memset(buf, 0, sizeof(buf));
        if (bad) {
                unlink(key);
                perror(key);
                return 1;
        }
        fprintf(stderr, "cr: created keyfile %s (back it up!)\n", key);
        return 0;
}

static int open_mapper(const struct cfg* c) {
        char img[PATH_MAX], name[NAME_MAX + 16];
        char* a[10];
        int n = 0;

        img_path(img, sizeof(img));
        map_name(name, sizeof(name));
        a[n++] = "cryptsetup";
        a[n++] = "open";
        a[n++] = "--type";
        a[n++] = "luks";
        if (c->enckey[0]) {
                a[n++] = "--key-file";
                a[n++] = (char*)c->enckey;
        }
        a[n++] = img;
        a[n++] = name;
        a[n]   = NULL;
        return run(a);
}

static int mkdirs(void) {
        if (mkdir_p(IMGDIR) || mkdir_p(ROOTS) || mkdir_p(root)) {
                perror("cr: mkdir");
                return 1;
        }
        chmod(IMGDIR, 0700);
        return 0;
}

static int busy_check(void) {
        if (crypt_is_open()) {
                fprintf(stderr,
                        "cr: %s is already open (running, or stale: "
                        "cryptsetup close cr-%s)\n",
                        appname, appname);
                return 1;
        }
        return 0;
}

int crypt_open(const struct cfg* c) {
        char img[PATH_MAX];

        img_path(img, sizeof(img));
        if (access(img, F_OK)) {
                fprintf(stderr,
                        "cr: no encrypted chroot yet; run: "
                        "cr install %s\n",
                        appname);
                return 1;
        }
        if (busy_check() || mkdirs()) return 1;
        return open_mapper(c) ? 1 : 0;
}

/* install: open the image, or create it (luksFormat + ext4) when missing */
int crypt_prepare(const struct cfg* c, int* fresh) {
        char img[PATH_MAX], name[NAME_MAX + 16], mp[PATH_MAX], marker[PATH_MAX];
        char* a[12];
        char *mk[6], *cl[4];
        int n = 0, fd;

        *fresh = 0;
        img_path(img, sizeof(img));
        if (!access(img, F_OK)) return crypt_open(c);

        guest_path(marker, sizeof(marker), "etc");
        if (access(marker, F_OK) == 0) {
                fprintf(stderr,
                        "cr: %s is already installed without encryption; "
                        "run: cr remove %s\n",
                        appname, appname);
                return 1;
        }
        if (busy_check() || mkdirs()) return 1;

        if (c->enckey[0] && access(c->enckey, F_OK) && make_keyfile(c->enckey))
                return 1;

        fd = open(img, O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0) {
                perror(img);
                return 1;
        }
        if (ftruncate(fd, (off_t)c->encsize)) {
                perror(img);
                close(fd);
                unlink(img);
                return 1;
        }
        close(fd);

        a[n++] = "cryptsetup";
        a[n++] = "luksFormat";
        a[n++] = "--type";
        a[n++] = "luks2";
        a[n++] = "-q";
        if (c->enckey[0]) {
                a[n++] = "--key-file";
                a[n++] = (char*)c->enckey;
        } else {
                a[n++] = "--verify-passphrase";
        }
        a[n++] = img;
        a[n]   = NULL;
        printf("cr: new encrypted volume for %s: choose a passphrase\n",
               appname);
        if (run(a)) {
                unlink(img);
                return 1;
        }
        *fresh = 1;

        if (open_mapper(c)) {
                unlink(img);
                return 1;
        }

        map_path(mp, sizeof(mp));
        map_name(name, sizeof(name));
        mk[0] = "mkfs.ext4";
        mk[1] = "-q";
        mk[2] = "-L";
        mk[3] = "cr";
        mk[4] = mp;
        mk[5] = NULL;
        if (run(mk)) {
                cl[0] = "cryptsetup";
                cl[1] = "close";
                cl[2] = name;
                cl[3] = NULL;
                run(cl);
                unlink(img);
                return 1;
        }
        return 0;
}

/* call after enter_ns(): the plaintext mount stays private to this namespace */
int crypt_mount(void) {
        char mp[PATH_MAX];
        map_path(mp, sizeof(mp));
        if (mount(mp, root, "ext4", 0, NULL)) {
                fprintf(stderr, "cr: mount %s: %s\n", mp, strerror(errno));
                return 1;
        }
        return 0;
}

static int on_dev(const char* path, dev_t dev) {
        struct stat st;
        return stat(path, &st) == 0 && st.st_dev == dev;
}

/* kill every process that still uses the volume (gpg-agent, dirmngr, ... left
   behind by pacman). A lazily unmounted tree no longer shows in
   /proc/PID/mountinfo, so look at each process's root, cwd, exe and open
   files instead: all of them report the device they live on. */
static void kill_holders(void) {
        char mp[PATH_MAX], path[PATH_MAX], fp[PATH_MAX + 300];
        struct stat st;
        struct dirent *e, *fe;
        int killed = 0, hit, i;
        dev_t dev;
        DIR *d, *f;
        pid_t pid;
        const char* links[3];

        links[0] = "root";
        links[1] = "cwd";
        links[2] = "exe";
        map_path(mp, sizeof(mp));
        if (stat(mp, &st)) return;
        dev = st.st_rdev;

        d = opendir("/proc");
        if (!d) return;
        while ((e = readdir(d))) {
                if (!isdigit((unsigned char)e->d_name[0])) continue;
                pid = (pid_t)atoi(e->d_name);
                if (pid == getpid()) continue;

                hit = 0;
                for (i = 0; i < 3 && !hit; i++) {
                        snprintf(path, sizeof(path), "/proc/%d/%s", (int)pid,
                                 links[i]);
                        hit = on_dev(path, dev);
                }
                if (!hit) {
                        snprintf(path, sizeof(path), "/proc/%d/fd", (int)pid);
                        f = opendir(path);
                        if (f) {
                                while (!hit && (fe = readdir(f))) {
                                        if (fe->d_name[0] == '.') continue;
                                        snprintf(fp, sizeof(fp), "%s/%s", path,
                                                 fe->d_name);
                                        hit = on_dev(fp, dev);
                                }
                                closedir(f);
                        }
                }
                if (hit) {
                        fprintf(stderr, "cr: killing leftover process %d\n",
                                (int)pid);
                        kill(pid, SIGKILL);
                        killed = 1;
                }
        }
        closedir(d);
        if (killed) usleep(300000);
}

void crypt_close(void) {
        char name[NAME_MAX + 16];
        char *cl[4], *df[5];
        int i;

        kill_holders();
        if (umount2(root, 0) && errno == EBUSY) umount2(root, MNT_DETACH);
        map_name(name, sizeof(name));
        cl[0] = "cryptsetup";
        cl[1] = "close";
        cl[2] = name;
        cl[3] = NULL;
        for (i = 0; i < 10; i++) {
                if (run_quiet(cl) == 0 || !crypt_is_open()) return;
                kill_holders();
                usleep(200000);
        }
        df[0] = "cryptsetup";
        df[1] = "close";
        df[2] = "--deferred";
        df[3] = name;
        df[4] = NULL;
        if (run_quiet(df))
                fprintf(stderr, "cr: warning: could not close %s\n", name);
}

/* cr encrypt-key APP: set or change the passphrase of the volume */
int encrypt_key_app(void) {
        struct cfg c;
        char img[PATH_MAX];
        char *add[6], *chg[4];

        if (cfg_load(&c)) return 1;
        if (!c.enc) {
                fprintf(stderr, "cr: %s has no ENCRYPTION=yes\n", appname);
                return 1;
        }
        img_path(img, sizeof(img));
        if (access(img, F_OK)) {
                fprintf(stderr,
                        "cr: no encrypted chroot yet; run: "
                        "cr install %s\n",
                        appname);
                return 1;
        }
        if (c.enckey[0]) {
                /* unlocked by the keyfile: add a passphrase next to it */
                add[0] = "cryptsetup";
                add[1] = "luksAddKey";
                add[2] = "--key-file";
                add[3] = c.enckey;
                add[4] = img;
                add[5] = NULL;
                return run(add);
        }
        chg[0] = "cryptsetup";
        chg[1] = "luksChangeKey";
        chg[2] = img;
        chg[3] = NULL;
        return run(chg);
}
