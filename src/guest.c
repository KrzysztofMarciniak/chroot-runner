#include "daemon.h"

int lifecycle(const char *fn)
{
    char *args[] = {
        "/bin/sh", "-c",
        "ROOTFS=$2\n"
        "DAEMON=$4\n"
        "export ROOTFS\n"
        "init() { :; }\n"
        "first_time() { :; }\n"
        "daemon_exit() { :; }\n"
        "base_setup() { :; }\n"
        "pkg_install() { echo 'daemon: this base has no package manager' >&2;"
        " return 1; }\n"
        "pkg_update() { pkg_install; }\n"
        /* guest user without useradd, for bases that have no shadow tools */
        "add_guest_user() {\n"
        " mkdir -p \"$ROOTFS/etc\" \"$ROOTFS/home/app\"\n"
        " grep -q '^app:' \"$ROOTFS/etc/group\" 2>/dev/null ||"
        " echo 'app:x:1000:' >> \"$ROOTFS/etc/group\"\n"
        " grep -q '^app:' \"$ROOTFS/etc/passwd\" 2>/dev/null ||"
        " echo 'app:x:1000:1000:app:/home/app:/bin/sh' >> \"$ROOTFS/etc/passwd\"\n"
        " chown 1000:1000 \"$ROOTFS/home/app\"\n"
        "}\n"
        ". \"$5\" || exit 1\n"          /* the chroot base */
        ". \"$1\" || exit 1\n"          /* the app */
        "install_packages() { pkg_install \"$@\"; }\n"
        "update_packages() { pkg_update; }\n"
        /* run a command in the guest: pivot_root, no caps, no_new_privs, seccomp */
        "guest() {\n"
        " \"$DAEMON\" _guest \"$ROOTFS\" \"$@\"\n"
        "}\n"
        "if [ \"$3\" = running ]; then\n"
        " init || exit 1\n"
        "fi\n"
        "\"$3\"",
        "daemon", config, root, (char *)fn, selfexe, basefile, NULL
    };
    return run(args);
}
