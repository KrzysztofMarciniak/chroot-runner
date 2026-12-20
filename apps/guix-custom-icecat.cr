# Privacy-hardened GNU IceCat from Guix:
#  - letterboxing (window size rounding) + resistFingerprinting
#  - add-ons from gnuzilla.gnu.org (GNU-vetted): uBlock Origin, LocalCDN,
#    Dark Background and Light Text; installed by policy from a local file and
#    sideloaded into the profile (EXT_LATEST=yes fetches the newest versions)
#  - bookmarks toolbar and a simple start page (home page), both made from links();
#    bookmarks are imported once per new profile; new tabs are blank, Alt+Home = start page
#  - built-in dark theme
#  - DNS over HTTPS only, https://doh.libredns.gr/noads (no fallback to system DNS)
#  - total cookie protection, tracking protection, HTTPS-only, no telemetry, no
#    prefetching, WebRTC without local IP leaks, no WebGL, no geolocation
#  - profile in tmpfs: everything is gone when the app exits
#    (set PROFILE_DIR=/home/app/profile to keep it)
#  - downloads go into a drop box on the host: /srv/cr/guix-custom-icecat
# Check the add-ons in about:addons and the policy in about:policies.
CHROOT_BASE=guix
NETWORK=yes
X11=yes
SHARE=write
MEMLIMIT=3gb
PIDLIMIT=1024
CPULIMIT=2
SECCOMP=no               # IceCat's own content sandbox needs mount/chroot

PROFILE_DIR=/tmp/profile

# EXT_LATEST=no: the exact xpi files linked on gnuzilla.gnu.org (GNU-vetted, but
# older versions). EXT_LATEST=yes: the newest version from addons.mozilla.org.
EXT_LATEST=no

# Links, one per line: group|title|url. They become the bookmarks toolbar and the
# start page (home page, file:///home/app/start.html). Same group names stay together.
links() {
    cat <<'EOF'
Search|DuckDuckGo|https://duckduckgo.com/
Search|SearXNG|https://searx.be/
Search|FrogFind|https://frogfind.com/
Search|Wiby|https://wiby.me/
This setup|chroot-runner (runs this browser)|https://github.com/KrzysztofMarciniak/chroot-runner
This setup|GNU Guix|https://guix.gnu.org/
This setup|Guix manual|https://guix.gnu.org/manual/
This setup|Guix packages|https://packages.guix.gnu.org/
This setup|GNU IceCat|https://www.gnu.org/software/gnuzilla/
Man pages and docs|POSIX.1-2024|https://pubs.opengroup.org/onlinepubs/9799919799/
Man pages and docs|Linux man pages (man7)|https://man7.org/linux/man-pages/
Man pages and docs|Linux man pages (die.net)|https://linux.die.net/man/
Man pages and docs|FreeBSD man pages|https://man.freebsd.org/
Man pages and docs|OpenBSD man pages|https://man.openbsd.org/
Man pages and docs|C++ reference|https://en.cppreference.com/
Man pages and docs|Bash manual|https://www.gnu.org/software/bash/manual/
Reference|Arch Wiki|https://wiki.archlinux.org/
Reference|Gentoo Wiki|https://wiki.gentoo.org/
Reference|Internet Archive|https://archive.org/
Reference|GNU philosophy|https://www.gnu.org/philosophy/
Wikipedia|English|https://en.wikipedia.org/
Wikipedia|Deutsch|https://de.wikipedia.org/
Wikipedia|Polski|https://pl.wikipedia.org/
Wikipedia|Español|https://es.wikipedia.org/
Wikipedia|Nederlands|https://nl.wikipedia.org/
Wikipedia|Русский|https://ru.wikipedia.org/
Wikipedia|日本語|https://ja.wikipedia.org/
Wikipedia|中文|https://zh.wikipedia.org/
Articles|Unit 42|https://unit42.paloaltonetworks.com/
Articles|The Hacker News|https://thehackernews.com/
Articles|Krebs on Security|https://krebsonsecurity.com/
Articles|LWN.net|https://lwn.net/
Articles|Schneier on Security|https://www.schneier.com/
Privacy|Privacy Guides|https://www.privacyguides.org/
Privacy|EFF Surveillance Self-Defense|https://ssd.eff.org/
Privacy|LibreDNS|https://libredns.gr/
Privacy tests|Cover Your Tracks (EFF)|https://coveryourtracks.eff.org/
Privacy tests|DNS leak test|https://dnsleaktest.com/
Privacy tests|WebRTC leak test|https://browserleaks.com/webrtc
Privacy tests|Ad block test|https://d3ward.github.io/toolz/adblock.html
Extensions|GNU Mozzarella (add-on list)|https://gnuzilla.gnu.org/
Extensions|NoScript|https://gnuzilla.gnu.org/extension.php?id=722
Extensions|I don't care about cookies|https://gnuzilla.gnu.org/extension.php?id=481438
Extensions|I still don't care about cookies|https://gnuzilla.gnu.org/extension.php?id=2766861
Extensions|FoxyProxy Standard|https://gnuzilla.gnu.org/extension.php?id=2464
Extensions|DownThemAll!|https://gnuzilla.gnu.org/extension.php?id=201
Extensions|ClearURLs|https://gnuzilla.gnu.org/extension.php?id=839767
Extensions|Download All Images|https://gnuzilla.gnu.org/extension.php?id=781060
Extensions|Vimium C|https://gnuzilla.gnu.org/extension.php?id=1481317
EOF
}

# gen_pages: write bookmarks.html and start.html from links()
gen_pages() {
    links | awk -F'|' -v bm="$ROOTFS/home/app/bookmarks.html" \
        -v st="$ROOTFS/home/app/start.html" '
    BEGIN {
        print "<!DOCTYPE NETSCAPE-Bookmark-file-1>" > bm
        print "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">" > bm
        print "<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>" > bm
        print " <DT><H3 PERSONAL_TOOLBAR_FOLDER=\"true\">Bookmarks Toolbar</H3>\n <DL><p>" > bm
        print "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">" > st
        print "<title>Start</title>\n<style>" > st
        print "body{background:#1c1b22;color:#fbfbfe;font:16px/1.5 sans-serif;max-width:62rem;margin:3rem auto;padding:0 1rem}" > st
        print "h1{font-size:1.4rem;font-weight:400}h2{font-size:.85rem;text-transform:uppercase;letter-spacing:.08em;color:#9e9ea8;margin:0 0 .3rem}" > st
        print "a{color:#8cb4ff;text-decoration:none}a:hover{text-decoration:underline}" > st
        print "input{width:100%;box-sizing:border-box;padding:.7rem 1rem;margin:0 0 2rem;background:#2b2a33;color:inherit;border:1px solid #52525e;border-radius:6px;font:inherit}" > st
        print "ul{list-style:none;margin:0;padding:0}section{display:inline-block;vertical-align:top;width:15rem;margin:0 1.5rem 1.5rem 0}" > st
        print "</style></head><body>\n<h1>Start</h1>" > st
        print "<form action=\"https://duckduckgo.com/\" method=\"get\"><input name=\"q\" placeholder=\"Search DuckDuckGo\" autofocus></form>" > st
    }
    NF == 3 {
        if ($1 != g) {
            if (g != "") { print "  </DL><p>" > bm; print "</ul></section>" > st }
            g = $1
            print "  <DT><H3>" g "</H3>\n  <DL><p>" > bm
            print "<section><h2>" g "</h2><ul>" > st
        }
        print "   <DT><A HREF=\"" $3 "\">" $2 "</A>" > bm
        print "<li><a href=\"" $3 "\">" $2 "</a></li>" > st
    }
    END {
        if (g != "") { print "  </DL><p>" > bm; print "</ul></section>" > st }
        print " </DL><p>\n</DL><p>" > bm
        print "</body></html>" > st
    }'
}

# get_ext ID AMO_SLUG GNUZILLA_XPI_URL: download an add-on as ID.xpi
get_ext() {
    d=$ROOTFS/home/app/ext
    mkdir -p "$d" || return 1
    url=$3
    [ "$EXT_LATEST" = yes ] &&
        url=https://addons.mozilla.org/firefox/downloads/latest/$2/latest.xpi
    fetch_cat "$url" > "$d/$1.xpi.part" && [ -s "$d/$1.xpi.part" ] &&
        [ "$(head -c2 "$d/$1.xpi.part")" = PK ] &&
        mv "$d/$1.xpi.part" "$d/$1.xpi" ||
        { rm -f "$d/$1.xpi.part"; echo "cr: cannot download $url" >&2; return 1; }
}

first_run() {
    install_packages icecat font-dejavu || return 1
    # uBlock Origin
    get_ext 'uBlock0@raymondhill.net' ublock-origin \
        https://addons.mozilla.org/firefox/downloads/file/4141256/ublock_origin-1.51.0.xpi || return 1
    # LocalCDN
    get_ext '{b86e4813-687a-43e6-ab65-0bde4ab75758}' localcdn-fork-of-decentraleyes \
        https://addons.mozilla.org/firefox/downloads/file/4139291/localcdn_fork_of_decentraleyes-2.6.53.xpi || return 1
    # Dark Background and Light Text
    get_ext 'jid1-QoFqdK4qzUfGWQ@jetpack' dark-background-light-text \
        https://addons.mozilla.org/firefox/downloads/file/3722915/dark_background_light_text-0.7.6.xpi || return 1
    # more add-ons: get_ext '<extension id>' <addons.mozilla.org slug> <xpi url>
    # and add them to ExtensionSettings below

    # policy: force-install from the local file (no network at start)
    for pd in etc/icecat/policies etc/firefox/policies; do
        mkdir -p "$ROOTFS/$pd"
        cat > "$ROOTFS/$pd/policies.json" <<'POLICY'
{"policies":{"ExtensionSettings":{
 "uBlock0@raymondhill.net":{"installation_mode":"force_installed",
  "install_url":"file:///home/app/ext/uBlock0@raymondhill.net.xpi"},
 "{b86e4813-687a-43e6-ab65-0bde4ab75758}":{"installation_mode":"force_installed",
  "install_url":"file:///home/app/ext/{b86e4813-687a-43e6-ab65-0bde4ab75758}.xpi"},
 "jid1-QoFqdK4qzUfGWQ@jetpack":{"installation_mode":"force_installed",
  "install_url":"file:///home/app/ext/jid1-QoFqdK4qzUfGWQ@jetpack.xpi"}}}}
POLICY
    done

    # bookmarks + start page, generated from links()
    gen_pages || return 1

    cat > "$ROOTFS/home/app/custom-user.js" <<'PREFS'
// letterboxing
user_pref("privacy.resistFingerprinting", true);
user_pref("privacy.resistFingerprinting.letterboxing", true);
// dark theme
user_pref("extensions.activeThemeID", "firefox-compact-dark@mozilla.org");
user_pref("browser.theme.toolbar-theme", 0);
user_pref("browser.theme.content-theme", 0);
user_pref("ui.systemUsesDarkTheme", 1);
// add-ons dropped into the profile are enabled without a prompt
user_pref("extensions.autoDisableScopes", 0);
user_pref("extensions.enabledScopes", 15);
// DNS over HTTPS only
user_pref("network.trr.mode", 3);
user_pref("network.trr.uri", "https://doh.libredns.gr/noads");
user_pref("network.trr.custom_uri", "https://doh.libredns.gr/noads");
user_pref("network.trr.confirmationNS", "skip");
user_pref("doh-rollout.disable-heuristics", true);
// tracking, cookies, https
user_pref("network.cookie.cookieBehavior", 5);
user_pref("privacy.trackingprotection.enabled", true);
user_pref("privacy.trackingprotection.socialtracking.enabled", true);
user_pref("privacy.trackingprotection.fingerprinting.enabled", true);
user_pref("privacy.trackingprotection.cryptomining.enabled", true);
user_pref("privacy.globalprivacycontrol.enabled", true);
user_pref("dom.security.https_only_mode", true);
user_pref("network.http.referer.XOriginTrimmingPolicy", 2);
// no leaks: WebRTC, geolocation, WebGL, pings, prefetching
user_pref("media.peerconnection.ice.default_address_only", true);
user_pref("media.peerconnection.ice.no_host", true);
user_pref("geo.enabled", false);
user_pref("webgl.disabled", true);
user_pref("beacon.enabled", false);
user_pref("browser.send_pings", false);
user_pref("network.dns.disablePrefetch", true);
user_pref("network.prefetch-next", false);
user_pref("network.predictor.enabled", false);
user_pref("network.http.speculative-parallel-limit", 0);
user_pref("browser.urlbar.speculativeConnect.enabled", false);
// no telemetry, studies, pocket, accounts
user_pref("toolkit.telemetry.enabled", false);
user_pref("toolkit.telemetry.unified", false);
user_pref("datareporting.healthreport.uploadEnabled", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("app.shield.optoutstudies.enabled", false);
user_pref("extensions.pocket.enabled", false);
user_pref("identity.fxaccounts.enabled", false);
// nothing stored
user_pref("browser.cache.disk.enable", false);
user_pref("browser.sessionstore.privacy_level", 2);
user_pref("signon.rememberSignons", false);
user_pref("browser.formfill.enable", false);
// no autofill (forms, addresses, cards, logins)
user_pref("extensions.formautofill.available", "off");
user_pref("extensions.formautofill.addresses.enabled", false);
user_pref("extensions.formautofill.creditCards.enabled", false);
user_pref("signon.autofillForms", false);
user_pref("signon.generation.enabled", false);
// no picture-in-picture
user_pref("media.videocontrols.picture-in-picture.enabled", false);
user_pref("media.videocontrols.picture-in-picture.video-toggle.enabled", false);
user_pref("media.videocontrols.picture-in-picture.enable-when-switching-tabs.enabled", false);
// home content: no shortcuts, no web search, nothing sponsored
user_pref("browser.newtabpage.activity-stream.feeds.topsites", false);
user_pref("browser.newtabpage.activity-stream.showSearch", false);
user_pref("browser.newtabpage.activity-stream.showSponsoredTopSites", false);
user_pref("browser.newtabpage.activity-stream.feeds.section.topstories", false);
user_pref("browser.newtabpage.activity-stream.showSponsored", false);
// do not load web fonts, pages use my fonts
user_pref("browser.display.use_document_fonts", 0);
// downloads into the drop box
user_pref("browser.download.useDownloadDir", true);
user_pref("browser.download.folderList", 2);
user_pref("browser.download.dir", "/home/app/share");
// quiet start
user_pref("browser.startup.homepage", "file:///home/app/start.html");
user_pref("browser.startup.page", 1);
user_pref("browser.newtabpage.enabled", false);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.aboutConfig.showWarning", false);
user_pref("browser.toolbars.bookmarks.visibility", "always");
PREFS
    chown -R 1000:1000 "$ROOTFS/home/app/ext" "$ROOTFS/home/app/custom-user.js" \
        "$ROOTFS/home/app/bookmarks.html" "$ROOTFS/home/app/start.html"
}

init() {
    p=$ROOTFS$PROFILE_DIR
    mkdir -p "$p/extensions" || return 1
    cp "$ROOTFS/home/app/custom-user.js" "$p/user.js" || return 1
    cp "$ROOTFS"/home/app/ext/*.xpi "$p/extensions/" || return 1
    # bookmarks: import once, into a new profile only
    if [ ! -e "$p/places.sqlite" ]; then
        cp "$ROOTFS/home/app/bookmarks.html" "$p/bookmarks.html"
        echo 'user_pref("browser.places.importBookmarksHTML", true);' >> "$p/user.js"
    fi
    chown -R 1000:1000 "$p"
}

running() {
    guest /usr/bin/env XDG_DATA_DIRS=/var/guix/profiles/apps/share \
        /usr/local/bin/icecat --no-remote --profile "$PROFILE_DIR"
}

cr_exit() {
    echo "IceCat exited; profile in $PROFILE_DIR"
}
