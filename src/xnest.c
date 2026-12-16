#include <signal.h>
#include <time.h>

#include "cr.h"

/* X11=isolated: the app talks to its own nested X server (Xephyr), which
   shows up as one window on the host display. It cannot see or log the
   host's other windows, keys or clipboard. */

static pid_t xpid;
static char xlog[PATH_MAX];

static void put16(FILE* f, unsigned v) {
        fputc((v >> 8) & 0xff, f);
        fputc(v & 0xff, f);
}

/* an Xauthority file with one MIT-MAGIC-COOKIE-1 for display :N */
static int write_xauth(const char* path, int display) {
        unsigned char cookie[16];
        char host[256], num[16];
        const char* name = "MIT-MAGIC-COOKIE-1";
        FILE *r, *f;
        int fd;

        r = fopen("/dev/urandom", "r");
        if (!r || fread(cookie, 1, sizeof(cookie), r) != sizeof(cookie)) {
                if (r) fclose(r);
                return -1;
        }
        fclose(r);

        if (gethostname(host, sizeof(host))) return -1;
        host[sizeof(host) - 1] = 0;
        snprintf(num, sizeof(num), "%d", display);

        unlink(path);
        fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
        f  = fd < 0 ? NULL : fdopen(fd, "w");
        if (!f) return -1;

        put16(f, 256); /* FamilyLocal */
        put16(f, (unsigned)strlen(host));
        fputs(host, f);
        put16(f, (unsigned)strlen(num));
        fputs(num, f);
        put16(f, (unsigned)strlen(name));
        fputs(name, f);
        put16(f, sizeof(cookie));
        fwrite(cookie, 1, sizeof(cookie), f);
        return fclose(f);
}

static int display_free(int n) {
        char p[64];
        struct stat st;
        snprintf(p, sizeof(p), "/tmp/.X11-unix/X%d", n);
        if (!lstat(p, &st)) return 0;
        snprintf(p, sizeof(p), "/tmp/.X%d-lock", n);
        return lstat(p, &st) != 0;
}

int xiso_start(struct cfg* c) {
        char auth[PATH_MAX], sock[64], disp[16], title[300];
        struct timespec ts;
        int n, i, fd;

        if (!getenv("DISPLAY")) {
                fprintf(stderr,
                        "cr: X11=isolated needs a running X session "
                        "(DISPLAY is not set)\n");
                return 1;
        }
        for (n = 90; n < 190 && !display_free(n); n++);
        if (n >= 190) {
                fprintf(stderr, "cr: no free X display number\n");
                return 1;
        }
        c->xdisplay = n;

        if (mkdir_p(FIFODIR)) die(FIFODIR);
        xauth_path(auth, sizeof(auth));
        if (write_xauth(auth, n)) die(auth);

        snprintf(xlog, sizeof(xlog), "%s/%.255s.xlog", FIFODIR, appname);
        snprintf(disp, sizeof(disp), ":%d", n);
        snprintf(sock, sizeof(sock), "/tmp/.X11-unix/X%d", n);
        snprintf(title, sizeof(title), "%.255s (isolated)", appname);

        xpid = fork();
        if (xpid < 0) die("fork");
        if (!xpid) {
                setsid(); /* ctrl-c in the terminal skips it */
                fd = open(xlog, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (fd >= 0) {
                        dup2(fd, 1);
                        dup2(fd, 2);
                        close(fd);
                }
                execlp("Xephyr", "Xephyr", disp, "-auth", auth, "-screen",
                       c->xsize, "-nolisten", "tcp", "-title", title,
                       (char*)NULL);
                _exit(127);
        }

        /* wait for its socket, up to 10 s */
        ts.tv_sec  = 0;
        ts.tv_nsec = 50 * 1000 * 1000;
        for (i = 0; i < 200; i++) {
                struct stat st;
                int status;

                if (!stat(sock, &st) && S_ISSOCK(st.st_mode)) return 0;
                if (waitpid(xpid, &status, WNOHANG) == xpid) {
                        xpid = 0;
                        fprintf(stderr,
                                WIFEXITED(status) && WEXITSTATUS(status) == 127
                                    ? "cr: Xephyr not found (Arch: "
                                      "xorg-server-xephyr, "
                                      "Debian: xserver-xephyr)\n"
                                    : "cr: Xephyr failed; see %s\n",
                                xlog);
                        unlink(auth);
                        return 1;
                }
                nanosleep(&ts, NULL);
        }
        fprintf(stderr, "cr: Xephyr did not start; see %s\n", xlog);
        xiso_stop();
        return 1;
}

void xiso_kill(void) {
        if (xpid > 0) kill(xpid, SIGTERM);
}

void xiso_stop(void) {
        char p[PATH_MAX];

        if (xpid > 0) {
                kill(xpid, SIGTERM);
                waitpid(xpid, NULL, 0);
                xpid = 0;
        }
        xauth_path(p, sizeof(p));
        unlink(p);
}
