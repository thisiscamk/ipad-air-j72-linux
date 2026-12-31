#!/bin/busybox sh
# Warm C* initramfs /init for iPad Air 1 Cellular (J72 / S5L8960X)
# Runs under 4K-page CONFIG_ARM64_CSTAR (7.4.0-orchard-apple-4k).
# Supply your own locally extracted clean ANS1 firmware at /ans1_clean.bin
# and pass root=PARTUUID=<your-ext4-root-partuuid> rootfstype=ext4 rw on cmdline.
export PATH=/bin
/bin/busybox --install -s /bin
mount -t proc -o nodev,noexec,nosuid proc /proc
mount -t sysfs -o nodev,noexec,nosuid sysfs /sys
mount -t devtmpfs -o mode=0755,nosuid dev /dev
exec </dev/console >/dev/console 2>&1

klog() {
    echo "j72-cstar-initrd: $*"
    [ -e /dev/kmsg ] && echo "j72-cstar-initrd: $*" >/dev/kmsg 2>/dev/null || true
}

usb_gadget() {
    g=/sys/kernel/config/usb_gadget/orchard-system
    mkdir -p /sys/kernel/config && mount -t configfs -o nodev,noexec,nosuid configfs /sys/kernel/config 2>/dev/null
    [ ! -e "$g" ] || return 0
    name=$(sed -n 's/^NAME=//p' /newroot/etc/os-release /newroot/usr/lib/os-release 2>/dev/null | head -1 | tr -d "\"'")
    board=$(tr '\000' '\n' < /proc/device-tree/compatible | head -1)
    serial="BOOT:$(cat /proc/sys/kernel/random/boot_id) BOARD:${board#apple,}"
    mkdir "$g" &&
    echo 0x05ac > "$g/idVendor" &&
    echo 0x1014 > "$g/idProduct" &&
    echo 0xef > "$g/bDeviceClass" &&
    echo 0x02 > "$g/bDeviceSubClass" &&
    echo 0x01 > "$g/bDeviceProtocol" &&
    mkdir -p "$g/strings/0x409" "$g/configs/c.1/strings/0x409" &&
    echo 'Orchard Linux' > "$g/strings/0x409/manufacturer" &&
    echo "${name:-Omarchy}" > "$g/strings/0x409/product" &&
    echo "$serial" > "$g/strings/0x409/serialnumber" &&
    echo 'USB network and serial' > "$g/configs/c.1/strings/0x409/configuration" &&
    echo 500 > "$g/configs/c.1/MaxPower" &&
    mkdir "$g/functions/ncm.usb0" "$g/functions/acm.usb0" &&
    ln -s "$g/functions/ncm.usb0" "$g/configs/c.1/ncm.usb0" &&
    ln -s "$g/functions/acm.usb0" "$g/configs/c.1/acm.usb0" &&
    { n=0; until [ -e "$(ls -d /sys/class/udc/* 2>/dev/null | head -1)" ] || [ $n -ge 100 ]; do sleep 0.1; n=$((n + 1)); done; } &&
    basename "$(ls -d /sys/class/udc/* | head -1)" > "$g/UDC"
}

stop() {
    klog "STOP: $1"
    usb_gadget || true
    if [ -c /dev/ttyGS0 ]; then
        echo "j72-cstar-initrd: $1" >/dev/ttyGS0 2>&1
        setsid sh -i </dev/ttyGS0 >/dev/ttyGS0 2>&1 &
    fi
    exec sh
}

# 1. Warm PMIC prep: D2089 WLED backlight enable + Wi-Fi PMU reset (0x0403: 0x0b -> 0x09)
insmod /lib/modules/i2c-dev.ko 2>&1 | while IFS= read -r l; do klog "$l"; done
/bin/j72-ans1-prep --pmic-prep 2>&1 | while IFS= read -r l; do klog "$l"; done

# 2. Warm ANS1 prep: Bridge 10 + clean firmware reload (preserving live STKG TLV) + asp.ko
/bin/j72-ans1-prep /ans1_clean.bin 2>&1 | while IFS= read -r l; do klog "$l"; done
insmod /lib/modules/asp.ko 2>&1 | while IFS= read -r l; do klog "$l"; done

root= mode=rw flags= fstype= init=/sbin/init
for argument in $(cat /proc/cmdline); do
    case "$argument" in
    root=PARTUUID=*) root=$(echo "${argument#root=PARTUUID=}" | tr A-F a-f) ;;
    rootfstype=*) fstype=${argument#rootfstype=} ;;
    rootflags=*) flags=${argument#rootflags=} ;;
    ro | rw) mode=$argument ;;
    init=*) init=${argument#init=} ;;
    esac
done
[ -n "$root" ] || stop 'no root=PARTUUID= on cmdline'

gpt_partuuid() {
    set -- $(od -An -tx1 -v -j "$2" -N 92 "$1") "$1" "$2" "$3"
    [ "$1$2$3$4$5$6$7$8" = 4546492050415254 ] || return 1
    lba=$((0x${80}${79}${78}${77}${76}${75}${74}${73}))
    size=$((0x${88}${87}${86}${85}))
    disk=${93} sector=${94} number=${95}
    set -- $(od -An -tx1 -v -j $((lba * sector + (number - 1) * size + 16)) -N 16 "$disk")
    [ "$*" != '00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00' ] || return 1
    echo "$4$3$2$1-$6$5-$8$7-$9${10}-${11}${12}${13}${14}${15}${16}"
}

device=
ticks=0
while [ -z "$device" ]; do
    for number in /sys/class/block/*/partition; do
        [ -e "$number" ] || continue
        part=${number%/partition}
        disk=$(basename "$(dirname "$(readlink -f "$part")")")
        sector=$(cat "/sys/class/block/$disk/queue/logical_block_size")
        id=$(gpt_partuuid "/dev/$disk" "$sector" "$(cat "$number")") || continue
        if [ "$id" = "$root" ]; then
            device=/dev/${part##*/}
            break
        fi
    done
    [ -n "$device" ] && break
    sleep 0.1
    ticks=$((ticks + 1))
    [ "$ticks" -le 200 ] || stop "no partition $root after 20 s"
done

klog "found root $device (PARTUUID=$root)"
mount ${fstype:+-t "$fstype"} -o "$mode${flags:+,$flags}" "$device" /newroot || stop "could not mount $device"
[ -x "/newroot$init" ] || [ -L "/newroot$init" ] || stop "root has no $init"

usb_gadget || klog 'no USB gadget; continuing without USB'

for name in dev proc sys; do
    mount --move "/$name" "/newroot/$name"
done
klog "switching root to $device ($init)"
exec switch_root /newroot "$init"
