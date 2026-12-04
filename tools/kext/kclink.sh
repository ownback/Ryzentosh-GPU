#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# kclink.sh <kext>: links the kext into a COPY of the boot kernel collection with OpenCore's own injector
# (OpenCorePkg Utilities/TestKextInject at the release this machine boots, 1.0.8), as OpenCore does at boot. Local
# only; nothing is booted.
# Writes only under $RYZENTOSH_TEMP/gpu-kclink (default: the control plane's temp/); /System is only read (cp).
# The copies and OpenCore's output image are deleted at the end. The same method as Ryzentosh-WIRELESS W2.
set -eu
KEXT=${1:?usage: kclink.sh <kext>}
OCTAG=1.0.8                                           # the deployed OpenCore (efi-state.yaml: REL-108)
AUDK=dfd5516702b4911f1fc1919a429d637b456df913          # acidanthera/audk, 2026-10-13
ROOT=${RYZENTOSH_ROOT:-$HOME/Projects/Ryzentosh}
WORK=${RYZENTOSH_TEMP:-$ROOT/temp}/gpu-kclink
SRC=${OPENCOREPKG:-$ROOT/repositories/OpenCorePkg}
KC=/System/Library/KernelCollections/BootKernelExtensions.kc
case "$WORK" in /System/*|/Library/*|/Volumes/*) echo "kclink: refusing work dir $WORK"; exit 2;; esac
KEXT=$(cd "$KEXT" && pwd)
NAME=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$KEXT/Contents/Info.plist")
mkdir -p "$WORK"
if [ ! -d "$WORK/OpenCorePkg/.git" ]; then
  git clone -q --shared --no-checkout "$SRC" "$WORK/OpenCorePkg"
fi
if ! git -C "$WORK/OpenCorePkg" rev-parse -q --verify "refs/tags/$OCTAG" >/dev/null; then
  git -C "$WORK/OpenCorePkg" fetch -q https://github.com/acidanthera/OpenCorePkg "refs/tags/$OCTAG:refs/tags/$OCTAG"
fi
git -C "$WORK/OpenCorePkg" -c advice.detachedHead=false checkout -q "refs/tags/$OCTAG"
# The user-mode build needs Acidanthera's UDK beside it (OpenCorePkg User/Makefile, UDK_PATH ../../UDK).
if [ ! -d "$WORK/OpenCorePkg/UDK/.git" ]; then
  git init -q "$WORK/OpenCorePkg/UDK"
fi
if [ "$(git -C "$WORK/OpenCorePkg/UDK" rev-parse -q HEAD 2>/dev/null)" != "$AUDK" ]; then
  git -C "$WORK/OpenCorePkg/UDK" fetch -q --depth 1 https://github.com/acidanthera/audk "$AUDK"
  git -C "$WORK/OpenCorePkg/UDK" -c advice.detachedHead=false checkout -q FETCH_HEAD
fi
make -s -C "$WORK/OpenCorePkg/Utilities/TestKextInject" clean >/dev/null 2>&1 || true
echo "kclink: OpenCorePkg $(git -C "$WORK/OpenCorePkg" log -1 --format=%h), audk $(git -C "$WORK/OpenCorePkg/UDK" log -1 --format=%h)"
make -s -C "$WORK/OpenCorePkg/Utilities/TestKextInject" >/dev/null 2>&1 || make -C "$WORK/OpenCorePkg/Utilities/TestKextInject"
TOOL="$WORK/OpenCorePkg/Utilities/TestKextInject/KextInject"
[ -x "$TOOL" ] || { echo "kclink: $TOOL not built"; exit 1; }
RUN="$WORK/run.$$"; mkdir -p "$RUN"; trap 'rm -rf "$RUN"' EXIT
cp "$KC" "$RUN/BootKernelExtensions.kc"
echo "kclink: boot KC copy of $(sw_vers -buildVersion), sha256 $(shasum -a 256 "$RUN/BootKernelExtensions.kc" | cut -c1-16)"
set +e
( cd "$RUN" && "$TOOL" BootKernelExtensions.kc "$KEXT/Contents/MacOS/$NAME" "$KEXT/Contents/Info.plist" ) > "$RUN/log.txt" 2>&1
rc=$?
set -e
ID=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$KEXT/Contents/Info.plist")
cp "$RUN/log.txt" "$WORK/last-log.txt"
grep -E "\[(OK|FAIL)\].*($NAME|inject complete|Context creation|Got version)" "$RUN/log.txt" | sed "s|$KEXT|<kext>|"
grep -E "for kext $ID" "$RUN/log.txt" | grep -E 'Checking dependency|Ignoring KPI' | sed 's/^OCAK: /  /'
resolved=$(grep -cE "was resolved for kext $ID to " "$RUN/log.txt" || true)
zero=$(grep -cE "was resolved for kext $ID to 0+\$" "$RUN/log.txt" || true)
imports=$(nm -arch x86_64 -u "$KEXT/Contents/MacOS/$NAME" | sort -u | wc -l | tr -d ' ')
echo "kclink: $resolved of $imports imports resolved, $zero to address 0; tool exit $rc (it also applies unrelated quirk patches)"
echo "kclink: full log $WORK/last-log.txt"
grep -q "\[OK\] .*$NAME injected - Success" "$RUN/log.txt" && [ "$zero" = 0 ] && [ "$resolved" = "$imports" ]
