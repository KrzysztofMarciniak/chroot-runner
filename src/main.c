#include "cr.h"

static int usage(int err) {
        FILE* o = err ? stderr : stdout;
        fprintf(o, "usage: cr COMMAND [ARG]\n\n");
        fprintf(o,
                "  list [bases|apps|chroots]  show bases, apps and chroots "
                "with locations\n"
                "  add FILE                   add FILE.cr (app) or "
                "FILE.chroot_cr (base)\n"
                "  install APP                create the chroot and run "
                "first_run\n"
                "  run APP                    run the app\n");
        fprintf(o, "  bin APP                    create the command " WRAPDIR
                   "/APP\n"
                   "  send APP CMD...            run CMD in the app (needs "
                   "FIFO=yes)\n"
                   "  enter APP                  root shell in the chroot "
                   "(mounted, with network)\n"
                   "  share APP                  print the app's shared host "
                   "dirs\n");
        fprintf(o,
                "  encrypt-key APP            set/change the passphrase "
                "(ENCRYPTION=yes)\n"
                "  remove APP                 delete the app's chroot and "
                "command\n"
                "  help                       this text\n");
        return err;
}

int main(int argc, char** argv) {
        ssize_t n = readlink("/proc/self/exe", selfexe, sizeof(selfexe) - 1);
        if (n < 0) die("readlink /proc/self/exe");
        selfexe[n] = 0;

        /* internal: run a command inside an app's rootfs (see guest.c) */
        if (argc >= 4 && !strcmp(argv[1], "_guest")) {
                if (getuid() != 0) return 1;
                return guest_main(argv[2], argv + 3);
        }

        if (argc < 2 || !strcmp(argv[1], "help") || !strcmp(argv[1], "-h") ||
            !strcmp(argv[1], "--help"))
                return usage(argc < 2);

        if (!strcmp(argv[1], "list") && argc <= 3)
                return list_cmd(argc == 3 ? argv[2] : NULL);

        if (argc >= 4 && !strcmp(argv[1], "send")) {
                char cmd[4096] = "";
                int i;
                if (getuid() != 0) {
                        fprintf(stderr, "cr: root privileges required\n");
                        return 1;
                }
                paths(argv[2]);
                for (i = 3; i < argc; i++) {
                        if (strlen(cmd) + strlen(argv[i]) + 2 >= sizeof(cmd)) {
                                fprintf(stderr, "cr: command too long\n");
                                return 1;
                        }
                        if (i > 3) strcat(cmd, " ");
                        strcat(cmd, argv[i]);
                }
                return send_app(cmd);
        }

        if (argc != 3) return usage(1);

        if (getuid() != 0) {
                fprintf(stderr, "cr: root privileges required\n");
                return 1;
        }

        if (!strcmp(argv[1], "add")) return add_app(argv[2]);

        paths(argv[2]);

        if (access(config, R_OK)) {
                fprintf(stderr, "cr: missing config: %s\n", config);
                return 1;
        }

        if (!strcmp(argv[1], "install")) return install_app();
        if (!strcmp(argv[1], "run")) return run_app();
        if (!strcmp(argv[1], "remove")) return remove_app();
        if (!strcmp(argv[1], "bin")) return bin_app();
        if (!strcmp(argv[1], "enter")) return enter_app();
        if (!strcmp(argv[1], "share")) return share_app();
        if (!strcmp(argv[1], "encrypt-key")) return encrypt_key_app();

        fprintf(stderr, "cr: unknown command\n");
        return 1;
}
