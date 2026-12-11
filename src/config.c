#include "daemon.h"

static void chomp(char *s)
{
    s[strcspn(s, "\r\n")] = 0;
}

/* one shell start reads every setting: the config is sourced once */
int cfg_load(struct cfg *c)
{
    char cmd[PATH_MAX + 256], v[4][PATH_MAX];

    memset(c, 0, sizeof(*c));
    snprintf(cmd, sizeof(cmd),
             ". '%s' >/dev/null 2>&1;"
             " echo \"${NETWORK:-no}\"; echo \"${X11:-no}\";"
             " echo \"${SHARE:-no}\"; echo \"$SHARE_DIR\"", config);

    FILE *fp = popen(cmd, "r");
    if (!fp) die("popen");
    for (int i = 0; i < 4; i++) {
        v[i][0] = 0;
        if (fgets(v[i], sizeof(v[i]), fp)) chomp(v[i]);
    }
    pclose(fp);

    c->net = !strcmp(v[0], "yes");
    c->x11 = !strcmp(v[1], "yes");

    if (!strcmp(v[2], "ro") || !strcmp(v[2], "rw"))
        strcpy(c->share, v[2]);
    else if (strcmp(v[2], "no") && strcmp(v[2], "")) {
        fprintf(stderr, "daemon: SHARE must be no, ro or rw\n");
        return 1;
    }

    snprintf(c->share_dir, sizeof(c->share_dir), "%s", v[3]);
    if (c->share_dir[0] && c->share_dir[0] != '/') {
        fprintf(stderr, "daemon: SHARE_DIR must be an absolute path\n");
        return 1;
    }
    return 0;
}
