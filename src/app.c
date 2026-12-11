#include "daemon.h"
#include <dirent.h>

static int bootstrap(void)
{
    char archive[PATH_MAX], tmp[PATH_MAX + 8];

    if (mkdir_p(ROOTS) || mkdir_p(CACHE)) die("mkdir");

    snprintf(archive, sizeof(archive), "%s/arch-bootstrap.tar.zst", CACHE);
    snprintf(tmp, sizeof(tmp), "%s.tmp", archive);

    unlink(tmp);

    char *curl[] = {
        "curl", "-fL", "--retry", "5", "--retry-all-errors",
        "-o", tmp, ARCH_URL, NULL
    };

    if (run(curl)) {
        unlink(tmp);
        fprintf(stderr, "daemon: download failed\n");
        return 1;
    }

    char *verify[] = {"tar", "--zstd", "-tf", tmp, NULL};
    if (run(verify)) {
        unlink(tmp);
        fprintf(stderr, "daemon: invalid bootstrap archive\n");
        return 1;
    }

    if (rename(tmp, archive)) die("rename");

    if (mkdir_p(root)) die("rootfs mkdir");

    char *extract[] = {
        "tar", "--zstd", "-xf", archive,
        "-C", root, "--strip-components=1",
        "root.x86_64", NULL
    };

    if (run(extract)) {
        fprintf(stderr, "daemon: extraction failed\n");
        return 1;
    }

    char p[PATH_MAX];
    guest_path(p, sizeof(p), "etc/pacman.d/mirrorlist");

    FILE *fp = fopen(p, "w");
    if (!fp) die("mirrorlist");
    fprintf(fp, "Server = https://geo.mirror.pkgbuild.com/$repo/os/$arch\n");
    fclose(fp);

    return 0;
}

int install_app(void)
{
    char marker[PATH_MAX], pacman[PATH_MAX];
    struct cfg c;
    guest_path(marker, sizeof(marker), ".daemon-installed");
    guest_path(pacman, sizeof(pacman), "usr/bin/pacman");

    if (access(marker, F_OK) == 0) {
        printf("daemon: already installed\n");
        return 0;
    }

    if (access(pacman, X_OK) != 0) {
        if (access(root, F_OK) == 0) {
            fprintf(stderr, "daemon: incomplete rootfs; remove it first\n");
            return 1;
        }
        if (bootstrap()) return 1;
    }

    /* installing needs the network; no x11, no share */
    memset(&c, 0, sizeof(c));
    c.net = 1;
    if (enter_ns(1)) return 1;
    if (mount_guest(&c)) {
        unmount_guest();
        return 1;
    }
    setup_dns(1);

    char *keyinit[] = {"/usr/bin/pacman-key", "--init", NULL};
    char *keypopulate[] = {
        "/usr/bin/pacman-key", "--populate", "archlinux", NULL
    };
    char *useradd[] = {
        "/usr/bin/useradd", "-m", "-u", "1000", "-U", "-s", "/bin/bash",
        "app", NULL
    };
    char *hasuser[] = {"/usr/bin/id", "-u", "app", NULL};

    if (guest_exec(keyinit) || guest_exec(keypopulate) ||
        (guest_exec(hasuser) && guest_exec(useradd))) {
        unmount_guest();
        return 1;
    }

    int status = lifecycle("first_time");
    unmount_guest();

    if (status) return status;

    int fd = open(marker, O_CREAT | O_WRONLY, 0644);
    if (fd < 0) die("marker");
    close(fd);

    return 0;
}

int run_app(void)
{
    char marker[PATH_MAX];
    struct cfg c;
    guest_path(marker, sizeof(marker), ".daemon-installed");

    if (access(marker, F_OK)) {
        fprintf(stderr, "daemon: app not installed\n");
        return 1;
    }

    if (cfg_load(&c)) return 1;
    if (enter_ns(c.net)) return 1;
    if (mount_guest(&c)) {
        unmount_guest();
        return 1;
    }

    setup_dns(c.net);
    if (c.x11) setup_xauth();

    int status = lifecycle("running");
    lifecycle("daemon_exit");

    unmount_guest();
    return status;
}

static int is_wrapper(const char *path)
{
    char buf[256] = "";
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    buf[n] = 0;
    fclose(fp);
    return strstr(buf, WRAP_MARK) != NULL;
}

/* WRAPDIR/APP: typing "firefox" runs "daemon run firefox" */
int bin_app(void)
{
    char p[PATH_MAX];
    if (mkdir_p(WRAPDIR)) { perror(WRAPDIR); return 1; }
    snprintf(p, sizeof(p), "%s/%s", WRAPDIR, appname);

    if (access(p, F_OK) == 0 && !is_wrapper(p)) {
        fprintf(stderr, "daemon: %s exists and is not ours\n", p);
        return 1;
    }
    FILE *fp = fopen(p, "w");
    if (!fp) { perror(p); return 1; }
    fprintf(fp,
        "#!/bin/sh\n" WRAP_MARK "\n"
        "if [ \"$(id -u)\" -eq 0 ]; then\n"
        "    exec " DAEMON_BIN " run %s\n"
        "fi\n"
        "exec sudo env DISPLAY=\"$DISPLAY\" "
        "XAUTHORITY=\"${XAUTHORITY:-$HOME/.Xauthority}\" "
        DAEMON_BIN " run %s\n", appname, appname);
    fclose(fp);
    chmod(p, 0755);
    printf("daemon: command created: %s\n", p);
    return 0;
}

int remove_app(void)
{
    char p[PATH_MAX];
    char *args[] = {"rm", "-rf", "--", root, NULL};

    snprintf(p, sizeof(p), "%s/%s", WRAPDIR, appname);
    if (is_wrapper(p)) unlink(p);
    return run(args);
}

/* prints the host path of the app's share point (created if default) */
int share_app(void)
{
    struct cfg c;
    char p[PATH_MAX];

    if (cfg_load(&c)) return 1;
    share_path(&c, p, sizeof(p));

    struct stat st;
    if (stat(p, &st) && !c.share_dir[0]) {
        if (mkdir_p(p) || chown(p, GUEST_UID, GUEST_GID)) die(p);
    }
    if (!c.share[0])
        fprintf(stderr, "daemon: note: %s has SHARE=no\n", appname);
    printf("%s\n", p);
    return 0;
}

int list_apps(void)
{
    DIR *d = opendir(APPS);
    if (!d) { perror("daemon: " APPS); return 1; }

    struct dirent *e;
    while ((e = readdir(d))) {
        char name[NAME_MAX + 1], marker[PATH_MAX + 64];
        size_t n = strlen(e->d_name);
        if (n <= 7 || strcmp(e->d_name + n - 7, ".daemon")) continue;

        memcpy(name, e->d_name, n - 7);
        name[n - 7] = 0;
        if (!valid(name)) continue;

        snprintf(marker, sizeof(marker), "%s/%s/.daemon-installed",
                 ROOTS, name);
        printf("%-20s %s\n", name,
               access(marker, F_OK) == 0 ? "installed" : "not installed");
    }
    closedir(d);
    return 0;
}

int add_app(const char *src)
{
    const char *base = strrchr(src, '/');
    base = base ? base + 1 : src;

    size_t n = strlen(base);
    char name[NAME_MAX + 1], dst[PATH_MAX];

    if (n <= 7 || n > NAME_MAX || strcmp(base + n - 7, ".daemon")) {
        fprintf(stderr, "daemon: expected a file named APP.daemon\n");
        return 1;
    }
    memcpy(name, base, n - 7);
    name[n - 7] = 0;
    if (!valid(name)) {
        fprintf(stderr, "daemon: invalid application name\n");
        return 1;
    }
    if (mkdir_p(APPS)) die("mkdir " APPS);

    snprintf(dst, sizeof(dst), "%s/%s.daemon", APPS, name);
    if (copy_file(src, dst, 0644, 0)) die(src);
    printf("daemon: added %s\n", name);
    return 0;
}
