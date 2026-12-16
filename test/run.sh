#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Boots a kernel in QEMU with Trailbrake's modules and runs a script in it, against
# emulated wheels. Needs qemu-system-x86_64, gcc, busybox (static) and cpio.
#   KDIR=<built kernel tree> test/run.sh <guest script> [more .ko files...]
# The kernel needs CONFIG_USB_DUMMY_HCD, USB_RAW_GADGET, HID_GENERIC, INPUT_EVDEV,
# DEVTMPFS and SERIAL_8250_CONSOLE built in. KASAN, PROVE_LOCKING and DEBUG_KMEMLEAK
# are what makes the test worth running.
#
# In the guest script:
#   mine              load Trailbrake's modules
#   plug tmx          plug in an emulated wheel (see emu.c for the models)
#   unplug            unplug it and show every packet it received
#   wtest <dev> ...   play effects (see wtest.c)
#   node              the wheel's /dev/input/eventN, once it is ready
# Example: printf 'mine; plug tmx; wtest $(node) windows; unplug\n' > t.sh; KDIR=~/linux test/run.sh t.sh
set -euo pipefail
: "${KDIR:?set KDIR to a built kernel tree}"
T=$(dirname "$(dirname "$(readlink -f "$0")")"); script=$(readlink -f "$1"); shift
W=$(mktemp -d); trap 'rm -rf "${W:?}"' EXIT
mkdir -p "$W"/{module,root/{bin,proc,sys,dev,tmp,mod}}
cp "$T"/module/* "$W/module/"
make -s -C "$KDIR" M="$W/module" modules
for p in emu pedals wtest; do gcc -O2 -static -o "$W/root/bin/$p" "$T/test/$p.c" -lpthread 2>/dev/null; done
cp "$(command -v busybox)" "$W/root/bin/"
cp "$W"/module/*.ko "$@" "$W/root/mod/"
for m in drivers/input/ff-memless.ko drivers/input/joystick/xpad.ko drivers/hid/hid-thrustmaster.ko; do
	[[ -e $KDIR/$m ]] && cp "$KDIR/$m" "$W/root/mod/"
done
cat >"$W/root/lib.sh" <<'I'
mine() { insmod /mod/trailbrake-init.ko; insmod /mod/hid-trailbrake.ko; }
plug() { : > /tmp/emu.log; emu $1 >> /tmp/emu.log & EMU=$!; }
unplug() { kill $EMU; wait $EMU; cat /tmp/emu.log; }
node() { for i in $(seq 100); do for e in /sys/class/input/event*; do [ -e $e/device/device/range ] && { echo /dev/input/${e##*/}; return; }; done; sleep 0.1; done; echo none; }
I
cat >"$W/root/init" <<'I'
#!/bin/busybox sh
/bin/busybox --install -s /bin
export PATH=/bin
mount -t proc p /proc; mount -t sysfs s /sys; mount -t devtmpfs d /dev; mount -t tmpfs t /tmp
mount -t debugfs d /sys/kernel/debug 2>/dev/null
for m in ff-memless xpad hid-thrustmaster; do [ -e /mod/$m.ko ] && insmod /mod/$m.ko; done
. /lib.sh
. /test.sh
if [ -e /sys/kernel/debug/kmemleak ]; then
	echo "@@ leaks"; echo scan > /sys/kernel/debug/kmemleak; sleep 6; echo scan > /sys/kernel/debug/kmemleak; cat /sys/kernel/debug/kmemleak
fi
echo "@@ end"; poweroff -f
I
cp "$script" "$W/root/test.sh"; chmod +x "$W/root/init"
(cd "$W/root" && find . | cpio -o -H newc 2>/dev/null | gzip -1) >"$W/initrd.gz"
timeout "${T_MAX:-240}" qemu-system-x86_64 -M q35 -cpu max -smp 2 -m 1500 -nographic -no-reboot \
	-kernel "$KDIR/arch/x86/boot/bzImage" -initrd "$W/initrd.gz" \
	-append "console=ttyS0 panic=-1 quiet loglevel=7 rdinit=/init dummy_hcd.num=2" | tee "$W/log"
! grep -nE 'BUG:|WARNING:|KASAN|possible (recursive|circular)|inconsistent lock|Oops|sleeping function|unreferenced object|hung' "$W/log"
