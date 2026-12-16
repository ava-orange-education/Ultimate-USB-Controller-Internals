#!/bin/bash
set -e


# --- Sanity checks ---
if [ "$EUID" -ne 0 ]; then
    echo "[ERROR] This script must be run as root (try: sudo ...)"
    exit 1
fi
if [ -z "$S_DISC_BLOCK" ]; then
    echo "[ERROR] Set S_DISC_BLOCK to a block device or image file, e.g.:"
    echo "        sudo S_DISC_BLOCK=/dev/sdc $0"
    exit 1
fi
if [ ! -e "$S_DISC_BLOCK" ]; then
    echo "[ERROR] $S_DISC_BLOCK does not exist."
    exit 1
fi


# --- Load required kernel modules ---
echo "[INFO] Loading kernel modules..."
modprobe libcomposite
modprobe usb_f_mass_storage


# --- Mount configfs if needed, then cd to the gadget root ---
if ! mountpoint -q /sys/kernel/config; then
    echo "[INFO] Mounting configfs..."
    mount -t configfs none /sys/kernel/config
fi
GADGET_ROOT=/sys/kernel/config/usb_gadget
if [ ! -d "$GADGET_ROOT" ]; then
    echo "[ERROR] $GADGET_ROOT does not exist. Is CONFIG_USB_CONFIGFS enabled in your kernel?"
    exit 1
fi
cd "$GADGET_ROOT"


# --- Clean up any prior run ---
for g in usb3_gadget usb2_gadget; do
    if [ -d "$g" ]; then
        echo "[INFO] Removing existing $g..."
        echo "" > "$g/UDC" 2>/dev/null || true
        find "$g/configs" -mindepth 2 -maxdepth 2 -type l -delete 2>/dev/null || true
        find "$g/configs" -mindepth 2 -maxdepth 2 -type d -name 'strings*' -exec rmdir {} + 2>/dev/null || true
        find "$g/configs" -mindepth 1 -maxdepth 1 -type d -exec rmdir {} + 2>/dev/null || true
        find "$g/functions" -mindepth 1 -maxdepth 1 -type d -exec rmdir {} + 2>/dev/null || true
        find "$g/strings"   -mindepth 1 -maxdepth 1 -type d -exec rmdir {} + 2>/dev/null || true
        rmdir "$g"
    fi
done


# --- Build USB 3.x gadget ---
echo "[INFO] Creating USB3 gadget..."
mkdir usb3_gadget
cd usb3_gadget
echo 0x1a0a > idVendor
echo 0xbadd > idProduct
echo "super-speed-plus" > max_speed
mkdir strings/0x409
echo 12345                 > strings/0x409/serialnumber
echo "Intel"               > strings/0x409/manufacturer
echo "Mass Storage Gadget" > strings/0x409/product
mkdir functions/mass_storage.usb0
echo "$S_DISC_BLOCK" > functions/mass_storage.usb0/lun.0/file
mkdir -p configs/c.1/strings/0x409
echo "Config1" > configs/c.1/strings/0x409/configuration
ln -s functions/mass_storage.usb0 configs/c.1/
cd ..


# --- Build USB 2.0 gadget ---
echo "[INFO] Creating USB2 gadget..."
mkdir usb2_gadget
cd usb2_gadget
echo 0x1a0a > idVendor
echo 0xbadd > idProduct
echo "high-speed" > max_speed
mkdir strings/0x409
echo 12345                 > strings/0x409/serialnumber
echo "Intel"               > strings/0x409/manufacturer
echo "Mass Storage Gadget" > strings/0x409/product
mkdir functions/mass_storage.usb1
echo "$S_DISC_BLOCK" > functions/mass_storage.usb1/lun.0/file
mkdir -p configs/c.1/strings/0x409
echo "Config1" > configs/c.1/strings/0x409/configuration
ln -s functions/mass_storage.usb1 configs/c.1/
cd ..


# --- Bind to UDCs ---
echo "[INFO] Available UDCs:"
ls /sys/class/udc/


# Walk each UDC and figure out which xDCI PCI function it belongs to
TCSS_UDC=""
PCH_UDC=""
for udc in /sys/class/udc/*; do
    name=$(basename "$udc")
    parent=$(readlink -f "$udc")
    if echo "$parent" | grep -q '0000:00:0d.1'; then
        TCSS_UDC="$name"
    elif echo "$parent" | grep -q '0000:00:14.1'; then
        PCH_UDC="$name"
    fi
done


if [ -z "$TCSS_UDC" ] || [ -z "$PCH_UDC" ]; then
    echo "[ERROR] Could not identify both xDCI UDCs."
    echo "        TCSS UDC (00:0d.1): ${TCSS_UDC:-NOT FOUND}"
    echo "        PCH  UDC (00:14.1): ${PCH_UDC:-NOT FOUND}"
    exit 1
fi


echo "[INFO] Binding USB3 gadget to TCSS UDC: $TCSS_UDC"
echo "$TCSS_UDC" > usb3_gadget/UDC


echo "[INFO] Binding USB2 gadget to PCH UDC:  $PCH_UDC"
echo "$PCH_UDC"  > usb2_gadget/UDC


echo "[SUCCESS] USB mass storage gadgets configured and enabled."


