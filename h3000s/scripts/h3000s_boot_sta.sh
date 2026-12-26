#!/bin/sh
# H3000S Alpine auto services: join DCW1550_D038 (STA) + SSH (+ KDE desktop)
exec > /tmp/h3000s_boot.log 2>&1
set -x
echo "=== h3000s_boot (STA) start ==="
D=/mnt/ud/local/tmp
mountpoint -q /mnt/ud || { mkdir -p /mnt/ud; mount -t ext4 -o ro /dev/mmcblk0p24 /mnt/ud; }

# root password + ssh host key / authorized keys
echo 'root:h3000s123' | chpasswd
mkdir -p /etc/dropbear /root/.ssh /lib/firmware
cp $D/h3000s/dropbear_ed25519_host_key /etc/dropbear/dropbear_ed25519_host_key
chmod 600 /etc/dropbear/dropbear_ed25519_host_key
if [ -f $D/h3000s/authorized_keys ]; then
    cp $D/h3000s/authorized_keys /root/.ssh/authorized_keys
    chmod 700 /root/.ssh
    chmod 600 /root/.ssh/authorized_keys
fi

# extract runtime to tmp
rm -rf /tmp/wb /tmp/wpa /tmp/ssh_root
mkdir -p /tmp/wb /tmp/wpa /tmp/ssh_root /lib/firmware
tar -xzf $D/wifi_bundle_gpd.tgz -C /tmp/wb
tar -xzf $D/wpa_bundle.tgz -C /tmp/wpa
tar -xzf $D/h3000s/ssh_root.tgz -C /tmp/ssh_root
cp /tmp/wb/firmware/* /lib/firmware/
cp $D/h3000s/libpcsclite.so.1 $D/h3000s/libpcsclite_real.so.1 /tmp/wpa/usr/lib/ 2>/dev/null

# load MT6630 wifi stack
[ -e /sys/devices/platform/soc/11260000.mmc/power/control ] && echo on > /sys/devices/platform/soc/11260000.mmc/power/control
insmod /tmp/wb/mods/vendor_syms.ko
insmod /tmp/wb/mods/wmt_drv.ko
/tmp/wb/bin/wmt_up > /tmp/wmt_up.log 2>&1 &
i=0
while [ $i -lt 40 ]; do
    grep -q "launcher event loop" /tmp/wmt_up.log 2>/dev/null && break
    i=$((i+1)); sleep 0.5
done
for m in rfkill cfg80211 libarc4 ccm cmac aes-neon-blk aes-neon-bs; do insmod /tmp/wb/mods/$m.ko 2>/dev/null; done
insmod /tmp/wb/mods/wmt_chrdev_wifi.ko
insmod /tmp/wb/mods/wlan_drv_gen3.ko
echo 1 > /dev/wmtWifi
i=0
while [ $i -lt 60 ] && [ ! -e /sys/class/net/wlan0 ]; do i=$((i+1)); sleep 0.5; done
sleep 1

# STA join DCW1550_D038
cp $D/h3000s/wpa_sta.conf /tmp/wpa.conf
killall wpa_supplicant 2>/dev/null
mkdir -p /run/wpa_supplicant
ip link set wlan0 up
LD_LIBRARY_PATH=/tmp/wpa/lib:/tmp/wpa/usr/lib:/tmp/wb/usr/lib /tmp/wpa/sbin/wpa_supplicant -B -i wlan0 -c /tmp/wpa.conf -D nl80211 -P /tmp/wpa.pid > /tmp/wpa.log 2>&1
i=0
ST=
while [ $i -lt 40 ]; do
    ST=$(LD_LIBRARY_PATH=/tmp/wpa/lib:/tmp/wpa/usr/lib:/tmp/wb/usr/lib /tmp/wpa/sbin/wpa_cli -i wlan0 status 2>/dev/null | grep -m1 '^wpa_state=')
    [ "$ST" = "wpa_state=COMPLETED" ] && break
    i=$((i+1)); sleep 1
done
echo "STA state=$ST"
i=0
while [ $i -lt 3 ]; do
    udhcpc -i wlan0 -q -n -t 8 -T 2 >> /tmp/udhcpc.log 2>&1
    ip addr show wlan0 | grep -q 'inet ' && break
    i=$((i+1)); sleep 2
done
IP=$(ip -4 addr show wlan0 2>/dev/null | grep 'inet ' | awk '{print $2}' | cut -d/ -f1)
echo "IP=$IP"
echo "H3000S READY: SSH root@$IP pw h3000s123" > /dev/kmsg

# SSH
LD_LIBRARY_PATH=/tmp/ssh_root/usr/lib /tmp/ssh_root/usr/sbin/dropbear -p 22 -r /etc/dropbear/dropbear_ed25519_host_key -P /tmp/dropbear.pid

# optional desktop
sh /mnt/ud/local/tmp/kde/start_kde_alpine.sh
echo "=== h3000s_boot STA done ==="
