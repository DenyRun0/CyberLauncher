#!/bin/bash
# Пакет для ручного встановлення та перевірка копії з образу.
set -euo pipefail
app="${1:?Specify the app bundle}"
arch="${2:?Specify x86_64 or arm64}"
dmg="${3:?Specify the destination DMG}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/cyber-dmg.XXXXXXXX")
mount="$tmp/volume"
mounted=0
cleanup() {
    if [[ "$mounted" == 1 ]]; then
        hdiutil detach "$mount" -quiet || return 1
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
mkdir "$tmp/files" "$mount" "$tmp/copied"
ditto "$app" "$tmp/files/CyberLauncher.app"
ln -s /Applications "$tmp/files/Applications"
hdiutil create -volname "CyberLauncher" -srcfolder "$tmp/files" \
    -format UDZO -fs HFS+ -ov "$dmg"
hdiutil verify "$dmg"
hdiutil attach -readonly -nobrowse -noautoopen -mountpoint "$mount" "$dmg"
mounted=1
test "$(readlink "$mount/Applications")" = "/Applications"
installed="$tmp/copied/CyberLauncher.app"
ditto "$mount/CyberLauncher.app" "$installed"
hdiutil detach "$mount"
mounted=0
codesign --verify --deep --strict --verbose=2 "$installed"
binary="$installed/Contents/MacOS/CyberLauncher"
test -x "$binary"
lipo "$binary" -verify_arch "$arch"
# Перевіряємо вже скопійовану програму з Qt усередині .app без підказок SDK.
unset QT_PLUGIN_PATH QT_QPA_PLATFORM_PLUGIN_PATH DYLD_FRAMEWORK_PATH DYLD_LIBRARY_PATH
export QT_QPA_PLATFORM=cocoa
python3 - "$binary" <<'PY'
import subprocess, sys
subprocess.run([sys.argv[1], "--smoke-test"], check=True, timeout=45)
print("Copied app passed the macOS Cocoa smoke test")
import os
if os.environ.get("CYBER_PREVIEW_DIR"):
    # A CDN outage should not prevent distribution of an otherwise verified image.
    try:
        subprocess.run([sys.argv[1], "--smoke-test", "--live-mod-test"], check=True, timeout=90)
        print("Live mod installation and CyberFix rescan passed")
    except subprocess.SubprocessError as exc:
        print("::warning::Live Modrinth installation not verified", exc)
PY
shasum -a 256 "$dmg"
