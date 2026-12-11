#include "daemon.h"

int guest_exec(char *const args[])
{
    pid_t p = fork();
    if (p < 0) die("fork");

    if (!p) {
        if (chroot(root) < 0) die("chroot");
        if (chdir("/") < 0) die("chdir");
        execvp(args[0], args);
        perror(args[0]);
        _exit(127);
    }

    int status;
    if (waitpid(p, &status, 0) < 0) die("waitpid");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

int lifecycle(const char *fn)
{
    char *args[] = {
        "/bin/sh", "-c",
        "init() { :; }\n"
        "first_time() { :; }\n"
        "daemon_exit() { :; }\n"
        ". \"$1\" || exit 1\n"
        "ROOTFS=$2\n"
        "export ROOTFS\n"
        "install_packages() {\n"
        " chroot \"$ROOTFS\" /usr/bin/pacman -Syu --needed --noconfirm \"$@\"\n"
        "}\n"
        "update_packages() {\n"
        " chroot \"$ROOTFS\" /usr/bin/pacman -Syu --noconfirm\n"
        "}\n"
        /* run a command in the guest as the unprivileged user, clean env */
        "guest() {\n"
        " chroot --userspec=1000:1000 \"$ROOTFS\" /usr/bin/env -i -C /home/app"
        " HOME=/home/app USER=app LANG=C.UTF-8"
        " PATH=/usr/local/bin:/usr/bin TERM=\"${TERM:-linux}\""
        " ${DISPLAY:+DISPLAY=\"$DISPLAY\" XAUTHORITY=/home/app/.Xauthority}"
        " \"$@\"\n"
        "}\n"
        "if [ \"$3\" = running ]; then\n"
        " init || exit 1\n"
        "fi\n"
        "\"$3\"",
        "daemon", config, root, (char *)fn, NULL
    };
    return run(args);
}
