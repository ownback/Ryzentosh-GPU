#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# check_q7probe_plist.py <Info.plist> <Q7Logic.h>: the Q7b probe's personalities are what ADR-0001 Q7b needs and the
# bundle can't be mistaken for RyzentoshGPU.kext. Reads only.
import plistlib
import re
import sys

GPU_MATCH = "0x744c1002"
errors = []


def check(ok, what):
    if not ok:
        errors.append(what)


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: check_q7probe_plist.py <Info.plist> <Q7Logic.h>")
    with open(sys.argv[1], "rb") as f:
        plist = plistlib.load(f)
    with open(sys.argv[2], encoding="utf-8") as f:
        header = f.read()

    bundle = plist.get("CFBundleIdentifier")
    check(bundle == "com.ryzentosh.gpu.q7probe", "CFBundleIdentifier is %r" % bundle)
    check(bundle != "com.ryzentosh.gpu", "the bundle ID is RyzentoshGPU.kext's")
    check(plist.get("CFBundleExecutable") == "RyzentoshQ7Probe", "CFBundleExecutable")
    check("OSBundleRequired" not in plist, "OSBundleRequired is set")
    version = re.search(r'kVersion = "([^"]+)"', header)
    check(version and plist.get("CFBundleVersion") == version.group(1), "CFBundleVersion differs from q7::kVersion")
    libs = set(plist.get("OSBundleLibraries", {}))
    check(libs == {"com.apple.kpi.iokit", "com.apple.kpi.libkern", "com.apple.kpi.mach"},
          "OSBundleLibraries are %s" % sorted(libs))

    personalities = plist.get("IOKitPersonalities", {})
    check(len(personalities) == 3, "%d personalities, expected 3" % len(personalities))
    by_name = {}
    for key, p in personalities.items():
        check(p.get("CFBundleIdentifier") == bundle, "%s: CFBundleIdentifier" % key)
        by_name.setdefault(p.get("RGPUQ7Personality"), []).append((key, p))
    for name in ("plain", "gated", "recorder"):
        check(len(by_name.get(name, [])) == 1, "exactly one personality named %r" % name)

    for name in ("plain", "gated"):
        for key, p in by_name.get(name, []):
            check(p.get("IOClass") == "RyzentoshQ7Probe", "%s: IOClass" % key)
            check(p.get("IOProviderClass") == "IOPCIDevice", "%s: IOProviderClass" % key)
            check(p.get("IOPCIPrimaryMatch") == GPU_MATCH, "%s: IOPCIPrimaryMatch" % key)
            check(p.get("IOMatchCategory") == "IOFramebuffer", "%s: IOMatchCategory" % key)
            score = p.get("IOProbeScore")
            check(type(score) is int and score == 30000, "%s: IOProbeScore is %r" % (key, score))
            gate = p.get("IOPropertyMatch")
            if name == "gated":
                check(gate == {"rgpu-gate": b"\x01"}, "%s: IOPropertyMatch is %r" % (key, gate))
            else:
                check(gate is None, "%s: has an IOPropertyMatch" % key)

    for key, p in by_name.get("recorder", []):
        check(p.get("IOClass") == "RyzentoshQ7Recorder", "%s: IOClass" % key)
        check(p.get("IOProviderClass") == "IOResources", "%s: IOProviderClass" % key)
        check(p.get("IOResourceMatch") == "IOKit", "%s: IOResourceMatch" % key)
        category = p.get("IOMatchCategory")
        check(category and category not in ("IOFramebuffer", "IODefaultMatchCategory"),
              "%s: IOMatchCategory is %r" % (key, category))
        check("IOPCIPrimaryMatch" not in p and "IOPropertyMatch" not in p, "%s: matches a device" % key)

    if errors:
        print("q7probe plist:")
        for e in errors:
            print("  " + e)
        sys.exit(1)
    print("q7probe plist: 2 GPU personalities in IOFramebuffer at 30000 (gated on rgpu-gate = <01>), recorder on "
          "IOResources in its own category, no OSBundleRequired, bundle %s" % bundle)


main()
