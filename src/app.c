#include <signal.h>
#include <sys/prctl.h>

#include "cr.h"

static int bootstrap(const struct cfg* c) {
        struct baseinfo b;
        char archive[PATH_MAX], tmp[PATH_MAX + 8], mark[PATH_MAX];
        char src[PATH_MAX + 4], strip[48];
        char *verify[4], *extract[10], *cp[6], *rm[5];
        const char* local;
        struct stat st;
        int n;

        if (base_info(&b)) return 1;
        if (c->fetcher[0]) setenv("FETCHER", c->fetcher, 1);
        local = c->local[0] ? c->local : b.local;

        if (mkdir_p(ROOTS) || mkdir_p(CACHE)) die("mkdir");
        if (mkdir_p(root)) die("rootfs mkdir");

        if (local[0]) {
                if (stat(local, &st)) {
                        perror(local);
                        return 1;
                }

                if (S_ISDIR(st.st_mode)) {
                        snprintf(src, sizeof(src), "%s/.", local);
                        cp[0] = "cp";
                        cp[1] = "-a";
                        cp[2] = "--";
                        cp[3] = src;
                        cp[4] = root;
                        cp[5] = NULL;
                        if (run(cp)) goto fail;
                        goto done;
                }
                snprintf(archive, sizeof(archive), "%s", local);
        } else {
                if (!b.url[0]) {
                        /* no download: the base builds its rootfs itself */
                        if (lifecycle("base_build")) goto fail;
                        goto done;
                }
                snprintf(archive, sizeof(archive), "%s/%s-bootstrap", CACHE,
                         c->base);
                if (access(archive, F_OK)) {
                        snprintf(tmp, sizeof(tmp), "%s.tmp", archive);
                        unlink(tmp);
                        if (fetch_file(b.url, tmp)) {
                                unlink(tmp);
                                fprintf(stderr, "cr: download failed\n");
                                goto fail;
                        }
                        if (rename(tmp, archive)) die("rename");
                }
        }

        verify[0] = "tar";
        verify[1] = "-tf";
        verify[2] = archive;
        verify[3] = NULL;
        if (run_quiet(verify)) {
                fprintf(stderr, "cr: invalid archive: %s\n", archive);
                goto fail;
        }

        n            = 0;
        extract[n++] = "tar";
        extract[n++] = "-xpf";
        extract[n++] = archive;
        extract[n++] = "-C";
        extract[n++] = root;
        extract[n++] = "--numeric-owner";
        if (b.strip > 0) {
                snprintf(strip, sizeof(strip), "--strip-components=%d",
                         b.strip);
                extract[n++] = strip;
        }
        if (b.subdir[0]) extract[n++] = b.subdir;
        extract[n] = NULL;

        if (run(extract)) {
                fprintf(stderr, "cr: extraction failed\n");
                goto fail;
        }

done:
        guest_path(mark, sizeof(mark), ".cr-extracted");
        close(open(mark, O_CREAT | O_WRONLY, 0644));
        return 0;

fail:
        rm[0] = "rm";
        rm[1] = "-rf";
        rm[2] = "--";
        rm[3] = root;
        rm[4] = NULL;
        run(rm);
        return 1;
}

int install_app(void) {
        char marker[PATH_MAX], extracted[PATH_MAX], etc[PATH_MAX];
        struct cfg c;
        int rc = 1, ns = 0, fresh = 0, wipe = 0, status, fd;

        guest_path(marker, sizeof(marker), ".cr-installed");
        guest_path(extracted, sizeof(extracted), ".cr-extracted");
        guest_path(etc, sizeof(etc), "etc");

        if (cfg_load(&c)) return 1;

        if (c.enc) {
                if (crypt_prepare(&c, &fresh)) return 1;
                if (enter_ns(1, 0) || crypt_mount()) {
                        crypt_close();
                        if (fresh) crypt_destroy();
                        return 1;
                }
                ns = 1;
        }

        if (access(marker, F_OK) == 0) {
                printf("cr: already installed\n");
                rc = 0;
                goto out;
        }

        if (access(extracted, F_OK) && access(etc, F_OK)) {
                if (!c.enc && access(root, F_OK) == 0) {
                        fprintf(stderr,
                                "cr: incomplete rootfs; remove it first\n");
                        goto out;
                }
                if (bootstrap(&c)) {
                        wipe = c.enc;
                        goto out;
                }
        }

        /* installing needs the network; no x11, no shares, no limits */
        c.net    = 1;
        c.x11    = 0;
        c.nshare = 0;
        c.fifo   = 0;
        if (!ns && enter_ns(1, 0)) goto out;
        if (mount_guest(&c)) {
                unmount_guest();
                goto out;
        }
        setup_dns(1);

        status = lifecycle("base_setup");
        if (!status) status = lifecycle("first_run");
        unmount_guest();

        if (status) {
                fprintf(stderr,
                        "cr: install failed; look around with: "
                        "cr enter %s\n",
                        appname);
                rc = status;
                goto out;
        }

        fd = open(marker, O_CREAT | O_WRONLY, 0644);
        if (fd < 0) {
                perror("cr: marker");
                goto out;
        }
        close(fd);
        rc = 0;

out:
        if (c.enc) {
                crypt_close();
                if (wipe) crypt_destroy();
        }
        return rc;
}

/* root shell in the chroot with the same mounts, for fixing and inspecting */
int enter_app(void) {
        char etc[PATH_MAX], bash[PATH_MAX];
        char* with_bash[] = {"chroot", root, "/bin/bash", "-l", NULL};
        char* with_sh[]   = {"chroot", root, "/bin/sh", NULL};
        struct cfg c;
        int status = 1;

        guest_path(etc, sizeof(etc), "etc");
        guest_path(bash, sizeof(bash), "bin/bash");
        if (cfg_load(&c)) return 1;
        if (!c.enc && access(etc, F_OK)) {
                fprintf(stderr, "cr: no chroot yet; run: cr install %s\n",
                        appname);
                return 1;
        }
        if (c.enc && crypt_open(&c)) return 1;

        c.net  = 1;
        c.fifo = 0;
        if (c.x11 == X11_ISOLATED) c.x11 = X11_NO; /* no nested server here */
        if (enter_ns(1, 0)) goto out;
        if (c.enc && crypt_mount()) goto out;
        if (access(etc, F_OK)) {
                fprintf(stderr, "cr: no chroot yet; run: cr install %s\n",
                        appname);
                goto out;
        }
        if (mount_guest(&c)) {
                unmount_guest();
                goto out;
        }
        setup_dns(1);
        if (c.x11) setup_xauth(&c);

        status = run(access(bash, X_OK) == 0 ? with_bash : with_sh);

        unmount_guest();
out:
        if (c.enc) crypt_close();
        return status;
}

static pid_t init_pid;

static void kill_init(int sig) {
        (void)sig;
        if (init_pid > 0) kill(init_pid, SIGKILL);
        xiso_kill();
}

/* pid 1 of the app's pid namespace; when it exits everything else dies */
static void app_init(const struct cfg* c) {
        int status;

        /* X11 cookies are bound to the host name: keep it when X11 is on */
        if (!c->x11) (void)!sethostname(appname, strlen(appname));
        prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
        setenv("CR_SECCOMP", c->seccomp ? "1" : "0", 1);

        if (mount_guest(c)) {
                unmount_guest();
                _exit(1);
        }
        setup_dns(c->net);
        if (c->x11) setup_xauth(c);

        if (c->x11 == X11_ISOLATED) {
                char d[24];
                snprintf(d, sizeof(d), ":%d", c->xdisplay);
                setenv("DISPLAY", d, 1);
        }

        status = lifecycle("running");
        lifecycle("cr_exit");

        unmount_guest();
        _exit(status);
}

/* the part of "run" that lives in the app's namespaces; for ENCRYPTION=yes it
   runs in its own process, because once pid 1 of a pid namespace has died the
   process that unshared it can no longer fork (ENOMEM), and closing the
   volume needs fork+exec */
static int run_inner(struct cfg* c) {
        char marker[PATH_MAX], fifo[PATH_MAX];
        struct sigaction sa;
        int status;

        guest_path(marker, sizeof(marker), ".cr-installed");

        if (c->x11 == X11_ISOLATED && xiso_start(c)) return 1;
        if (enter_ns(c->net, 1) || (c->enc && crypt_mount())) {
                xiso_stop();
                return 1;
        }
        if (c->enc && access(marker, F_OK)) {
                fprintf(stderr, "cr: app not installed\n");
                xiso_stop();
                return 1;
        }
        cgroup_enter(c);

        /* first child after unshare(NEWPID) becomes pid 1 of the new namespace
         */
        init_pid = fork();
        if (init_pid < 0) {
                xiso_stop();
                die("fork");
        }
        if (init_pid == 0) app_init(c);

        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = kill_init;
        sigaction(SIGTERM, &sa, NULL);
        sigaction(SIGHUP, &sa, NULL);
        signal(SIGINT, SIG_IGN); /* ctrl-c goes to the app, not to us */

        while (waitpid(init_pid, &status, 0) < 0)
                if (errno != EINTR) die("waitpid");

        cgroup_leave();
        xiso_stop();
        fifo_path(fifo, sizeof(fifo));
        unlink(fifo);
        return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static pid_t worker;

static void fwd_signal(int sig) {
        if (worker > 0) kill(worker, sig);
}

int run_app(void) {
        char marker[PATH_MAX];
        struct cfg c;
        struct sigaction sa;
        int status;
        guest_path(marker, sizeof(marker), ".cr-installed");

        if (cfg_load(&c)) return 1;
        if (!c.enc) {
                if (access(marker, F_OK)) {
                        fprintf(stderr, "cr: app not installed\n");
                        return 1;
                }
                return run_inner(&c);
        }

        if (crypt_open(&c)) return 1;
        worker = fork();
        if (worker < 0) {
                crypt_close();
                die("fork");
        }
        if (worker == 0) _exit(run_inner(&c));

        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = fwd_signal;
        sigaction(SIGTERM, &sa, NULL);
        sigaction(SIGHUP, &sa, NULL);
        signal(SIGINT, SIG_IGN);

        while (waitpid(worker, &status, 0) < 0)
                if (errno != EINTR) break;
        crypt_close();
        return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static int is_wrapper(const char* path) {
        char buf[256] = "";
        FILE* fp      = fopen(path, "r");
        size_t n;
        if (!fp) return 0;
        n      = fread(buf, 1, sizeof(buf) - 1, fp);
        buf[n] = 0;
        fclose(fp);
        return strstr(buf, WRAP_MARK) != NULL;
}

/* WRAPDIR/APP: typing "firefox" runs "cr run firefox" */
int bin_app(void) {
        char p[PATH_MAX];
        FILE* fp;
        if (mkdir_p(WRAPDIR)) {
                perror(WRAPDIR);
                return 1;
        }
        snprintf(p, sizeof(p), "%s/%s", WRAPDIR, appname);

        if (access(p, F_OK) == 0 && !is_wrapper(p)) {
                fprintf(stderr, "cr: %s exists and is not ours\n", p);
                return 1;
        }
        fp = fopen(p, "w");
        if (!fp) {
                perror(p);
                return 1;
        }
        fprintf(fp,
                "#!/bin/sh\n" WRAP_MARK
                "\n"
                "if [ \"$(id -u)\" -eq 0 ]; then\n"
                "    exec " CR_BIN
                " run %s\n"
                "fi\n"
                "exec sudo env DISPLAY=\"$DISPLAY\" "
                "XAUTHORITY=\"${XAUTHORITY:-$HOME/.Xauthority}\" " CR_BIN
                " run %s\n",
                appname, appname);
        fclose(fp);
        chmod(p, 0755);
        printf("cr: command created: %s\n", p);
        return 0;
}

int remove_app(void) {
        char p[PATH_MAX];
        char* args[] = {"rm", "-rf", "--", root, NULL};

        if (crypt_is_open()) {
                fprintf(stderr,
                        "cr: %s: encrypted volume is open "
                        "(running?)\n",
                        appname);
                return 1;
        }
        snprintf(p, sizeof(p), "%s/%s", WRAPDIR, appname);
        if (is_wrapper(p)) unlink(p);
        crypt_destroy();
        return run(args);
}

/* prints the host dirs of the app's share points, one per line */
int share_app(void) {
        struct cfg c;
        int i;
        if (cfg_load(&c)) return 1;
        if (!c.nshare) {
                fprintf(stderr, "cr: %s has SHARE=no\n", appname);
                return 1;
        }
        for (i = 0; i < c.nshare; i++) {
                if (share_prepare(&c.share[i])) return 1;
                printf("%s\n", c.share[i].host);
        }
        return 0;
}

/* cr send APP CMD...: write a command line into the app's fifo */
int send_app(const char* cmd) {
        char p[PATH_MAX], line[4200];
        int fd, n;

        fifo_path(p, sizeof(p));
        fd = open(p, O_WRONLY | O_NONBLOCK);
        if (fd < 0) {
                if (errno == ENOENT)
                        fprintf(stderr, "cr: %s is not running with FIFO=yes\n",
                                appname);
                else if (errno == ENXIO)
                        fprintf(stderr,
                                "cr: nothing in %s is reading the fifo "
                                "(use guest_shell in running())\n",
                                appname);
                else
                        perror(p);
                return 1;
        }
        n = snprintf(line, sizeof(line), "%s\n", cmd);
        if (write(fd, line, n) != n) {
                perror(p);
                close(fd);
                return 1;
        }
        close(fd);
        return 0;
}

int add_app(const char* src) {
        const char* base = strrchr(src, '/');
        size_t n, el;
        const char *dir, *ext;
        char name[NAME_MAX + 1], dst[PATH_MAX];

        base = base ? base + 1 : src;
        n    = strlen(base);

        if (n > 3 && !strcmp(base + n - 3, ".cr")) {
                dir = APPS;
                ext = ".cr";
        } else if (n > strlen(BASE_EXT) &&
                   !strcmp(base + n - strlen(BASE_EXT), BASE_EXT)) {
                dir = BASEDIR;
                ext = BASE_EXT;
        } else {
                fprintf(stderr, "cr: expected APP.cr or NAME" BASE_EXT "\n");
                return 1;
        }
        el = strlen(ext);
        if (n - el > NAME_MAX) return 1;
        memcpy(name, base, n - el);
        name[n - el] = 0;
        if (!valid(name)) {
                fprintf(stderr, "cr: invalid name\n");
                return 1;
        }
        if (mkdir_p(dir)) die(dir);

        snprintf(dst, sizeof(dst), "%s/%s%s", dir, name, ext);
        if (copy_file(src, dst, 0644, 0)) die(src);
        printf("cr: added %s\n", name);
        return 0;
}
