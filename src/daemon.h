#ifndef DAEMON_H
#define DAEMON_H

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/mount.h>

#define ROOTS      "/var/lib/daemon/rootfs"
#define CACHE      "/var/cache/daemon"
#define APPS       "/etc/daemon/apps"
#define SHAREROOT  "/srv/daemon"
#define WRAPDIR    "/usr/local/bin/daemon"
#define DAEMON_BIN "/usr/local/sbin/daemon"
#define WRAP_MARK  "# daemon-wrapper"
#define ARCH_URL   "https://geo.mirror.pkgbuild.com/iso/latest/archlinux-bootstrap-x86_64.tar.zst"

#define GUEST_UID 1000
#define GUEST_GID 1000

/* all state is on the stack or in these fixed buffers: no malloc anywhere */
extern char root[PATH_MAX];     /* rootfs of the current app */
extern char config[PATH_MAX];   /* its APP.daemon */
extern char appname[NAME_MAX + 1];

/* app settings read from the APP.daemon file */
struct cfg {
    int  net;                   /* NETWORK=yes */
    int  x11;                   /* X11=yes */
    char share[8];              /* SHARE=no|ro|rw */
    char share_dir[PATH_MAX];   /* SHARE_DIR=/abs/path (optional) */
};

/* util.c */
void die(const char *s);
int  run(char *const args[]);
int  valid(const char *s);
void paths(const char *app);
int  mkdir_p(const char *path);
void guest_path(char *out, size_t size, const char *name);
int  copy_file(const char *src, const char *dst, mode_t mode, int own);

/* config.c */
int  cfg_load(struct cfg *c);

/* mount.c */
int  enter_ns(int net);
int  mount_guest(const struct cfg *c);
void unmount_guest(void);
void setup_dns(int net);
void setup_xauth(void);
int  share_path(const struct cfg *c, char *out, size_t size);

/* guest.c */
int  guest_exec(char *const args[]);
int  lifecycle(const char *fn);

/* app.c */
int  install_app(void);
int  run_app(void);
int  remove_app(void);
int  list_apps(void);
int  add_app(const char *src);
int  bin_app(void);
int  share_app(void);

#endif
