// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "Identify.h"

#include <string.h>

namespace rgpu {

namespace {

uint32_t be32(const uint8_t *p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint32_t le32(const uint8_t *p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

} // namespace

bool parsePciLocation(const uint8_t *reg, size_t length, PciLocation *out)
{
    if (!reg || !out || length < 4)
        return false;
    // phys.hi: npt000ss bbbbbbbb dddddfff rrrrrrrr
    const uint32_t hi = be32(reg);
    out->bus = static_cast<uint8_t>((hi >> 16) & 0xff);
    out->device = static_cast<uint8_t>((hi >> 11) & 0x1f);
    out->function = static_cast<uint8_t>((hi >> 8) & 0x7);
    return true;
}

bool readPciCell(const uint8_t *bytes, size_t length, uint32_t *out)
{
    if (!bytes || !out || length < 4)
        return false;
    *out = le32(bytes);
    return true;
}

size_t parseAssignedAddresses(const uint8_t *bytes, size_t length, PciBar *out, size_t max)
{
    if (!bytes || !out)
        return 0;
    constexpr size_t kEntry = 20;
    size_t count = 0;
    for (size_t at = 0; length - at >= kEntry && count < max; at += kEntry) {
        const uint8_t *e = bytes + at;
        const uint32_t hi = be32(e);
        const uint64_t base = (static_cast<uint64_t>(be32(e + 4)) << 32) | be32(e + 8);
        const uint64_t size = (static_cast<uint64_t>(be32(e + 12)) << 32) | be32(e + 16);
        if (size == 0)
            continue;
        PciBar &bar = out[count++];
        bar.configRegister = static_cast<uint8_t>(hi & 0xff);
        bar.space = static_cast<uint8_t>((hi >> 24) & 0x3);
        bar.prefetchable = ((hi >> 30) & 1) != 0;
        bar.base = base;
        bar.length = size;
    }
    return count;
}

bool placeConsole(uint64_t base, uint64_t rowBytes, uint64_t height, const PciBar *bars, size_t count,
                  ConsolePlacement *out)
{
    if (!out)
        return false;
    memset(out, 0, sizeof(*out));
    if (rowBytes == 0 || height == 0 || rowBytes > UINT64_MAX / height)
        return false;
    out->bytes = rowBytes * height;
    if (!bars)
        return true;
    for (size_t i = 0; i < count; i++) {
        const PciBar &bar = bars[i];
        if (bar.space != 2 && bar.space != 3)
            continue;
        if (base < bar.base || base - bar.base > bar.length || bar.length - (base - bar.base) < out->bytes)
            continue;
        out->inside = true;
        out->configRegister = bar.configRegister;
        out->offset = base - bar.base;
        return true;
    }
    return true;
}

IdentifyStatus identifyFromVfct(const uint8_t *vfct, size_t length, uint16_t vendor, uint16_t device,
                                const VfctAddress *address, IdentifyResult *out)
{
    if (!out)
        return IdentifyStatus::NoVfct;
    memset(out, 0, sizeof(*out));
    out->vbiosError = VbiosError::None;
    if (!vfct || length < 4 || vfct[0] != 'V' || vfct[1] != 'F' || vfct[2] != 'C' || vfct[3] != 'T') {
        out->status = IdentifyStatus::NoVfct;
        return out->status;
    }
    const uint8_t *image = nullptr;
    size_t imageLength = 0;
    if (!findVfctImage(vfct, length, vendor, device, &image, &imageLength, address)) {
        out->status = IdentifyStatus::NoImage;
        return out->status;
    }
    out->imageLength = imageLength;
    out->vbiosError = parseVbios(image, imageLength, &out->info);
    if (out->vbiosError != VbiosError::None) {
        memset(&out->info, 0, sizeof(out->info));
        out->status = IdentifyStatus::ParseFailed;
        return out->status;
    }
    out->idMatches = out->info.pciVendor == vendor && out->info.pciDevice == device;
    out->status = IdentifyStatus::Ok;
    return out->status;
}

const char *identifyStatusName(IdentifyStatus status)
{
    switch (status) {
    case IdentifyStatus::Ok: return "ok";
    case IdentifyStatus::NoVfct: return "no VFCT table";
    case IdentifyStatus::NoImage: return "no image for this device in VFCT";
    case IdentifyStatus::ParseFailed: return "image refused by the parser";
    }
    return "?";
}

const char *vbiosErrorName(VbiosError error)
{
    switch (error) {
    case VbiosError::None: return "none";
    case VbiosError::TooShort: return "too short";
    case VbiosError::BadSignature: return "no 55 AA";
    case VbiosError::NoAtomHeader: return "no ATOM header";
    case VbiosError::BadTable: return "table missing or out of bounds";
    case VbiosError::Unsupported: return "unsupported table revision";
    }
    return "?";
}

const char *connectorName(VbiosConnector connector)
{
    switch (connector) {
    case VbiosConnector::Unknown: return "unknown";
    case VbiosConnector::HdmiA: return "HDMI";
    case VbiosConnector::DisplayPort: return "DP";
    case VbiosConnector::Edp: return "eDP";
    case VbiosConnector::UsbC: return "USB-C";
    case VbiosConnector::Dvi: return "DVI";
    }
    return "?";
}

const char *transmitterName(uint8_t transmitter)
{
    static const char *const kNames[] = {"A", "B", "C", "D", "E", "F", "G"};
    return transmitter < sizeof(kNames) / sizeof(kNames[0]) ? kNames[transmitter] : "?";
}

} // namespace rgpu
