#!/usr/bin/env python3
"""Pack the Alpine 6.12 boot image for H3000S (MT8173, 16MiB boot partition).

Inputs are supplied via environment variables (defaults in parentheses):
  H3000S_BASE_BOOT    template boot image, 16MiB (h3000s/images/m9_boot_fixed.img)
  H3000S_KERNEL_IMAGE kernel Image.gz-dtb (/tmp/gpd_612_Image.gz-dtb)
  H3000S_MODS_ROOT    modules_install tree (/tmp/h3000s_mods_v2)
  H3000S_ROOTFS_TAR   Alpine aarch64 minirootfs tar.gz
  H3000S_PVR_FW       optional PowerVR firmware blob
  H3000S_OUT_BOOT     output boot img (/tmp/h3000s/m9_alpine612_v2_boot.img)
  H3000S_WORKDIR      scratch dir (/tmp/h3000s)
  H3000S_INITRD_WORK  initrd root working dir (/tmp/h3000s_initrd)
"""
import gzip, hashlib, io, os, re, shutil, struct, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bootimg, cpio

WORKDIR = os.environ.get("H3000S_WORKDIR", "/tmp/h3000s")
os.makedirs(WORKDIR, exist_ok=True)
SRC_BOOT = os.environ.get("H3000S_BASE_BOOT", os.path.join(HERE, "..", "images", "m9_boot_fixed.img"))
OUT_BOOT = os.environ.get("H3000S_OUT_BOOT", os.path.join(WORKDIR, "m9_alpine612_v2_boot.img"))
KERN = os.environ.get("H3000S_KERNEL_IMAGE", "/tmp/gpd_612_Image.gz-dtb")
MODS_ROOT = os.environ.get("H3000S_MODS_ROOT", "/tmp/h3000s_mods_v2")
ROOTFS_TAR = os.environ.get("H3000S_ROOTFS_TAR", os.path.join(WORKDIR, "alpine-minirootfs-3.21.10-aarch64.tar.gz"))
FW_SRC = os.environ.get("H3000S_PVR_FW", os.path.join(WORKDIR, "rogue_4.40.2.51_v1.fw"))
WORK = os.environ.get("H3000S_INITRD_WORK", "/tmp/h3000s_initrd")

if os.path.exists(WORK):
    shutil.rmtree(WORK)
os.makedirs(WORK)

# 1. Extract Alpine minirootfs (preserve links & permissions cleanly)
subprocess.check_call(["tar", "-xzf", ROOTFS_TAR, "-C", WORK])

# Remove apk cache / docs / large unneeded locales if any to save initrd space
for d in ["usr/share/doc", "usr/share/man", "var/cache/apk"]:
    p = os.path.join(WORK, d)
    if os.path.exists(p):
        shutil.rmtree(p)

# 2. Copy selected kernel modules + all recursive dependencies from modules.dep
kver = os.listdir(os.path.join(MODS_ROOT, "lib/modules"))[0]
src_mod_dir = os.path.join(MODS_ROOT, "lib/modules", kver)
dst_mod_dir = os.path.join(WORK, "lib/modules", kver)
os.makedirs(dst_mod_dir, exist_ok=True)

dep_map = {}
dep_file = os.path.join(src_mod_dir, "modules.dep")
for line in open(dep_file):
    line = line.strip()
    if not line or ":" not in line:
        continue
    mod, deps = line.split(":", 1)
    dep_map[mod.strip()] = [d.strip() for d in deps.split() if d.strip()]

wanted_patterns = [
    "powervr.ko",
    "mediatek-drm.ko",
    "phy-mtk-mipi-dsi.ko",
    "phy-mtk-mipi-dsi-drv.ko",
    "mediatek-cpufreq.ko",
    "auxadc_thermal.ko",
    "panel-boe-nt35523.ko",
    "goodix_ts.ko",
    "bq24190_charger.ko",
    "mt6397_fgadc.ko",
    "mt6779-keypad.ko",
    "mtk-pmic-keys.ko",
    "rtc-mt6397.ko",
    "mt6577_auxadc.ko",
    "pwm-mtk-disp.ko",
    "pwm_bl.ko",
    "mtk-svs.ko",
    "mtk-cmdq-helper.ko",
    "mtk_thermal.ko",
    "lvts_thermal.ko",
    "usb_f_rndis.ko",
    "u_ether.ko",
]

to_copy = set()
queue = []
for mod_rel in dep_map:
    base = os.path.basename(mod_rel)
    if any(base == p or mod_rel.endswith("/" + p) for p in wanted_patterns):
        queue.append(mod_rel)

while queue:
    m = queue.pop(0)
    if m in to_copy:
        continue
    to_copy.add(m)
    for d in dep_map.get(m, []):
        if d not in to_copy:
            queue.append(d)

print(f"Copying {len(to_copy)} kernel modules (+ deps) for {kver}")
for m in sorted(to_copy):
    s = os.path.join(src_mod_dir, m)
    d = os.path.join(dst_mod_dir, m)
    os.makedirs(os.path.dirname(d), exist_ok=True)
    shutil.copy2(s, d)

for meta in os.listdir(src_mod_dir):
    sp = os.path.join(src_mod_dir, meta)
    if os.path.isfile(sp):
        shutil.copy2(sp, os.path.join(dst_mod_dir, meta))

# 3. Copy PowerVR firmware if available
if os.path.exists(FW_SRC):
    fw_dir = os.path.join(WORK, "lib/firmware/powervr")
    os.makedirs(fw_dir, exist_ok=True)
    shutil.copy2(FW_SRC, os.path.join(fw_dir, "rogue_4.40.2.51_v1.fw"))
    print("Included PowerVR FW")

# 4. Write /init and diagnostic script
init_sh = """#!/bin/sh
export PATH=/sbin:/usr/sbin:/bin:/usr/bin
busybox mount -t proc proc /proc 2>/dev/null || true
busybox mount -t sysfs sysfs /sys 2>/dev/null || true
busybox mount -t devtmpfs devtmpfs /dev 2>/dev/null || true
busybox mkdir -p /dev/pts /dev/shm /run /tmp /sys/kernel/config /sys/kernel/debug /sys/fs/pstore /mnt
busybox mount -t devpts devpts /dev/pts 2>/dev/null || true
busybox mount -t tmpfs tmpfs /tmp 2>/dev/null || true
busybox mount -t tmpfs tmpfs /run 2>/dev/null || true
busybox mount -t configfs none /sys/kernel/config 2>/dev/null || true
busybox mount -t debugfs none /sys/kernel/debug 2>/dev/null || true
busybox mount -t pstore pstore /sys/fs/pstore 2>/dev/null || true

# Send early init trace directly to kernel log (captured by mtk-ramlog!)
exec >/dev/kmsg 2>&1
set -x
echo "=== ALPINE 6.12 /init ALIVE ==="

# Immediately disarm/pet MTK 31s hardware watchdog (nowayout=0 -> magic 'V' stops it)
if [ -c /dev/watchdog0 ]; then
    printf 'V' > /dev/watchdog0 2>/dev/null || true
elif [ -c /dev/watchdog ]; then
    printf 'V' > /dev/watchdog 2>/dev/null || true
fi
(while true; do
    [ -c /dev/watchdog0 ] && printf 'V' > /dev/watchdog0 2>/dev/null || true
    sleep 10
done) &

echo 8 > /proc/sys/kernel/printk 2>/dev/null || true

# Save boot snapshot
{
    echo "=== ALPINE 6.12 H3000S BOOT ==="
    uname -a
    cat /proc/cmdline
    echo "--- CPU ---"
    nproc
    echo "--- MEM ---"
    head -n 5 /proc/meminfo
    echo "--- UDC ---"
    ls -l /sys/class/udc
    echo "--- DEFERRED ---"
    cat /sys/kernel/debug/devices_deferred 2>/dev/null || true
} > /tmp/boot_summary.txt 2>&1

cat /tmp/boot_summary.txt

# Configure pure CDC-ACM USB serial gadget FIRST (before any modprobe!)
G=/sys/kernel/config/usb_gadget/g1
mkdir -p "$G"
echo 0x1d6b > "$G/idVendor"
echo 0x0104 > "$G/idProduct"
echo 0x0200 > "$G/bcdUSB"
echo 0x02 > "$G/bDeviceClass"
echo 0x00 > "$G/bDeviceSubClass"
echo 0x00 > "$G/bDeviceProtocol"
mkdir -p "$G/strings/0x409"
echo "H3000S0001" > "$G/strings/0x409/serialnumber"
echo "BBK" > "$G/strings/0x409/manufacturer"
echo "S3Pro-Alpine-6.12" > "$G/strings/0x409/product"
mkdir -p "$G/configs/c.1/strings/0x409"
echo "CDC-ACM" > "$G/configs/c.1/strings/0x409/configuration"
echo 250 > "$G/configs/c.1/MaxPower"
mkdir -p "$G/functions/acm.gs0"
ln -s "$G/functions/acm.gs0" "$G/configs/c.1/"

UDC=$(ls /sys/class/udc | head -n 1)
echo "UDC_FOUND=$UDC"
if [ -n "$UDC" ]; then
    echo "$UDC" > "$G/UDC"
fi
ls -la /dev/ttyGS* /dev/mmcblk* 2>&1 || true

# NOTE: no persistent eMMC logging; diagnostics stay in RAM (/tmp, kmsg, mtk-ramlog)\n\n# Spawn shell on UART0 if present
if [ -c /dev/ttyS0 ]; then
    setsid /bin/sh </dev/ttyS0 >/dev/ttyS0 2>&1 &
fi

# Let the mainline display stack take over the LK-initialized panel.
# The panel driver deliberately does not touch ENP/ENN/RST, the panel
# supply or the init table: LK already initialized the panel and those
# GPIOs must remain in the input/high state LK left them in.
(
    sleep 1
    modprobe phy-mtk-mipi-dsi-drv || true
    modprobe panel-boe-nt35523 || true
    modprobe mediatek-drm || true
) >/dev/kmsg 2>&1 &

# Auto-run persistent H3000S services from /data (e.g. WiFi/SSH/desktop), if present
(
    sleep 2
    mkdir -p /mnt/ud
    mount -t ext4 -o ro /dev/mmcblk0p24 /mnt/ud 2>/dev/null || true
    if [ -x /mnt/ud/local/tmp/h3000s_boot.sh ]; then
        setsid sh /mnt/ud/local/tmp/h3000s_boot.sh </dev/null >/tmp/h3000s_boot_launch.log 2>&1 &
    fi
) >/dev/kmsg 2>&1 &

# Wait for ttyGS0 and run interactive shell loop
set +x
echo "=== ALPINE 6.12 ENTERING ttyGS0 SHELL LOOP ==="
while true; do
    if [ -c /dev/ttyGS0 ]; then
        stty -F /dev/ttyGS0 115200 raw -echo 2>/dev/null || true
        setsid /bin/sh -i </dev/ttyGS0 >/dev/ttyGS0 2>&1
    fi
    sleep 1
done
"""
init_p = os.path.join(WORK, "init")
with open(init_p, "w", newline="\n") as f:
    f.write(init_sh)
os.chmod(init_p, 0o755)

# 5. Pack cpio.gz using Alpine cpio + gzip -9
cpio_gz = os.environ.get("H3000S_CPIO_GZ", os.path.join(WORKDIR, "alpine_initrd.cpio.gz"))
subprocess.check_call(
    f"cd {WORK} && find . -print0 | cpio --null -ov --format=newc 2>/dev/null | gzip -9 > {cpio_gz}",
    shell=True
)
rd = open(cpio_gz, "rb").read()
kern = open(KERN, "rb").read()
print(f"Kernel Image.gz-dtb: {len(kern)} B, Alpine initrd.cpio.gz: {len(rd)} B, total: {len(kern)+len(rd)} B")

# 6. Repack boot.img using m9_boot_fixed.img header/addrs (cmdline updated for 6.12 ttyS0)
blob = open(SRC_BOOT, "rb").read()
info = bootimg.parse(SRC_BOOT, verbose=False)
ps = info["page_size"]
align = lambda n: ((n + ps - 1) // ps) * ps

hdr = bytearray(blob[:1632])
fields = list(struct.unpack("<8s10I16s512s32s1024s", hdr))
fields[1] = len(kern)
fields[3] = len(rd)
# Move ramdisk_addr to 0x48000000: clears both LK RAM_CONSOLE (0x44400000) AND LK SCRATCH_ADDR (0x45000000..0x46000000)!
fields[4] = 0x48000000
# Keep LK cmdline short (<85 bytes so LK never truncates!); Linux defaults to /init in initramfs automatically
new_cmd = b"bootopt=64S3,32N2,64N2 cpuidle.off=1 clk_ignore_unused pd_ignore_unused".ljust(512, b"\0")
fields[12] = new_cmd

h = hashlib.sha1()
h.update(kern)
h.update(struct.pack("<I", len(kern)))
h.update(rd)
h.update(struct.pack("<I", len(rd)))
h.update(b"")
h.update(struct.pack("<I", 0))
fields[13] = h.digest().ljust(32, b"\0")
new_hdr = struct.pack("<8s10I16s512s32s1024s", *fields)

out = bytearray()
out += new_hdr.ljust(ps, b"\0")
out += kern.ljust(align(len(kern)), b"\0")
out += rd.ljust(align(len(rd)), b"\0")
assert len(out) <= len(blob), f"Overflow! {len(out)} > {len(blob)} (partition is 16MB!)"
out += b"\0" * (len(blob) - len(out))

os.makedirs(os.path.dirname(OUT_BOOT) or ".", exist_ok=True)
open(OUT_BOOT, "wb").write(out)
print("Built m9_alpine612_v2_boot.img:", len(out), "bytes; free slack in 16MB boot:", len(blob) - (ps + align(len(kern)) + align(len(rd))))





