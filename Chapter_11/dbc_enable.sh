#!/bin/bash
#
# dbc_enable.sh - enable the xHCI Debug Capability on this machine.
# Run on the TARGET, the machine that will present itself as a USB device.
#
#   sudo ./dbc_enable.sh                  # first controller that has a DbC
#   sudo ./dbc_enable.sh 0000:00:14.0     # a specific controller
#
set -e

# A controller supports DbC if the kernel gave it a 'dbc' attribute.
# A machine can have several; pass a PCI address to choose.
DBC=$(ls -d /sys/bus/pci/devices/${1:-*}/dbc 2>/dev/null | head -1)
[ -n "$DBC" ] || { echo "No xHCI Debug Capability found"; exit 1; }
echo "using $DBC"

# Disable first: DbC often does not survive S3, leaving a stale state.
echo disable > "$DBC"; sleep 0.5
echo enable  > "$DBC"

echo "connect the debug cable to the host now..."
for _ in $(seq 60); do
    STATE=$(cat "$DBC")
    [ "$STATE" = configured ] && break
    sleep 1
done

echo "state: $STATE"
[ "$STATE" = configured ] || { echo "host did not enumerate us"; exit 1; }

# Raw mode is mandatory. The default line discipline echoes everything back,
# turns 0x0A into 0x0D 0x0A, eats 0x11/0x13 as XON/XOFF and stops at 0x04.
stty -F /dev/ttyDBC0 raw -echo
echo "/dev/ttyDBC0 ready"
