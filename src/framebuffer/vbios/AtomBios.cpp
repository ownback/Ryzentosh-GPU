// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Table layouts: Linux drivers/gpu/drm/amd/include/atomfirmware.h, and include/atombios.h for VFCT (MIT headers), studied
// for the layouts; see PROVENANCE.md.

#include "AtomBios.h"

namespace rgpu {
namespace {

// All reads go through this view: out-of-range offsets read as "absent" instead of memory.
struct View {
    const uint8_t *data;
    size_t size;

    bool has(size_t offset, size_t bytes) const { return offset <= size && bytes <= size - offset; }
    uint8_t u8(size_t o) const { return has(o, 1) ? data[o] : uint8_t{0}; }
    uint16_t u16(size_t o) const { return has(o, 2) ? static_cast<uint16_t>(data[o] | data[o + 1] << 8) : uint16_t{0}; }
    uint32_t u32(size_t o) const { return has(o, 4) ? static_cast<uint32_t>(u16(o)) | static_cast<uint32_t>(u16(o + 2)) << 16 : 0; }
};

// A table's bounds come from its own header and must lie inside the image.
struct Table {
    size_t offset = 0;
    size_t size = 0;
    uint8_t formatRevision = 0;
    uint8_t contentRevision = 0;
    bool present() const { return size != 0; }
};

constexpr size_t kTableHeader = 4;

Table readTable(const View &v, size_t offset)
{
    Table t;
    if (offset == 0 || !v.has(offset, kTableHeader))
        return t;
    const size_t size = v.u16(offset);
    if (size < kTableHeader || !v.has(offset, size))
        return t;
    t.offset = offset;
    t.size = size;
    t.formatRevision = v.u8(offset + 2) & 0x3f; // only the low six bits count, as in Linux and Apple's driver
    t.contentRevision = v.u8(offset + 3) & 0x3f;
    return t;
}

// Data tables by index in the master list.
enum MasterIndex : size_t { kFirmwareInfo = 4, kGpioPinLut = 12, kDisplayObjectInfo = 22, kDceInfo = 27 };

// Object ids: type in bits 12-14, instance in bits 8-10, id in bits 0-7; bits 11 and 15 are reserved.
constexpr uint16_t objectType(uint16_t id) { return static_cast<uint16_t>(id >> 12 & 7); }
constexpr uint8_t objectInstance(uint16_t id) { return static_cast<uint8_t>(id >> 8 & 7); }
constexpr uint8_t objectId(uint16_t id) { return static_cast<uint8_t>(id & 0xff); }
constexpr uint16_t kTypeEncoder = 2, kTypeConnector = 3;

VbiosConnector connectorFor(uint8_t id)
{
    switch (id) {
    case 0x01: case 0x02: case 0x03: case 0x04: return VbiosConnector::Dvi;
    case 0x0c: return VbiosConnector::HdmiA; // 0x0d (HDMI type B) was never used, and Linux doesn't know it either
    case 0x13: return VbiosConnector::DisplayPort;
    case 0x14: return VbiosConnector::Edp;
    case 0x17: return VbiosConnector::UsbC;
    default: return VbiosConnector::Unknown;
    }
}

// Each UNIPHY encoder object stands for a pair of transmitters; the instance says which of the two.
uint8_t transmitterFor(uint16_t encoder)
{
    if (objectType(encoder) != kTypeEncoder || objectInstance(encoder) == 0 || objectInstance(encoder) > 2)
        return 0xff;
    uint8_t pair;
    switch (objectId(encoder)) {
    case 0x1e: pair = 0; break;
    case 0x20: pair = 1; break;
    case 0x21: pair = 2; break;
    case 0x25: // UNIPHY3 has only its first instance (transmitter G)
        if (objectInstance(encoder) != 1)
            return 0xff;
        pair = 3;
        break;
    default: return 0xff;
    }
    return static_cast<uint8_t>(pair * 2 + objectInstance(encoder) - 1);
}

// Which records a list may carry: a display (connector) list and an encoder list have different ones.
enum class RecordList : uint8_t { Display, Encoder };

// The GPIO pin table: the header, then 8-byte entries with the id at +6. Linux (bios_parser2.c, get_gpio_i2c_info) and
// Apple's DC use it when its content revision byte is 1, all eight bits of it, whatever the format revision says, and
// search all of it.
constexpr size_t kGpioEntry = 8;

size_t gpioEntries(const View &v, const Table &t)
{
    return t.present() && v.u8(t.offset + 3) == 1 ? (t.size - kTableHeader) / kGpioEntry : 0;
}

bool gpioTableHas(const View &v, const Table &gpio, uint8_t id)
{
    const size_t count = gpioEntries(v, gpio);
    for (size_t i = 0; i < count; i++)
        if (v.u8(gpio.offset + kTableHeader + i * kGpioEntry + 6) == id)
            return true;
    return false;
}

// The first usable record of each type counts, as in Linux's DC. A record shorter than its structure in atomfirmware.h
// isn't usable. Absent fields stay 0.
struct SeenRecords {
    bool ddc, hpd, connectorCaps, speed, encoderCaps;
};

// Object records: type and size, then the body. The list ends at a 0xff type, or at the end of the table.
void readRecords(const View &v, const Table &t, size_t offset, RecordList list, const Table &gpio, SeenRecords *seen,
                 VbiosPath *path)
{
    if (offset == 0 || offset >= t.size)
        return;
    size_t pos = t.offset + offset;
    const size_t end = t.offset + t.size;
    while (pos + 2 <= end) {
        const uint8_t type = v.u8(pos), size = v.u8(pos + 1);
        if (type == 0xff || size < 2 || size > end - pos)
            return;
        const size_t body = pos + 2, length = size - 2u;
        if (list == RecordList::Encoder) {
            if (type == 20 && length >= 4 && !seen->encoderCaps) {
                seen->encoderCaps = true;
                path->encoderCaps = v.u32(body);
            }
        } else if (type == 1 && length >= 2 && !seen->ddc && gpioTableHas(v, gpio, v.u8(body))) {
            seen->ddc = true; // an id without a GPIO entry names no line
            path->ddcRawId = v.u8(body);
            path->hasDdc = (path->ddcRawId & 0x80) != 0; // only then the id names an I2C pin pair (I2C_HW_CAP)
            path->ddcLine = path->ddcRawId & 0x0f;
        } else if (type == 2 && length >= 2 && !seen->hpd) {
            seen->hpd = true;
            path->hasHpd = true;
            path->hpdPinId = v.u8(body);
            path->hpdPinState = v.u8(body + 1);
        } else if (t.contentRevision == 5 && type == 3 && length >= 2 && !seen->connectorCaps) {
            seen->connectorCaps = true;
            path->connectorCaps = v.u16(body);
        } else if (t.contentRevision == 4 && type == 23 && length >= 4 && !seen->connectorCaps) {
            seen->connectorCaps = true;
            path->connectorCaps = v.u32(body);
        } else if (type == 4 && length >= 6 && !seen->speed) {
            seen->speed = true;
            path->maxSpeedMHz = v.u32(body);
        }
        pos += size;
    }
}

VbiosError readPaths(const View &v, const Table &t, const Table &gpio, VbiosInfo *out)
{
    constexpr size_t kPathsAt = 8, kPathSize = 16;
    if (t.formatRevision != 1 || (t.contentRevision != 4 && t.contentRevision != 5))
        return VbiosError::Unsupported;
    if (t.size < kPathsAt)
        return VbiosError::BadTable;
    out->displayTableRevision = t.contentRevision;
    const uint8_t declared = v.u8(t.offset + 6);
    const size_t fits = (t.size - kPathsAt) / kPathSize;
    const size_t count = declared < fits ? declared : fits;
    for (size_t i = 0; i < count && out->pathCount < kMaxVbiosPaths; i++) {
        const size_t p = t.offset + kPathsAt + i * kPathSize;
        const uint16_t object = v.u16(p), encoder = v.u16(p + 4), tag = v.u16(p + 12);
        // The two revisions agree on these. A path without an encoder is no display path, and one without a device tag
        // isn't wired up: Apple's AmdAtomObjectInfo_V1_4 counts by the former and refuses the latter.
        if (objectType(object) != kTypeConnector || encoder == 0 || tag == 0)
            continue;
        VbiosPath &path = out->paths[out->pathCount];
        path = VbiosPath{};
        path.connector = connectorFor(objectId(object));
        path.connectorInstance = objectInstance(object);
        path.transmitter = transmitterFor(encoder);
        path.deviceTag = tag;
        SeenRecords seen{};
        readRecords(v, t, v.u16(p + 2), RecordList::Display, gpio, &seen, &path);
        if (t.contentRevision == 4) // the encoder's own records; revision 5 has none
            readRecords(v, t, v.u16(p + 8), RecordList::Encoder, gpio, &seen, &path);
        out->pathCount++;
    }
    return VbiosError::None;
}

void readGpios(const View &v, const Table &t, VbiosInfo *out)
{
    const size_t count = gpioEntries(v, t);
    out->gpioTableEntries = static_cast<uint16_t>(count); // at most 8191: the size field has 16 bits
    for (size_t i = 0; i < count && out->gpioCount < kMaxVbiosGpios; i++) {
        const size_t e = t.offset + kTableHeader + i * kGpioEntry;
        VbiosGpio &g = out->gpios[out->gpioCount++];
        g.registerIndex = v.u32(e);
        g.shift = v.u8(e + 4);
        g.maskShift = v.u8(e + 5);
        g.id = v.u8(e + 6);
    }
}

void readPartNumber(const View &v, VbiosInfo *out)
{
    const size_t start = v.u16(0x6e);
    if (v.u8(0x2f) == 0 || start == 0)
        return;
    // The string runs to its terminator; non-printing bytes are cut.
    size_t n = 0;
    while (n + 1 < sizeof(out->partNumber)) {
        const uint8_t c = v.u8(start + n);
        if (c < 0x21 || c > 0x7e)
            break;
        out->partNumber[n++] = static_cast<char>(c);
    }
    out->partNumber[n] = 0;
}

} // namespace

const VbiosGpio *findVbiosGpio(const VbiosInfo &info, uint8_t id)
{
    for (uint8_t i = 0; i < info.gpioCount; i++)
        if (info.gpios[i].id == id)
            return &info.gpios[i];
    return nullptr;
}

namespace {

VbiosError parseInto(const uint8_t *image, size_t length, VbiosInfo *out)
{
    if (image == nullptr || length < 0x80)
        return VbiosError::TooShort;
    if (image[0] != 0x55 || image[1] != 0xaa)
        return VbiosError::BadSignature;
    const size_t size = static_cast<size_t>(image[2]) * 512; // the image's own size is the bound, as in Apple's driver
    if (size < 0x80 || size > length)
        return VbiosError::TooShort;
    uint8_t sum = 0;
    for (size_t i = 0; i < size; i++)
        sum = static_cast<uint8_t>(sum + image[i]);
    out->checksumOk = sum == 0; // a patched image is still usable: Linux doesn't check the sum either
    const View v{image, size};

    const size_t rom = v.u16(0x48);
    if (rom == 0 || !v.has(rom, 0x24) || v.u32(rom + 4) != 0x4d4f5441u) // "ATOM"
        return VbiosError::NoAtomHeader;
    const size_t pci = v.u16(0x18);
    if (v.has(pci, 8) && v.u32(pci) == 0x52494350u) { // "PCIR"
        out->pciVendor = v.u16(pci + 4);
        out->pciDevice = v.u16(pci + 6);
    }
    readPartNumber(v, out);

    const Table master = readTable(v, v.u16(rom + 0x20));
    if (!master.present())
        return VbiosError::BadTable;
    const auto table = [&](size_t index) {
        const size_t at = kTableHeader + index * 2;
        return at + 2 <= master.size ? readTable(v, v.u16(master.offset + at)) : Table{};
    };

    const Table firmware = table(kFirmwareInfo);
    if (firmware.present() && firmware.formatRevision == 3 && firmware.size >= 16) {
        out->firmwareRevision = v.u32(firmware.offset + 4);
        out->bootupEngineKHz = v.u32(firmware.offset + 8) * 10;
        out->bootupMemoryKHz = v.u32(firmware.offset + 12) * 10;
    }
    const Table dce = table(kDceInfo);
    if (dce.present() && dce.formatRevision == 4 && dce.size >= 16) {
        out->bootupDispclkKHz = v.u32(dce.offset + 8) * 10;
        out->dceRefclkKHz = static_cast<uint32_t>(v.u16(dce.offset + 12)) * 10;
        out->i2cRefclkKHz = static_cast<uint32_t>(v.u16(dce.offset + 14)) * 10;
    }
    const Table gpio = table(kGpioPinLut);
    readGpios(v, gpio, out);
    const Table objects = table(kDisplayObjectInfo);
    if (!objects.present())
        return VbiosError::BadTable;
    return readPaths(v, objects, gpio, out);
}

} // namespace

VbiosError parseVbios(const uint8_t *image, size_t length, VbiosInfo *out)
{
    *out = VbiosInfo{};
    const VbiosError error = parseInto(image, length, out);
    if (error != VbiosError::None)
        *out = VbiosInfo{}; // never a partly filled result
    return error;
}

bool findVfctImage(const uint8_t *table, size_t length, uint16_t vendor, uint16_t device, const uint8_t **image,
                   size_t *imageLength, const VfctAddress *address)
{
    constexpr size_t kHeader = 28; // bus, device, function, vendor, device, subsystem ids, revision, image length
    constexpr size_t kFirstHeaderAt = 0x4c; // the ACPI table header and the fields before the images
    if (table == nullptr || length < kFirstHeaderAt || table[0] != 'V' || table[1] != 'F' || table[2] != 'C'
        || table[3] != 'T')
        return false;
    const View v{table, length};
    const size_t declared = v.u32(4);
    const View bounded{table, declared < length ? declared : length};
    const size_t first = bounded.u32(0x34); // offset of the first image header
    if (first < kFirstHeaderAt)
        return false;
    // Device and function must match when the caller knows them; the bus number is only a preference, because it can
    // change between boots.
    const auto find = [&](bool needBus) {
        for (size_t pos = first; bounded.has(pos, kHeader);) {
            const size_t bytes = bounded.u32(pos + 24);
            if (bytes == 0) {
                pos += kHeader; // an empty entry is skipped
                continue;
            }
            if (!bounded.has(pos + kHeader, bytes))
                return false;
            if (bounded.u16(pos + 12) == vendor && bounded.u16(pos + 14) == device
                && (address == nullptr
                    || (bounded.u32(pos + 4) == address->device && bounded.u32(pos + 8) == address->function
                        && (!needBus || bounded.u32(pos) == address->bus)))) {
                *image = table + pos + kHeader;
                *imageLength = bytes;
                return true;
            }
            pos += kHeader + bytes;
        }
        return false;
    };
    if (address != nullptr && find(true))
        return true;
    return find(false);
}

} // namespace rgpu
