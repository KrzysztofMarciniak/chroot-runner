#include <grp.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sched.h>
#include <stddef.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

#include "cr.h"

/* ---------- cgroup v2: memory / pids / cpu limits ---------- */

#define CG_ROOT "/sys/fs/cgroup"

static char cg_leaf[PATH_MAX];
static char cg_orig[PATH_MAX + 32];

static int wr(const char* path, const char* val) {
        int fd = open(path, O_WRONLY);
        if (fd < 0) return -1;
        ssize_t n = write(fd, val, strlen(val));
        close(fd);
        return n < 0 ? -1 : 0;
}

static int wrf(const char* dir, const char* file, const char* val) {
        char p[PATH_MAX];
        snprintf(p, sizeof(p), "%s/%s", dir, file);
        return wr(p, val);
}

int cgroup_enter(const struct cfg* c) {
        char top[] = CG_ROOT "/cr", line[PATH_MAX], v[64];

        if (!c->memlimit && !c->pidlimit && c->cpulimit <= 0) return 0;

        if (access(CG_ROOT "/cgroup.controllers", F_OK)) {
                fprintf(stderr,
                        "cr: warning: no cgroup v2; limits not applied\n");
                return 1;
        }

        /* where we are now, so we can go back and remove our group */
        cg_orig[0] = 0;
        FILE* fp   = fopen("/proc/self/cgroup", "r");
        if (fp) {
                while (fgets(line, sizeof(line), fp))
                        if (!strncmp(line, "0::", 3)) {
                                line[strcspn(line, "\n")] = 0;
                                snprintf(cg_orig, sizeof(cg_orig), "%s%s",
                                         CG_ROOT, line + 3);
                                break;
                        }
                fclose(fp);
        }

        wrf(CG_ROOT, "cgroup.subtree_control", "+memory");
        wrf(CG_ROOT, "cgroup.subtree_control", "+pids");
        wrf(CG_ROOT, "cgroup.subtree_control", "+cpu");
        if (mkdir(top, 0755) && errno != EEXIST) goto fail;
        wrf(top, "cgroup.subtree_control", "+memory");
        wrf(top, "cgroup.subtree_control", "+pids");
        wrf(top, "cgroup.subtree_control", "+cpu");

        snprintf(cg_leaf, sizeof(cg_leaf), "%s/%s", top, appname);
        if (mkdir(cg_leaf, 0755) && errno != EEXIST) goto fail;

        if (c->memlimit) {
                snprintf(v, sizeof(v), "%llu", c->memlimit);
                if (wrf(cg_leaf, "memory.max", v))
                        fprintf(stderr,
                                "cr: warning: memory limit not applied\n");
                wrf(cg_leaf, "memory.swap.max", "0");
                wrf(cg_leaf, "memory.oom.group", "1");
        }
        if (c->pidlimit) {
                snprintf(v, sizeof(v), "%llu", c->pidlimit);
                if (wrf(cg_leaf, "pids.max", v))
                        fprintf(stderr, "cr: warning: pid limit not applied\n");
        }
        if (c->cpulimit > 0) {
                snprintf(v, sizeof(v), "%llu 100000",
                         (unsigned long long)(c->cpulimit * 100000));
                if (wrf(cg_leaf, "cpu.max", v))
                        fprintf(stderr, "cr: warning: cpu limit not applied\n");
        }

        snprintf(v, sizeof(v), "%d", (int)getpid());
        if (wrf(cg_leaf, "cgroup.procs", v)) goto fail;
        return 0;

fail:
        fprintf(stderr,
                "cr: warning: cgroup setup failed (%s); "
                "limits not applied\n",
                strerror(errno));
        cg_leaf[0] = 0;
        return 1;
}

void cgroup_leave(void) {
        char v[32];
        if (!cg_leaf[0]) return;
        snprintf(v, sizeof(v), "%d", (int)getpid());
        if (cg_orig[0])
                wrf(cg_orig, "cgroup.procs", v);
        else
                wrf(CG_ROOT, "cgroup.procs", v);
        rmdir(cg_leaf);
        cg_leaf[0] = 0;
}

/* ---------- seccomp: deny syscalls the app never needs ---------- */

#ifndef SECCOMP_RET_KILL_PROCESS
#define SECCOMP_RET_KILL_PROCESS 0x80000000U
#endif

#ifdef __x86_64__
static const int denied[] = {
    SYS_kexec_load,
    SYS_init_module,
    SYS_finit_module,
    SYS_delete_module,
    SYS_reboot,
    SYS_swapon,
    SYS_swapoff,
    SYS_bpf,
    SYS_perf_event_open,
    SYS_keyctl,
    SYS_add_key,
    SYS_request_key,
    SYS_userfaultfd,
    SYS_acct,
    SYS_iopl,
    SYS_ioperm,
    SYS_settimeofday,
    SYS_clock_settime,
    SYS_adjtimex,
    SYS_clock_adjtime,
    SYS_syslog,
    SYS_open_by_handle_at,
    SYS_mount,
    SYS_umount2,
    SYS_pivot_root,
    SYS_chroot,
    428 /* open_tree */,
    429 /* move_mount */,
    430 /* fsopen */,
    431 /* fsconfig */,
    432 /* fsmount */,
    433 /* fspick */,
    442 /* mount_setattr */,
    320 /* kexec_file_load */,
};
#define NDENIED (int)(sizeof(denied) / sizeof(denied[0]))

static int seccomp_install(void) {
        struct sock_filter f[8 + 2 * NDENIED];
        int n = 0;

        f[n++] = (struct sock_filter)BPF_STMT(
            BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch));
        f[n++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                              AUDIT_ARCH_X86_64, 1, 0);
        f[n++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K,
                                              SECCOMP_RET_KILL_PROCESS);
        f[n++] = (struct sock_filter)BPF_STMT(
            BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr));
        /* x32 syscall numbers have bit 30 set */
        f[n++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K,
                                              0x40000000, 0, 1);
        f[n++] = (struct sock_filter)BPF_STMT(
            BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (ENOSYS & SECCOMP_RET_DATA));
        for (int i = 0; i < NDENIED; i++) {
                f[n++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                                      denied[i], 0, 1);
                f[n++] = (struct sock_filter)BPF_STMT(
                    BPF_RET | BPF_K,
                    SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA));
        }
        f[n++] =
            (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);

        struct sock_fprog prog = {.len = (unsigned short)n, .filter = f};
        return prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog);
}
#else
static int seccomp_install(void) { return 0; }
#endif

/* ---------- the app process ---------- */

/* Runs CMD inside ROOTFS: own mount namespace, pivot_root (the host root is
   unmounted, so there is no chroot escape), all capabilities dropped,
   uid 1000, no_new_privs, seccomp, clean environment. */
int guest_main(const char* rootfs, char** cmd) {
        char term[64], display[64];
        const char *t = getenv("TERM"), *d = getenv("DISPLAY");
        const char* sc = getenv("CR_SECCOMP");

        snprintf(term, sizeof(term), "%s", t ? t : "linux");
        snprintf(display, sizeof(display), "%s", d ? d : "");

        if (unshare(CLONE_NEWNS)) die("unshare");
        if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL))
                die("make-private");
        if (chdir(rootfs)) die("chdir rootfs");
        if (mkdir(".cr-old", 0700) && errno != EEXIST) die("mkdir old root");
        if (syscall(SYS_pivot_root, ".", ".cr-old")) die("pivot_root");
        if (chdir("/")) die("chdir /");
        if (umount2("/.cr-old", MNT_DETACH)) die("umount old root");
        rmdir("/.cr-old");

        for (int cap = 0; cap < 64; cap++)
                if (prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) && errno == EINVAL)
                        break;

        if (setgroups(0, NULL) || setresgid(GUEST_GID, GUEST_GID, GUEST_GID) ||
            setresuid(GUEST_UID, GUEST_UID, GUEST_UID))
                die("drop privileges");
        if (setuid(0) == 0) {
                fprintf(stderr, "cr: privileges not dropped\n");
                return 1;
        }

        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) die("no_new_privs");
        if (!sc || *sc != '0') {
                if (seccomp_install()) die("seccomp");
        }

        clearenv();
        setenv("HOME", "/home/app", 1);
        setenv("USER", "app", 1);
        setenv("LOGNAME", "app", 1);
        setenv("LANG", "C.UTF-8", 1);
        setenv("PATH", "/usr/local/bin:/usr/bin", 1);
        setenv("TERM", term, 1);
        if (display[0]) {
                setenv("DISPLAY", display, 1);
                setenv("XAUTHORITY", "/home/app/.Xauthority", 1);
        }

        if (chdir("/home/app") && chdir("/")) return 1;
        execvp(cmd[0], cmd);
        perror(cmd[0]);
        return 127;
}
