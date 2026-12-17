CHROOT_BASE=arch

NETWORK=no
X11=yes

MEMLIMIT=8gb
PIDLIMIT=2048
CPULIMIT=0

SECCOMP=yes

SHARE=read+write
SHAREDIR_HOST=/srv/cr/arch-reverse-engineer-static
SHAREDIR_GUEST=/home/app/share

first_run() {
    install_packages \
        base-devel git wget curl ca-certificates \
        python python-pip \
        jdk21-openjdk \
        ghidra radare2 \
        binutils file binwalk yara \
        hexedit patchelf upx \
        squashfs-tools cpio \
        unzip p7zip zstd xz lz4 gzip bzip2 \
        jq ripgrep tmux vim nano \
        terminator dbus \
        adwaita-icon-theme \
        librsvg \
        gdk-pixbuf2 \
        glycin
}

running() {
    guest /usr/bin/bash -c '
        export GLYCIN_DISABLE_SANDBOX=i-know-the-risks
        export _JAVA_AWT_WM_NONREPARENTING=1
        export GDK_BACKEND=x11

        mkdir -p "$HOME/.config/terminator"

        cat > "$HOME/.bashrc" << "BASHRC"
# Static Analysis Lab

clear

printf "
========================================================
              STATIC ANALYSIS LAB
                 ARCH LINUX / CR
========================================================

 ENVIRONMENT
   Container       Arch Linux
   Network         Disabled
   Display         Host X11
   User            app
   Workspace       /home/app/share

 TOOLKIT
   Ghidra          Reverse engineering / decompiler
   Radare2         Disassembly / binary analysis
   Binwalk         Firmware analysis
   YARA            Pattern matching
   Binutils        ELF inspection
   UPX             Executable packing
   Patchelf        ELF modification
   Python          Analysis scripting
   Hexedit         Hexadecimal editor
   File            File identification

========================================================
 STATIC ANALYSIS SHORTCUTS
========================================================

  fbin FILE       Identify file type
  fstr FILE       Extract strings
  felf FILE       Inspect ELF headers
  fsec FILE       Inspect ELF security properties
  fdis FILE       Disassemble ELF
  fsyms FILE      List symbols
  frad FILE       Open Radare2 analysis
  fghidra         Launch Ghidra
  fhash FILE      Calculate SHA256
  fbinwalk FILE   Analyze firmware
  fyara RULE FILE Scan using YARA

 WORKSPACE
   cd ~/share

========================================================

"

alias fbin="file"
alias fstr="strings -a"
alias felf="readelf -a"
alias fsec="checksec --file"
alias fdis="objdump -d"
alias fsyms="nm -C"
alias frad="r2 -A"
alias fhash="sha256sum"
alias fbinwalk="binwalk"

fghidra() {
    /usr/share/ghidra/ghidraRun "$@" 2>/dev/null || ghidra "$@"
}

fyara() {
    yara "$@"
}

export PS1="\[\e[1;31m\]analyst\[\e[0m\]@\[\e[1;34m\]cr\[\e[0m\]:\[\e[1;32m\]\w\[\e[0m\]\$ "
BASHRC

        exec dbus-run-session -- terminator
    '
}

cr_exit() {
    :
}
