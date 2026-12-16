#include "cr.h"

int lifecycle(const char* fn) {
        char* args[] = {
            "/bin/sh",
            "-c",
            "ROOTFS=$2\n"
            "CR=$4\n"
            "export ROOTFS\n"
            "init() { :; }\n"
            "first_time() { :; }\n" /* old name, still called */
            "first_run() { first_time; }\n"
            "cr_exit() { :; }\n"
            "base_setup() { :; }\n"
            "base_build() { echo 'cr: base has no download and no builder;"
            " set CHROOT_LOCAL in the app config' >&2; return 1; }\n"
            /* fetch URL: download once into the cache, print the file path */
            "fetch() {\n"
            " f=" CACHE
            "/${1##*/}\n"
            " if [ ! -s \"$f\" ]; then\n"
            "  mkdir -p " CACHE
            "\n"
            "  curl -fL --progress-bar --retry 3 -o \"$f.part\" \"$1\" || "
            "return 1\n"
            "  mv \"$f.part\" \"$f\"\n"
            " fi\n"
            " echo \"$f\"\n"
            "}\n"
            /* fetch_extract URL DIR [STRIP]: unpack an archive into $ROOTFS/DIR
             */
            "fetch_extract() {\n"
            " f=$(fetch \"$1\") || return 1\n"
            " mkdir -p \"$ROOTFS$2\"\n"
            " tar -xf \"$f\" -C \"$ROOTFS$2\" ${3:+--strip-components=$3}\n"
            "}\n"
            "pkg_install() { echo 'cr: this base has no package manager' >&2;"
            " return 1; }\n"
            "pkg_update() { pkg_install; }\n"
            /* guest user without useradd, for bases that have no shadow tools
             */
            "add_guest_user() {\n"
            " mkdir -p \"$ROOTFS/etc\" \"$ROOTFS/home/app\"\n"
            " grep -q '^app:' \"$ROOTFS/etc/group\" 2>/dev/null ||"
            " echo 'app:x:1000:' >> \"$ROOTFS/etc/group\"\n"
            " grep -q '^app:' \"$ROOTFS/etc/passwd\" 2>/dev/null ||"
            " echo 'app:x:1000:1000:app:/home/app:/bin/sh' >> "
            "\"$ROOTFS/etc/passwd\"\n"
            " chown 1000:1000 \"$ROOTFS/home/app\"\n"
            "}\n"
            ". \"$5\" || exit 1\n" /* the chroot base */
            ". \"$1\" || exit 1\n" /* the app */
            "install_packages() { pkg_install \"$@\"; }\n"
            "update_packages() { pkg_update; }\n"
            /* run a command in the guest: pivot_root, no caps, no_new_privs,
               seccomp */
            "guest() {\n"
            " \"$CR\" _guest \"$ROOTFS\" \"$@\"\n"
            "}\n"
            /* a shell; with FIFO=yes commands from "cr send" run beside it */
            "guest_shell() {\n"
            " if [ \"$FIFO\" = yes ]; then\n"
            "  guest /bin/sh -c 'while :; do while IFS= read -r l; do"
            " eval \"$l\"; done < /run/cmd.fifo; done' &\n"
            " fi\n"
            " guest /bin/sh\n"
            "}\n"
            "if [ \"$3\" = running ]; then\n"
            " init || exit 1\n"
            "fi\n"
            "\"$3\"",
            "cr",
            config,
            root,
            (char*)fn,
            selfexe,
            basefile,
            NULL};
        return run(args);
}
