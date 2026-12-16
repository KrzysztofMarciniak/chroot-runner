#include "cr.h"

char root[PATH_MAX];
char config[PATH_MAX];
char appname[NAME_MAX + 1];
char selfexe[PATH_MAX];
char basefile[PATH_MAX];

void die(const char* s) {
        fprintf(stderr, "cr: %s: %s\n", s, strerror(errno));
        exit(1);
}

int run(char* const args[]) {
        int status;
        pid_t p = fork();
        if (p < 0) die("fork");
        if (!p) {
                execvp(args[0], args);
                perror(args[0]);
                _exit(127);
        }

        if (waitpid(p, &status, 0) < 0) die("waitpid");
        return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* like run(), but the command's stdout is discarded */
int run_quiet(char* const args[]) {
        int status;
        pid_t p = fork();
        if (p < 0) die("fork");
        if (!p) {
                int fd = open("/dev/null", O_WRONLY);
                if (fd >= 0) {
                        dup2(fd, 1);
                        close(fd);
                }
                execvp(args[0], args);
                perror(args[0]);
                _exit(127);
        }

        if (waitpid(p, &status, 0) < 0) die("waitpid");
        return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* decimal digits only: avoids strtoull and printf("%llu") (both C99) */
int u64_parse(const char* s, u64* out, const char** end) {
        u64 v         = 0;
        const char* p = s;
        while (*p >= '0' && *p <= '9') v = v * 10 + (u64)(*p++ - '0');
        if (p == s) return -1;
        *out = v;
        if (end) *end = p;
        return 0;
}

void u64_str(u64 v, char* out, size_t size) {
        char tmp[24];
        int n = 0;
        size_t i;
        do {
                tmp[n++] = (char)('0' + (int)(v % 10));
                v /= 10;
        } while (v && n < (int)sizeof(tmp));
        for (i = 0; i < size - 1 && n > 0; i++) out[i] = tmp[--n];
        out[i] = 0;
}

int valid(const char* s) {
        if (!s || !*s || !strcmp(s, ".") || !strcmp(s, "..")) return 0;
        for (; *s; s++)
                if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
                      (*s >= '0' && *s <= '9') || *s == '-' || *s == '_' ||
                      *s == '.'))
                        return 0;
        return 1;
}

void paths(const char* app) {
        if (!valid(app) || strlen(app) > NAME_MAX) {
                fprintf(stderr, "cr: invalid application name\n");
                exit(1);
        }
        snprintf(appname, sizeof(appname), "%s", app);
        snprintf(root, sizeof(root), "%s/%s", ROOTS, app);
        snprintf(config, sizeof(config), "%s/%s.cr", APPS, app);
}

int mkdir_p(const char* path) {
        char tmp[PATH_MAX];
        char* p;
        if (strlen(path) >= sizeof(tmp)) return -1;
        strcpy(tmp, path);

        for (p = tmp + 1; *p; p++) {
                if (*p == '/') {
                        *p = '\0';
                        if (mkdir(tmp, 0755) && errno != EEXIST) return -1;
                        *p = '/';
                }
        }
        return mkdir(tmp, 0755) && errno != EEXIST ? -1 : 0;
}

void guest_path(char* out, size_t size, const char* name) {
        if (snprintf(out, size, "%s/%s", root, name) >= (int)size) {
                fprintf(stderr, "cr: path too long\n");
                exit(1);
        }
}

int copy_file(const char* src, const char* dst, mode_t mode, int own) {
        char buf[4096];
        size_t n;
        FILE *in, *out;

        in = fopen(src, "r");
        if (!in) return -1;
        unlink(dst);
        out = fopen(dst, "w");
        if (!out) {
                fclose(in);
                return -1;
        }
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
        fclose(in);
        fclose(out);
        chmod(dst, mode);
        if (own && chown(dst, GUEST_UID, GUEST_GID)) return -1;
        return 0;
}
