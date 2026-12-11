case ":$PATH:" in
    *:/usr/local/bin/daemon:*) ;;
    *) PATH="$PATH:/usr/local/bin/daemon" ;;
esac
export PATH
