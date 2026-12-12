# Hardened Firefox on Arch:
#  - the profile lives in tmpfs and is gone when the app exits
#  - privacy prefs (fingerprinting, WebRTC, telemetry, ...) from user.js below
#  - downloads go into a drop box: the app can add files but not read or list
#    the host dir /srv/cr/arch-hardened-firefox
#  - its own nested X server: no view of your other windows, keys or clipboard
#  - tight memory/process/cpu limits
# Firefox's own content sandbox stays on, so SECCOMP=no (it needs chroot/mount).
CHROOT_BASE=arch
NETWORK=yes
X11=isolated             # own X server (needs Xephyr on the host)
SHARE=write
MEMLIMIT=2gb
PIDLIMIT=1024
CPULIMIT=2
SECCOMP=no

first_run() {
    install_packages firefox ttf-dejavu
    cat > "$ROOTFS/home/app/hardened-user.js" <<'PREFS'
user_pref("privacy.resistFingerprinting", true);
user_pref("privacy.firstparty.isolate", true);
user_pref("network.cookie.cookieBehavior", 1);
user_pref("dom.security.https_only_mode", true);
user_pref("media.peerconnection.enabled", false);
user_pref("geo.enabled", false);
user_pref("webgl.disabled", true);
user_pref("browser.send_pings", false);
user_pref("signon.rememberSignons", false);
user_pref("toolkit.telemetry.enabled", false);
user_pref("datareporting.healthreport.uploadEnabled", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("browser.cache.disk.enable", false);
user_pref("browser.sessionstore.privacy_level", 2);
user_pref("browser.download.useDownloadDir", true);
user_pref("browser.download.folderList", 2);
user_pref("browser.download.dir", "/home/app/share");
user_pref("browser.startup.homepage", "about:blank");
PREFS
    chown 1000:1000 "$ROOTFS/home/app/hardened-user.js"
}

init() {
    mkdir -p "$ROOTFS/tmp/profile"
    cp "$ROOTFS/home/app/hardened-user.js" "$ROOTFS/tmp/profile/user.js"
    chown -R 1000:1000 "$ROOTFS/tmp/profile"
}

running() {
    guest /usr/bin/firefox --no-remote --profile /tmp/profile
}

cr_exit() {
    echo "Hardened Firefox exited, profile discarded"
}
