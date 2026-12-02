#!/bin/bash
# Install QNX SDP 8.0 into $QNX_HOME_DIR/qnx800 with the QSC command line tool.
#
# You type your myQNX credentials; they are written only to
# $QNX_HOME_DIR/.qnx/myqnx.opts (mode 600, outside the repository) and passed to
# the tool as an options file (@file, one argument per line).
# The license key (from the myQNX License Manager) is read from
# QNX_LICENSE_KEY or prompted for; it is not stored by this script.
set -euo pipefail
. "$(dirname "$0")/env.sh"

OPTS=$QNX_HOME_DIR/.qnx/myqnx.opts
mkdir -p "$QNX_HOME_DIR/.qnx"
if [ ! -s "$OPTS" ]; then
    read -r -p "myQNX user (email): " qnx_user
    read -r -s -p "myQNX password: " qnx_pw; echo
    (umask 077; printf '%s\n' -myqnx.user "$qnx_user" -myqnx.password "$qnx_pw" > "$OPTS")
    unset qnx_pw
fi

if [ -z "${QNX_LICENSE_KEY:-}" ]; then
    read -r -p "QNX license key (XXXX-XXXX-XXXX-XXXX-XXXX): " QNX_LICENSE_KEY
fi

qnx_docker -i -e QNX_LICENSE_KEY="$QNX_LICENSE_KEY" -- bash -s <<'IN_CONTAINER'
set -euo pipefail
Q=~/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt
O=@$HOME/.qnx/myqnx.opts
$Q $O -testConnections
# The baseline id is "qnx800" (not the package id com.qnx.qnx800); with the
# package id only a partial package catalogue is mirrored and the install fails
# with "requires com.qnx.qnx800.target ... could not be found".
$Q $O -mirrorBaseline qnx800
# Activate the key on this (fixed-identity) container unless already done.
# -addLicenseKey adds and activates; -activateLicenseKey is an undocumented alias.
if ! $Q -listLicenseKeys | grep -q "\[$QNX_LICENSE_KEY\] - Activated"; then
    $Q $O -addLicenseKey "$QNX_LICENSE_KEY"
fi
$Q -listLicenseKeys
if [ -d ~/qnx800/host ]; then
    echo "SDP already installed in ~/qnx800"
else
    $Q $O -installBaseline com.qnx.qnx800 -destination ~/qnx800
fi
$Q -listInstalledRoots
IN_CONTAINER
echo "SDP 8.0 installed in $QNX_HOME_DIR/qnx800"
