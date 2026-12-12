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
#define IMGDIR     "/var/lib/daemon/images"
#define FIFODIR    "/run/daemon"
#define WRAPDIR    "/usr/local/bin/daemon"
#define DAEMON_BIN "/usr/local/sbin/daemon"
#define WRAP_MARK  "# daemon-wrapper"
#define BASEDIR    "/etc/daemon/chrootbase"
#define BASE_EXT   ".chroot_daemon"

#define X11_NO       0
#define X11_YES      1
#define X11_ISOLATED 2   /* own nested X server (Xephyr) for the app */

#define GUEST_UID 1000
#define GUEST_GID 1000

/* all state is on the stack or in these fixed buffers: no malloc anywhere */
extern char root[PATH_MAX];     /* rootfs of the current app */
extern char config[PATH_MAX];   /* its APP.daemon */
extern char appname[NAME_MAX + 1];
extern char selfexe[PATH_MAX];  /* path of this binary */
extern char basefile[PATH_MAX]; /* chrootbase/NAME.chroot_daemon in use */

#define MAXSHARE 8
#define SH_READ  1
#define SH_WRITE 2              /* SH_READ|SH_WRITE = read+write */

struct share {
    char host[PATH_MAX];        /* directory on the host */
    char guest[PATH_MAX];       /* where it appears in the app */
    int  mode;                  /* SH_READ, SH_WRITE or both */
    int  dflt;                  /* default dir under SHAREROOT, auto-created */
};

/* app settings read from the APP.daemon file */
struct cfg {
    int  net;                   /* NETWORK=yes */
    int  x11;                   /* X11=no|yes|isolated */
    int  xdisplay;              /* display number of the isolated X server */
    char xsize[24];             /* X11_SIZE=1280x800, isolated only */
    int  seccomp;               /* SECCOMP=yes (default) */
    int  fifo;                  /* FIFO=yes: command fifo, see daemon send */
    char base[64];              /* CHROOT_BASE=arch (default) */
    char local[PATH_MAX];       /* CHROOT_LOCAL=local tarball or dir (optional) */
    unsigned long long memlimit;/* bytes, 0 = none (MEMLIMIT, default 512mb) */
    unsigned long long pidlimit;/* 0 = none (PIDLIMIT, default 512) */
    double cpulimit;            /* cores, 0 = none (CPULIMIT) */
    int  enc;                   /* ENCRYPTION=yes: rootfs in a LUKS2 image */
    char enckey[PATH_MAX];      /* ENCRYPTION_KEY=keyfile (optional, else ask) */
    unsigned long long encsize; /* ENCRYPTION_SIZE, default 8gb (sparse file) */
    int  nshare;
    struct share share[MAXSHARE];
};

/* util.c */
void die(const char *s);
int  run(char *const args[]);
int  run_quiet(char *const args[]);
int  valid(const char *s);
void paths(const char *app);
int  mkdir_p(const char *path);
void guest_path(char *out, size_t size, const char *name);
int  copy_file(const char *src, const char *dst, mode_t mode, int own);

/* config.c */
struct baseinfo {
    char url[PATH_MAX];         /* BASE_URL or base_url() of the base file */
    char local[PATH_MAX];       /* BASE_LOCAL */
    char subdir[PATH_MAX];         /* BASE_SUBDIR: only this archive dir is used */
    int  strip;                 /* BASE_STRIP: leading path parts to drop */
};
int  cfg_load(struct cfg *c);
int  base_info(struct baseinfo *b);

/* mount.c */
int  enter_ns(int net, int full);
int  mount_guest(const struct cfg *c);
void unmount_guest(void);
void setup_dns(int net);
void setup_xauth(const struct cfg *c);
void xauth_path(char *out, size_t size);
int  share_prepare(const struct share *s);
void fifo_path(char *out, size_t size);

/* isolate.c */
int  cgroup_enter(const struct cfg *c);
void cgroup_leave(void);
int  guest_main(const char *rootfs, char **cmd);

/* xnest.c */
int  xiso_start(struct cfg *c);
void xiso_stop(void);
void xiso_kill(void);

/* guest.c */
int  lifecycle(const char *fn);

/* list.c */
int  list_cmd(const char *what);

/* crypt.c */
int  crypt_prepare(const struct cfg *c, int *fresh); /* create or open */
int  crypt_open(const struct cfg *c);                /* open existing */
int  crypt_mount(void);                              /* mount on root */
void crypt_close(void);                              /* umount + close */
void crypt_destroy(void);                            /* delete the image */
int  crypt_is_open(void);
int  encrypt_key_app(void);

/* app.c */
int  install_app(void);
int  run_app(void);
int  remove_app(void);
int  add_app(const char *src);
int  bin_app(void);
int  enter_app(void);
int  send_app(const char *cmd);
int  share_app(void);

#endif
