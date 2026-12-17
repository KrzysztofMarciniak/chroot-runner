CHROOT_BASE=arch

NETWORK=no
X11=isolated
X11_SIZE=1600x1000

MEMLIMIT=8gb
PIDLIMIT=4096
CPULIMIT=0

SECCOMP=yes

SHARE=read+write
SHAREDIR_HOST=/srv/cr/arch-reverse-engineer-dynamic
SHAREDIR_GUEST=/home/app/share

first_run() {
    install_packages \
        base-devel git \
        python python-pip \
        gdb radare2 \
        strace ltrace valgrind \
        binutils gcc clang llvm \
        cmake ninja \
        qemu-user qemu-system-x86 \
        qemu-system-aarch64 qemu-system-arm \
        qemu-img \
        wireshark-cli tcpdump socat \
        openssl \
        tmux vim nano jq ripgrep \
        unzip p7zip zstd

    guest /usr/bin/bash -c '
        mkdir -p "$HOME/share" "$HOME/traces"

        if [ ! -f "$HOME/.bashrc.lab" ]; then
            cat > "$HOME/.bashrc.lab" << "LABRC"
# Dynamic Analysis Lab environment & helpers
export GLYCIN_DISABLE_SANDBOX=i-know-the-risks
export _JAVA_AWT_WM_NONREPARENTING=1
export GDK_BACKEND=x11

alias dgdb="gdb -q"
alias dstrace="strace -f -tt -s 128"
alias dltrace="ltrace -f -s 128"
alias dvalgrind="valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes"
alias dq64="qemu-x86_64"
alias dqarm64="qemu-aarch64"
alias dqarm="qemu-arm"
alias dr2="r2 -d"
alias dtshark="tshark"
alias dtcpdump="tcpdump -nn"

export PS1="\[\e[1;33m\]dyn-lab\[\e[0m\]@\[\e[1;34m\]cr\[\e[0m\]:\[\e[1;32m\]\w\[\e[0m\]\$ "
LABRC
        fi

        if ! grep -qF ".bashrc.lab" "$HOME/.bashrc" 2>/dev/null; then
            printf "\n[[ -f \"\$HOME/.bashrc.lab\" ]] && source \"\$HOME/.bashrc.lab\"\n" >> "$HOME/.bashrc"
        fi
    '
}

running() {
    guest /usr/bin/bash -ic '
        export GLYCIN_DISABLE_SANDBOX=i-know-the-risks
        export _JAVA_AWT_WM_NONREPARENTING=1
        export GDK_BACKEND=x11

        clear
        cat << "BANNER"
       DYNAMIC ANALYSIS LAB
       Arch Linux / cr

BANNER

        printf "%s\n" \
        "==================================================" \
        " ENVIRONMENT: Debugging and dynamic analysis" \
        " NETWORK: Disabled" \
        " DISPLAY: Isolated Xephyr (1600x1000)" \
        " PID LIMIT: 4096 | MEM LIMIT: 8GB" \
        "==================================================" \
        "" \
        " INSTALLED TOOLKIT" \
        " GDB             - GNU debugger (dgdb)" \
        " radare2         - Dynamic analysis (dr2)" \
        " strace / ltrace - Syscall & library tracing (dstrace / dltrace)" \
        " Valgrind        - Memory & leak analysis (dvalgrind)" \
        " QEMU            - User & system emulation (dq64 / dqarm64 / dqarm)" \
        " GCC / Clang / LLVM - Native build & instrumentation" \
        " Wireshark CLI / tcpdump / socat - Traffic & socket inspection" \
        "==================================================" \
        "" \
        " WORKSPACE: /home/app/share" \
        "" \
        " QUICK COMMANDS" \
        " dgdb ./binary" \
        " dstrace ./binary" \
        " dltrace ./binary" \
        " dvalgrind ./binary" \
        " dq64 ./binary" \
        " dr2 -d ./binary" \
        " dtcpdump -r capture.pcap" \
        "==================================================" \
        ""

        exec /usr/bin/bash -i
    '
}

cr_exit() {
    :
}