// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Reads what the display code needs from an AMD video BIOS image: which connectors exist, and which transmitter, AUX/DDC
// line and HPD pin each one uses. Read-only and bounds-checked; the image is untrusted input.

#ifndef RYZENTOSH_GPU_ATOM_BIOS_H
#define RYZENTOSH_GPU_ATOM_BIOS_H

#include <stddef.h>
#include <stdint.h>

namespace rgpu {

enum class VbiosError : uint8_t {
    None,
    TooShort,
    BadSignature,  // no 55 AA
    NoAtomHeader,  // not an ATOM BIOS
    BadTable,      // a table this parser needs is missing or out of bounds
    Unsupported,   // a table revision this parser doesn't know
};

// One entry of the GPIO pin table.
struct VbiosGpio {
    uint32_t registerIndex; // dword register offset of the data register
    uint8_t shift;
    uint8_t maskShift;
    uint8_t id;             // bit 7 set: an I2C/AUX line, low 4 bits are its number
};

enum class VbiosConnector : uint8_t { Unknown, HdmiA, DisplayPort, Edp, UsbC, Dvi };

// A path can lack a DDC line or an HPD pin. Apple's driver doesn't use such a path (AmdAtomObjectInfo_V1_4::
// populateConnectorEntry asks for both records); the caller decides.
struct VbiosPath {
    VbiosConnector connector;
    uint8_t connectorInstance; // the connector object's instance number, from 1
    uint8_t transmitter;       // 0 = UNIPHY A, 1 = B, ... ; 0xff = unknown encoder
    bool hasDdc;
    uint8_t ddcLine;           // AUX/DDC line number, from 0; valid when hasDdc
    uint8_t ddcRawId;          // the record's GPIO id
    bool hasHpd;
    uint8_t hpdPinId;          // GPIO id of the hot-plug pin
    uint8_t hpdPinState;       // the level that means plugged in
    uint16_t deviceTag;
    uint32_t connectorCaps;    // 0 when there is no record
    uint32_t maxSpeedMHz;      // 0 when there is no record
    uint32_t encoderCaps;      // 0 when there is no record (object table revision 5 has none)
};

// encoderCaps bits (enum atom_encoder_caps_def; the FRL ones are in no header yet, only in bios_parser2.c).
enum VbiosEncoderCaps : uint32_t {
    kEncoderHbr2 = 1u << 1,
    kEncoderHdmi6G = 1u << 2,
    kEncoderHbr3 = 1u << 3,
    kEncoderDp2 = 1u << 4,
    kEncoderUsbC = 1u << 8,
    kEncoderHdmiFrl = 1u << 9,
    kEncoderHdmiFrl8G = 1u << 10,
    kEncoderHdmiFrl10G = 1u << 11,
    kEncoderHdmiFrl12G = 1u << 12,
};

constexpr size_t kMaxVbiosPaths = 8;
constexpr size_t kMaxVbiosGpios = 64;

struct VbiosInfo {
    bool checksumOk;     // the image's byte sum is 0. Apple's driver refuses any other image (validateAtomBiosImage),
                         // Linux doesn't look at it. The caller decides
    char partNumber[32]; // for example "113-..."; empty when absent
    uint16_t pciVendor;
    uint16_t pciDevice;
    uint32_t firmwareRevision;
    uint32_t bootupEngineKHz;
    uint32_t bootupMemoryKHz;
    uint32_t bootupDispclkKHz; // 0 when there is no display engine table
    uint32_t dceRefclkKHz;
    uint32_t i2cRefclkKHz;
    uint8_t displayTableRevision;
    uint16_t gpioTableEntries; // all entries of the GPIO table; 0 unless its content revision byte is 1
    uint8_t gpioCount;         // the first kMaxVbiosGpios of them are copied. DDC records are checked against all of them
    VbiosGpio gpios[kMaxVbiosGpios];
    uint8_t pathCount;
    VbiosPath paths[kMaxVbiosPaths]; // connectors with an encoder and a device tag; other entries are skipped
};

VbiosError parseVbios(const uint8_t *image, size_t length, VbiosInfo *out);

// The PCI address of a device, for tables with several identical cards. The bus number is only a preference.
struct VfctAddress {
    uint32_t bus, device, function;
};

// Finds one device's image in an ACPI VFCT table. *image points into the table, so the caller keeps the table's OSData (see
// INTERFACES.md). A device can have no image: the firmware lists the GPUs it started. Without an address the first match
// wins.
bool findVfctImage(const uint8_t *table, size_t length, uint16_t vendor, uint16_t device, const uint8_t **image,
                   size_t *imageLength, const VfctAddress *address = nullptr);

// The copied GPIO entry with this id, or nullptr. When gpioTableEntries > gpioCount, an id can lie beyond the copy.
const VbiosGpio *findVbiosGpio(const VbiosInfo &info, uint8_t id);

} // namespace rgpu

#endif
