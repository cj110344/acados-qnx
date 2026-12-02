#!/bin/bash
# Run a command (or an interactive shell) in the qnx-dev container with the
# QNX SDP environment loaded. The repository is mounted at /work.
#   host/macos/run.sh                       # shell
#   host/macos/run.sh ./build.sh aarch64    # build
set -euo pipefail
. "$(dirname "$0")/env.sh"
tty=()
[ -t 0 ] && tty=(-it)
if [ $# -eq 0 ]; then
    qnx_docker ${tty[@]+"${tty[@]}"} -- bash -c 'source ~/qnx800/qnxsdp-env.sh >/dev/null; exec bash -i'
    exit
fi
qnx_docker ${tty[@]+"${tty[@]}"} -- bash -c 'source ~/qnx800/qnxsdp-env.sh >/dev/null; exec "$@"' bash "$@"
