#!/bin/sh
# Enable cfg80211's wireless-extensions compatibility in the gpd 6.12.121
# .config. Why: the out-of-tree MT6630 wlan_drv_gen3.ko calls
# wireless_send_event() (WEXT_CORE); without WEXT_CORE the module modpost
# fails with: "wireless_send_event undefined!".
#
# NOTE: don't bother with CONFIG_WIRELESS_EXT / WEXT_SPY / WEXT_PRIV here:
# those are hidden symbols and olddefconfig drops them. CFG80211_WEXT is the
# user-selectable option; it selects WEXT_CORE/WEXT_PROC (verified).
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
TOP=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$TOP"

scripts/config --enable CFG80211_WEXT
make ARCH=arm64 LLVM=1 olddefconfig >/tmp/gpd_wext_olddefconfig.log 2>&1

grep -E '^(CONFIG_CFG80211_WEXT|CONFIG_WEXT_CORE|CONFIG_WEXT_PROC|CONFIG_WIRELESS_EXT)=' .config
echo WEXT_CONFIG_DONE
