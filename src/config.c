#include "cr.h"

#define NLINES 17

static void chomp(char* s) { s[strcspn(s, "\r\n")] = 0; }

/* split "a, b,c" in place; returns count, or -1 if more than max */
static int split(char* s, char* out[], int max) {
        int n = 0;
        char* e;
        while (*s) {
                while (*s == ' ' || *s == '\t' || *s == ',') s++;
                if (!*s) break;
                if (n >= max) return -1;
                out[n++] = s;
                while (*s && *s != ',') s++;
                e = s;
                if (*s) *s++ = 0;
                while (e > out[n - 1] && (e[-1] == ' ' || e[-1] == '\t'))
                        *--e = 0;
        }
        return n;
}

static int mode_of(const char* s) {
        if (!strcmp(s, "read")) return SH_READ;
        if (!strcmp(s, "write")) return SH_WRITE;
        if (!strcmp(s, "read+write") || !strcmp(s, "write+read"))
                return SH_READ | SH_WRITE;
        return -1;
}

/* "512mb", "2g", "1048576", or max/none/0 = no limit */
static int parse_size(const char* s, u64* out) {
        const char* e;
        u64 v, mul = 1;
        if (!strcmp(s, "max") || !strcmp(s, "none") ||
            !strcmp(s, "unlimited")) {
                *out = 0;
                return 0;
        }
        if (u64_parse(s, &v, &e)) return -1;
        while (*e == ' ') e++;
        if (!strcasecmp(e, "k") || !strcasecmp(e, "kb"))
                mul = (u64)1 << 10;
        else if (!strcasecmp(e, "m") || !strcasecmp(e, "mb"))
                mul = (u64)1 << 20;
        else if (!strcasecmp(e, "g") || !strcasecmp(e, "gb"))
                mul = (u64)1 << 30;
        else if (*e)
                return -1;
        *out = v * mul;
        return 0;
}

static int clean_path(char* p, const char* what) {
        size_t n = strlen(p);
        if (p[0] != '/' || strstr(p, "..")) {
                fprintf(stderr,
                        "cr: %s must be an absolute path without '..': %s\n",
                        what, p);
                return -1;
        }
        while (n > 1 && p[n - 1] == '/') p[--n] = 0;
        if (!strcmp(p, "/")) {
                fprintf(stderr, "cr: %s must not be /\n", what);
                return -1;
        }
        return 0;
}

static int load_shares(struct cfg* c, char* smode, char* shost, char* sguest) {
        char *m[MAXSHARE], *h[MAXSHARE], *g[MAXSHARE];
        int nm = split(smode, m, MAXSHARE);
        int nh = split(shost, h, MAXSHARE);
        int ng = split(sguest, g, MAXSHARE);
        int n, i;

        if (nm < 0 || nh < 0 || ng < 0) {
                fprintf(stderr, "cr: at most %d shares\n", MAXSHARE);
                return 1;
        }
        if (nm == 0 || (nm == 1 && !strcmp(m[0], "no"))) return 0;

        n = nh ? nh : 1;
        if (nm != 1 && nm != n) {
                fprintf(stderr, "cr: SHARE needs 1 or %d values\n", n);
                return 1;
        }
        if (ng && ng != n) {
                fprintf(stderr, "cr: SHAREDIR_GUEST needs %d values\n", n);
                return 1;
        }

        for (i = 0; i < n; i++) {
                struct share* s = &c->share[i];
                s->mode         = mode_of(m[nm == 1 ? 0 : i]);
                if (s->mode < 0) {
                        fprintf(
                            stderr,
                            "cr: SHARE must be read, write or read+write\n");
                        return 1;
                }
                if (nh) {
                        snprintf(s->host, sizeof(s->host), "%s", h[i]);
                } else {
                        snprintf(s->host, sizeof(s->host), "%s/%s", SHAREROOT,
                                 appname);
                        s->dflt = 1;
                }
                if (ng)
                        snprintf(s->guest, sizeof(s->guest), "%s", g[i]);
                else if (i == 0)
                        snprintf(s->guest, sizeof(s->guest), "/home/app/share");
                else
                        snprintf(s->guest, sizeof(s->guest),
                                 "/home/app/share%d", i + 1);

                if (clean_path(s->host, "SHAREDIR_HOST") ||
                    clean_path(s->guest, "SHAREDIR_GUEST"))
                        return 1;
        }
        c->nshare = n;
        return 0;
}

/* one shell start reads every setting: the config is sourced once */
int cfg_load(struct cfg* c) {
        char cmd[PATH_MAX + 512], v[NLINES][PATH_MAX];
        FILE* fp;
        int i;
        unsigned xw, xh;
        char junk;
        char* e;
        const char* ce;

        memset(c, 0, sizeof(*c));
        snprintf(cmd, sizeof(cmd),
                 ". '%s' >/dev/null 2>&1;"
                 " echo \"${NETWORK:-no}\"; echo \"${X11:-no}\";"
                 " echo \"$SHARE\"; echo \"$SHAREDIR_HOST\";"
                 " echo \"$SHAREDIR_GUEST\"; echo \"${MEMLIMIT:-512mb}\";"
                 " echo \"${PIDLIMIT:-512}\"; echo \"${CPULIMIT:-0}\";"
                 " echo \"${SECCOMP:-yes}\"; echo \"${CHROOT_BASE:-arch}\";"
                 " echo \"$CHROOT_LOCAL\"; echo \"${FIFO:-no}\";"
                 " echo \"${X11_SIZE:-1280x800}\"; echo \"${ENCRYPTION:-no}\";"
                 " echo \"$ENCRYPTION_KEY\"; echo \"${ENCRYPTION_SIZE:-8gb}\";"
                 " echo \"$FETCHER\"",
                 config);

        fp = popen(cmd, "r");
        if (!fp) die("popen");
        for (i = 0; i < NLINES; i++) {
                v[i][0] = 0;
                if (fgets(v[i], sizeof(v[i]), fp)) chomp(v[i]);
        }
        pclose(fp);

        c->net = !strcmp(v[0], "yes");
        if (!strcmp(v[1], "yes"))
                c->x11 = X11_YES;
        else if (!strcmp(v[1], "isolated"))
                c->x11 = X11_ISOLATED;
        else if (strcmp(v[1], "no") && v[1][0]) {
                fprintf(stderr, "cr: X11 must be yes, isolated or no\n");
                return 1;
        }

        if (sscanf(v[12], "%ux%u%c", &xw, &xh, &junk) != 2 || xw < 320 ||
            xh < 240 || xw > 16384 || xh > 16384) {
                fprintf(stderr, "cr: bad X11_SIZE (use WIDTHxHEIGHT): %s\n",
                        v[12]);
                return 1;
        }
        snprintf(c->xsize, sizeof(c->xsize), "%ux%u", xw, xh);
        c->seccomp = strcmp(v[8], "no") != 0;
        c->fifo    = !strcmp(v[11], "yes");

        if (!strcmp(v[13], "yes"))
                c->enc = 1;
        else if (strcmp(v[13], "no")) {
                fprintf(stderr, "cr: ENCRYPTION must be yes or no\n");
                return 1;
        }
        if (v[14][0] && clean_path(v[14], "ENCRYPTION_KEY")) return 1;
        snprintf(c->enckey, sizeof(c->enckey), "%s", v[14]);
        snprintf(c->fetcher, sizeof(c->fetcher), "%s", v[16]);
        if (parse_size(v[15], &c->encsize) || c->encsize < ((u64)64 << 20)) {
                fprintf(stderr, "cr: bad ENCRYPTION_SIZE (min 64mb): %s\n",
                        v[15]);
                return 1;
        }

        if (load_shares(c, v[2], v[3], v[4])) return 1;

        if (!valid(v[9]) || strlen(v[9]) >= sizeof(c->base)) {
                fprintf(stderr, "cr: bad CHROOT_BASE: %s\n", v[9]);
                return 1;
        }
        strcpy(c->base, v[9]);
        snprintf(basefile, sizeof(basefile), "%s/%s" BASE_EXT, BASEDIR,
                 c->base);
        if (access(basefile, R_OK)) {
                fprintf(stderr, "cr: unknown base %s (missing %s)\n", c->base,
                        basefile);
                return 1;
        }
        if (v[10][0] && clean_path(v[10], "CHROOT_LOCAL")) return 1;
        snprintf(c->local, sizeof(c->local), "%s", v[10]);

        if (parse_size(v[5], &c->memlimit)) {
                fprintf(stderr, "cr: bad MEMLIMIT: %s\n", v[5]);
                return 1;
        }
        if (u64_parse(v[6], &c->pidlimit, &ce) || *ce) {
                fprintf(stderr, "cr: bad PIDLIMIT: %s\n", v[6]);
                return 1;
        }
        c->cpulimit = strtod(v[7], &e);
        if (e == v[7] || *e || c->cpulimit < 0) {
                fprintf(stderr, "cr: bad CPULIMIT: %s\n", v[7]);
                return 1;
        }
        return 0;
}

/* what the base file says about where its rootfs comes from */
int base_info(struct baseinfo* b) {
        char cmd[PATH_MAX + 512], v[4][PATH_MAX];
        FILE* fp;
        int i;

        memset(b, 0, sizeof(*b));
        snprintf(cmd, sizeof(cmd),
                 "base_url() { :; }; . '%s' >/dev/null 2>&1 || exit 1;"
                 " [ -n \"$BASE_URL\" ] || BASE_URL=$(base_url);"
                 " echo \"$BASE_URL\"; echo \"$BASE_LOCAL\";"
                 " echo \"$BASE_SUBDIR\"; echo \"${BASE_STRIP:-0}\"",
                 basefile);

        fp = popen(cmd, "r");
        if (!fp) die("popen");
        for (i = 0; i < 4; i++) {
                v[i][0] = 0;
                if (fgets(v[i], sizeof(v[i]), fp)) chomp(v[i]);
        }
        if (pclose(fp)) {
                fprintf(stderr, "cr: cannot read base %s\n", basefile);
                return 1;
        }

        snprintf(b->url, sizeof(b->url), "%s", v[0]);
        snprintf(b->local, sizeof(b->local), "%s", v[1]);
        snprintf(b->subdir, sizeof(b->subdir), "%s", v[2]);
        b->strip = atoi(v[3]);
        return 0;
}
