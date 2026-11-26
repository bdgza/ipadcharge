#!/bin/sh
set -eu
cd "$(dirname "$0")"
test "$(id -u)" = 0
# Refuse to overwrite the files of an active manual service.
if /usr/local/bin/ipadchargectl status >/dev/null 2>&1 || launchctl print system/local.ipadcharge.controller >/dev/null 2>&1; then
    echo 'Unload the running controller before installing.' >&2
    exit 1
fi
for f in ipadcharge ipadchargectl ipadcharged iPadCharge.app/iPadCharge; do ldid -S "$f"; chmod 755 "$f"; done
mkdir -p /usr/local/bin /usr/local/libexec /var/mobile/Library/iPadCharge /var/run/ipadcharge
chown mobile:mobile /var/mobile/Library/iPadCharge
chmod 700 /var/mobile/Library/iPadCharge
cp ipadcharge ipadchargectl ipadcharge-session /usr/local/bin/
cp ipadcharged controller.plist /usr/local/libexec/
cp -R iPadCharge.app /Applications/
uicache
# Register the demand job; installation never writes an enable request.
cp controller.plist /Library/LaunchDaemons/local.ipadcharge.controller.plist
chown root:wheel /Library/LaunchDaemons/local.ipadcharge.controller.plist
chmod 644 /Library/LaunchDaemons/local.ipadcharge.controller.plist
launchctl load /Library/LaunchDaemons/local.ipadcharge.controller.plist
launchctl print system/local.ipadcharge.controller >/dev/null
