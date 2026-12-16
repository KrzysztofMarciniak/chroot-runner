#include "cr.h"

/* The shell side of cr is assembled at run time from short string lines
   (C89 only guarantees string literals of 509 characters). */

#define SHBUF 8192
static char shbuf[SHBUF];

static int add_lines(const char* const* lines) {
        size_t len = strlen(shbuf);
        for (; *lines; lines++) {
                size_t l = strlen(*lines);
                if (len + l >= sizeof(shbuf)) return -1;
                memcpy(shbuf + len, *lines, l + 1);
                len += l;
        }
        return 0;
}

/* Fetching. FETCHER is any command that takes a URL as its last argument and
   writes the body to stdout: FETCHER="curl -fsSL", "wget -qO-", "fetch -qo -",
   "ftp -o -", "busybox wget -qO-", or your own script. When FETCHER is empty,
   a plain HTTP/1.0 GET over bash's /dev/tcp is used (http:// only). */
static const char* const sh_fetch[] = {
    "fetch_tcp() {\n",
    " command -v bash >/dev/null 2>&1 || { echo 'cr: no FETCHER set and no "
    "bash for /dev/tcp' >&2; return 1; }\n",
    " bash -c '\n", "u=$1; n=0\n", "while :; do\n",
    " case $u in http://*) ;; *) echo \"cr: /dev/tcp does http:// only; set "
    "FETCHER for: $u\" >&2; exit 1;; esac\n",
    " h=${u#http://}; p=/${h#*/}; [ \"$p\" = \"/$h\" ] && p=/; h=${h%%/*}\n",
    " port=80; case $h in *:*) port=${h##*:}; h=${h%%:*};; esac\n",
    " exec 3<>/dev/tcp/$h/$port || exit 1\n",
    " printf \"GET %s HTTP/1.0\\r\\nHost: %s\\r\\nUser-Agent: cr\\r\\n\"",
    " \"$p\" \"$h\" >&3\n", " printf \"Connection: close\\r\\n\\r\\n\" >&3\n",
    " IFS= read -r l <&3; l=${l%$'\\r'}; c=${l#* }; c=${c%% *}; loc=\n",
    " while IFS= read -r x <&3; do x=${x%$'\\r'}; [ -z \"$x\" ] && break;\n",
    "  case $x in [Ll]ocation:*) loc=${x#*: };; esac; done\n", " case $c in\n",
    "  200) cat <&3; exit 0;;\n",
    "  301|302|303|307|308) exec 3<&-; n=$((n+1)); [ $n -le 5 ] || exit 1\n",
    "   case $loc in /*) loc=http://$h:$port$loc;; esac; u=$loc;;\n",
    "  *) echo \"cr: GET $u: $l\" >&2; exit 1;;\n", " esac\n", "done\n",
    "' cr \"$1\"\n", "}\n",
    /* fetch_cat URL: the body of URL on stdout */
    "fetch_cat() {\n", " ${FETCHER:-wget -qO-} \"$1\"\n", "fi\n", "}\n",
    /* fetch URL: download once into the cache, print the file path */
    "fetch() {\n", " f=" CACHE "/${1##*/}\n", " if [ ! -s \"$f\" ]; then\n",
    "  mkdir -p " CACHE "\n",
    "  fetch_cat \"$1\" > \"$f.part\" && [ -s \"$f.part\" ] ||"
    " { rm -f \"$f.part\"; return 1; }\n",
    "  mv \"$f.part\" \"$f\"\n", " fi\n", " echo \"$f\"\n", "}\n", NULL};

static const char* const sh_head[] = {
    "ROOTFS=$2\n",
    "CR=$4\n",
    "export ROOTFS\n",
    "init() { :; }\n",
    "first_time() { :; }\n", /* old name, still called */
    "first_run() { first_time; }\n",
    "cr_exit() { :; }\n",
    "base_setup() { :; }\n",
    "base_build() { echo 'cr: base has no download and no builder;"
    " set CHROOT_LOCAL in the app config' >&2; return 1; }\n",
    NULL};

static const char* const sh_mid[] = {
    /* fetch_extract URL DIR [STRIP]: unpack an archive into $ROOTFS/DIR */
    "fetch_extract() {\n", " f=$(fetch \"$1\") || return 1\n",
    " mkdir -p \"$ROOTFS$2\"\n",
    " tar -xf \"$f\" -C \"$ROOTFS$2\" ${3:+--strip-components=$3}\n", "}\n",
    "pkg_install() { echo 'cr: this base has no package manager' >&2;"
    " return 1; }\n",
    "pkg_update() { pkg_install; }\n",
    /* guest user without useradd, for bases that have no shadow tools */
    "add_guest_user() {\n", " mkdir -p \"$ROOTFS/etc\" \"$ROOTFS/home/app\"\n",
    " grep -q '^app:' \"$ROOTFS/etc/group\" 2>/dev/null ||"
    " echo 'app:x:1000:' >> \"$ROOTFS/etc/group\"\n",
    " grep -q '^app:' \"$ROOTFS/etc/passwd\" 2>/dev/null ||"
    " echo 'app:x:1000:1000:app:/home/app:/bin/sh' >> "
    "\"$ROOTFS/etc/passwd\"\n",
    " chown 1000:1000 \"$ROOTFS/home/app\"\n", "}\n",
    ". \"$5\" || exit 1\n", /* the chroot base */
    ". \"$1\" || exit 1\n", /* the app */
    "install_packages() { pkg_install \"$@\"; }\n",
    "update_packages() { pkg_update; }\n", NULL};

static const char* const sh_tail[] = {
    /* run a command in the guest: pivot_root, no caps, no_new_privs,
       seccomp */
    "guest() {\n", " \"$CR\" _guest \"$ROOTFS\" \"$@\"\n", "}\n",
    /* a shell; with FIFO=yes commands from "cr send" run beside it */
    "guest_shell() {\n", " if [ \"$FIFO\" = yes ]; then\n",
    "  guest /bin/sh -c 'while :; do while IFS= read -r l; do"
    " eval \"$l\"; done < /run/cmd.fifo; done' &\n",
    " fi\n", " guest /bin/sh\n", "}\n", "if [ \"$3\" = running ]; then\n",
    " init || exit 1\n", "fi\n", "\"$3\"", NULL};

int lifecycle(const char* fn) {
        shbuf[0] = 0;
        if (add_lines(sh_head) || add_lines(sh_fetch) || add_lines(sh_mid) ||
            add_lines(sh_tail)) {
                fprintf(stderr, "cr: internal: shell script too long\n");
                return 1;
        }
        /* $1 config  $2 rootfs  $3 function  $4 this binary  $5 base file */
        {
                char* full[10];
                full[0] = "/bin/sh";
                full[1] = "-c";
                full[2] = shbuf;
                full[3] = "cr";
                full[4] = config;
                full[5] = root;
                full[6] = (char*)fn;
                full[7] = selfexe;
                full[8] = basefile;
                full[9] = NULL;
                return run(full);
        }
}

/* fetch URL into the file OUT, the way the shell side does it */
int fetch_file(const char* url, const char* out) {
        static const char* const sh_get[] = {
            "fetch_cat \"$1\" > \"$2.part\" && [ -s \"$2.part\" ] &&"
            " mv \"$2.part\" \"$2\" || { rm -f \"$2.part\"; exit 1; }\n",
            NULL};
        char* full[7];

        shbuf[0] = 0;
        if (add_lines(sh_fetch) || add_lines(sh_get)) return 1;
        full[0] = "/bin/sh";
        full[1] = "-c";
        full[2] = shbuf;
        full[3] = "cr";
        full[4] = (char*)url;
        full[5] = (char*)out;
        full[6] = NULL;
        return run(full);
}
