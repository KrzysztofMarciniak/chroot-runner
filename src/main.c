#include "daemon.h"

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr,
                "Usage: daemon list\n"
                "       daemon add FILE.daemon\n"
                "       daemon {install|run|remove|bin|share} APP\n");
        return 1;
    }

    if (!strcmp(argv[1], "list") && argc == 2) return list_apps();

    if (argc != 3) {
        fprintf(stderr, "daemon: missing argument\n");
        return 1;
    }

    if (getuid() != 0) {
        fprintf(stderr, "daemon: root privileges required\n");
        return 1;
    }

    if (!strcmp(argv[1], "add")) return add_app(argv[2]);

    paths(argv[2]);

    if (access(config, R_OK)) {
        fprintf(stderr, "daemon: missing config: %s\n", config);
        return 1;
    }

    if (!strcmp(argv[1], "install")) return install_app();
    if (!strcmp(argv[1], "run"))     return run_app();
    if (!strcmp(argv[1], "remove"))  return remove_app();
    if (!strcmp(argv[1], "bin"))     return bin_app();
    if (!strcmp(argv[1], "share"))   return share_app();

    fprintf(stderr, "daemon: unknown command\n");
    return 1;
}
