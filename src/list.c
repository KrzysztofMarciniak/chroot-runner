#include <dirent.h>

#include "cr.h"

#define MAXLIST 256
#define PBUF (PATH_MAX + NAME_MAX + 32)

static char names[MAXLIST][NAME_MAX + 1];
static int color;

static int cmp(const void* a, const void* b) { return strcmp(a, b); }

/* sorted names of the NAMEext files in dir (ext NULL: its subdirectories) */
static int collect(const char* dir, const char* ext) {
        int n = 0;
        struct dirent* e;
        DIR* d = opendir(dir);
        if (!d) return 0;

        while (n < MAXLIST && (e = readdir(d))) {
                const char* nm = e->d_name;
                size_t l       = strlen(nm);

                if (nm[0] == '.') continue;
                if (ext) {
                        size_t el = strlen(ext);
                        if (l <= el || strcmp(nm + l - el, ext)) continue;
                        l -= el;
                } else {
                        struct stat st;
                        char p[PBUF];
                        snprintf(p, sizeof(p), "%s/%s", dir, nm);
                        if (stat(p, &st) || !S_ISDIR(st.st_mode)) continue;
                }
                if (l > NAME_MAX) continue;
                memcpy(names[n], nm, l);
                names[n][l] = 0;
                if (valid(names[n])) n++;
        }
        closedir(d);
        qsort(names, n, sizeof(names[0]), cmp);
        return n;
}

static int width(int n, int min) {
        int w = min, i, l;
        for (i = 0; i < n; i++) {
                l = (int)strlen(names[i]);
                if (l > w) w = l;
        }
        return w;
}

static void head(const char* title, const char* dir) {
        if (color)
                printf("\033[1m%s\033[0m  %s\n", title, dir);
        else
                printf("%s  %s\n", title, dir);
}

static void state(const char* s, int ok, int w) {
        if (color)
                printf("\033[%dm%-*s\033[0m", ok ? 32 : 33, w, s);
        else
                printf("%-*s", w, s);
}

/* the CHROOT_BASE an app config names (arch when it names none) */
static void app_base(const char* name, char* out, size_t size) {
        char cmd[PBUF + 64];
        FILE* fp;
        snprintf(
            cmd, sizeof(cmd),
            ". '%s/%.255s.cr' >/dev/null 2>&1; echo \"${CHROOT_BASE:-arch}\"",
            APPS, name);
        out[0] = 0;
        fp     = popen(cmd, "r");
        if (fp) {
                if (fgets(out, (int)size, fp)) out[strcspn(out, "\r\n")] = 0;
                pclose(fp);
        }
        if (!out[0]) snprintf(out, size, "?");
}

static void list_bases(void) {
        int n = collect(BASEDIR, BASE_EXT);
        int w = width(n, 4);
        int i;

        head("BASES", BASEDIR);
        if (!n) {
                printf("  (none)\n\n");
                return;
        }
        printf("  %-*s  %s\n", w, "NAME", "FILE");
        for (i = 0; i < n; i++)
                printf("  %-*s  %s/%s" BASE_EXT "\n", w, names[i], BASEDIR,
                       names[i]);
        printf("\n");
}

static void list_apps(void) {
        int n = collect(APPS, ".cr");
        int w = width(n, 4);
        int i;

        head("APPS", APPS);
        if (!n) {
                printf("  (none)\n\n");
                return;
        }
        printf("  %-*s  %-13s  %-8s  %-*s  %s\n", w, "NAME", "STATE", "BASE",
               (int)(sizeof(WRAPDIR) + w), "COMMAND", "CONFIG");

        for (i = 0; i < n; i++) {
                char p[PBUF], base[64], cmdp[PBUF];
                int inst, enc;

                snprintf(p, sizeof(p), "%s/%.255s/.cr-installed", ROOTS,
                         names[i]);
                inst = access(p, F_OK) == 0;
                snprintf(p, sizeof(p), "%s/%.255s.luks", IMGDIR, names[i]);
                enc = access(p, F_OK) == 0;
                app_base(names[i], base, sizeof(base));

                snprintf(cmdp, sizeof(cmdp), "%s/%.255s", WRAPDIR, names[i]);
                if (access(cmdp, F_OK)) snprintf(cmdp, sizeof(cmdp), "-");

                printf("  %-*s  ", w, names[i]);
                if (enc)
                        state("encrypted", 1, 13);
                else
                        state(inst ? "installed" : "not installed", inst, 13);
                printf("  %-8s  %-*s  %s/%s.cr\n", base,
                       (int)(sizeof(WRAPDIR) + w), cmdp, APPS, names[i]);
        }
        printf("\n");
}

static void list_chroots(void) {
        int n = collect(ROOTS, NULL);
        int w = width(n, 4);
        int i;

        head("CHROOTS", ROOTS);
        if (!n) {
                printf("  (none)\n\n");
                return;
        }
        printf("  %-*s  %-13s  %s\n", w, "NAME", "STATE", "PATH");

        for (i = 0; i < n; i++) {
                char p[PBUF];
                int inst, orphan, enc;

                snprintf(p, sizeof(p), "%s/%.255s/.cr-installed", ROOTS,
                         names[i]);
                inst = access(p, F_OK) == 0;
                snprintf(p, sizeof(p), "%s/%.255s.luks", IMGDIR, names[i]);
                enc = access(p, F_OK) == 0;
                snprintf(p, sizeof(p), "%s/%.255s.cr", APPS, names[i]);
                orphan = access(p, F_OK) != 0;

                printf("  %-*s  ", w, names[i]);
                if (enc)
                        state("encrypted", 1, 13);
                else
                        state(inst ? "installed" : "incomplete", inst, 13);
                printf("  %s/%s%s\n", ROOTS, names[i],
                       orphan ? "  (no app config)" : "");
        }
        printf("\n");
}

int list_cmd(const char* what) {
        color = isatty(1);

        if (!what) {
                list_bases();
                list_apps();
                list_chroots();
        } else if (!strcmp(what, "bases")) {
                list_bases();
        } else if (!strcmp(what, "apps")) {
                list_apps();
        } else if (!strcmp(what, "chroots")) {
                list_chroots();
        } else {
                fprintf(stderr, "cr: list [bases|apps|chroots]\n");
                return 1;
        }
        return 0;
}
