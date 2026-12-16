#!/bin/bash
#
# Minimal FunctionFS bulk-gadget setup. Run once as root before ./bulk_gadget.
# Creates the empty device shell and mounts FunctionFS; the gadget program then
# writes the descriptors and binds a UDC to put the device on the bus.
#
# To undo:  sudo umount /dev/ffs-bulk0 && sudo rm -rf <gadget dir>
#
set -e
G=/sys/kernel/config/usb_gadget/bench_bulk
M=/dev/ffs-bulk0
# Already set up? Nothing to do - the gadget persists until teardown/reboot.
if mountpoint -q "$M" 2>/dev/null; then
 echo "already set up at $M"
 exit 0
fi
modprobe libcomposite
modprobe usb_f_fs
# Device identity (host opens the gadget by this VID:PID).
mkdir -p "$G"
echo 0x1a5c > "$G/idVendor"
echo 0x0003 > "$G/idProduct"
echo 0x0300 > "$G/bcdUSB"          # USB 3.0
# A configuration containing one FunctionFS function.
mkdir -p "$G/configs/c.1"
mkdir -p "$G/functions/ffs.bulk0"
ln -s "$G/functions/ffs.bulk0" "$G/configs/c.1/"
# Mount FunctionFS -> creates the ep0 control file the program writes to.
mkdir -p "$M"
mount -t functionfs bulk0 "$M"
echo "FunctionFS mounted at $M -- now run: sudo ./bulk_gadget <udc>"
