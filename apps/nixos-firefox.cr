# Firefox from nixpkgs, declared. No distro underneath.
# The expression is the whole package set of the rootfs: remove a name,
# call update_packages (e.g. from first_run or a shell hook) and it is gone.
# Extensions are force-installed by Firefox policy on first start (needs network).
CHROOT_BASE=nixos
NETWORK=yes
X11=yes
SHARE=read+write
MEMLIMIT=4gb
PIDLIMIT=1024
SECCOMP=no

NIX_EXPR='
let
  ext = id: slug: {
    name = id;
    value = {
      installation_mode = "force_installed";
      install_url = "https://addons.mozilla.org/firefox/downloads/latest/${slug}/latest.xpi";
    };
  };
in buildEnv {
  name = "firefox-env";
  paths = [
    (firefox.override {
      extraPolicies = {
        DisableTelemetry = true;
        DisableFirefoxStudies = true;
        DisablePocket = true;
        ExtensionSettings = builtins.listToAttrs [
          (ext "uBlock0@raymondhill.net" "ublock-origin")
          (ext "jid1-MnnxcxisBPnSXQ@jetpack" "privacy-badger17")
          (ext "jid1-BoFifL9Vbdl2zQ@jetpack" "decentraleyes")
          (ext "{74145f27-f039-47ce-a470-a662b129930a}" "clearurls")
        ];
      };
    })
    dejavu_fonts
  ];
}'

# pin for reproducibility (uncomment and fill in):
# NIX_NIXPKGS_REV=<nixpkgs commit>
# NIX_NIXPKGS_SHA256=<sha256 of the unpacked tarball>

running() { guest /usr/bin/env XDG_DATA_DIRS=/nix/var/nix/profiles/apps/share /usr/local/bin/firefox; }
