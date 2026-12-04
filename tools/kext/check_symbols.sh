#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# check_symbols.sh <kext> <KDK>: every undefined symbol of the kext's binary must be exported by one of the libraries its
# Info.plist declares (OSBundleLibraries), as the pinned KDK lists them. OpenCore resolves a missing data import to 0
# without failing the link (Ryzentosh-WIRELESS STATE, W2), so this is the guard for data imports. Reads only.
set -eu
KEXT=${1:?usage: check_symbols.sh <kext> <KDK>}; KDK=${2:?usage: check_symbols.sh <kext> <KDK>}
EXT="$KDK/System/Library/Extensions"
[ -d "$EXT" ] || { echo "symbols: no KDK at $KDK (set KDK=...)"; exit 2; }
BIN="$KEXT/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$KEXT/Contents/Info.plist")"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/rgpu-symbols.XXXXXX"); trap 'rm -rf "$TMP"' EXIT
libs=$(/usr/libexec/PlistBuddy -c 'Print :OSBundleLibraries' "$KEXT/Contents/Info.plist" | awk -F' = ' '/=/{gsub(/ /,"",$1); print $1}')
: > "$TMP/exports"
for id in $libs; do
  case "$id" in
    com.apple.kpi.iokit) f="$EXT/System.kext/PlugIns/IOKit.kext/IOKit";;
    com.apple.kpi.libkern) f="$EXT/System.kext/PlugIns/Libkern.kext/Libkern";;
    com.apple.kpi.mach) f="$EXT/System.kext/PlugIns/Mach.kext/Mach";;
    com.apple.kpi.bsd) f="$EXT/System.kext/PlugIns/BSDKernel.kext/BSDKernel";;
    com.apple.kpi.unsupported) f="$EXT/System.kext/PlugIns/Unsupported.kext/Unsupported";;
    com.apple.iokit.IOPCIFamily) f="$EXT/IOPCIFamily.kext/Contents/MacOS/IOPCIFamily";;
    com.apple.iokit.IOACPIFamily) f="$EXT/IOACPIFamily.kext/Contents/MacOS/IOACPIFamily";;
    *) echo "symbols: no KDK mapping for $id"; exit 1;;
  esac
  [ -f "$f" ] || { echo "symbols: $f missing"; exit 1; }
  # Symbol sets list their exports as indirect symbols, families as defined ones: take every external name.
  nm -arch x86_64 -g "$f" | awk '{ n = $NF; sub(/\)$/, "", n); print n }' >> "$TMP/exports"
  nm -arch x86_64 -m "$f" 2>/dev/null | awk '/\(indirect for/ { print $(NF-2) }' >> "$TMP/exports"
done
sort -u "$TMP/exports" -o "$TMP/exports"
nm -arch x86_64 -u "$BIN" | sort -u > "$TMP/imports"
missing=$(comm -23 "$TMP/imports" "$TMP/exports")
n=$(wc -l < "$TMP/imports" | tr -d ' ')
if [ -n "$missing" ]; then
  echo "symbols: imported but not exported by a declared library ($(echo "$missing" | wc -l | tr -d ' ') of $n):"
  echo "$missing" | c++filt | sed 's/^/  /'
  exit 1
fi
echo "symbols: all $n imports are exported by the declared libraries ($(echo $libs | tr '\n' ' '))"
