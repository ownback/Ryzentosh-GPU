// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "RyzentoshGPUIdentify.h"

#include <IOKit/IOPlatformExpert.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <os/log.h>
#include <pexpert/pexpert.h>

using namespace rgpu;

// The SDK marks IOPCIDevice "Use PCIDriverKit". DriverKit has no graphics family, so a GPU driver is a kernel kext
// (ADR-0001, "Options considered and rejected"; RB-0004a).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

OSDefineMetaClassAndStructors(RyzentoshGPUIdentify, IOService);

namespace {

// Test-only switches (ADR-0001 Decision 9, "Boot-arg gate"; removal: issue #35). The kill switch is checked first and
// wins; it is the one every later RyzentoshGPU component checks too. Neither name may contain "-phx": the phxboot
// daemon matches " -phxhotplugoff " and " -phxdpwatchoff " in kern.bootargs (RB-0009).
constexpr const char *kKillSwitch = "-rgpuoff";
constexpr const char *kGate = "-rgpuidentify";
constexpr const char *kReportKey = "RyzentoshGPU Identify";

os_log_t gLog;

os_log_t logger()
{
    // Created once; a value is always returned (os_log_create's contract). Matching calls probe/start serially for
    // one provider, and the only device this personality matches is the single RX 7900 XTX.
    if (!gLog)
        gLog = os_log_create("com.ryzentosh.gpu", "identify");
    return gLog;
}

bool bootArgPresent(const char *name)
{
    uint32_t value = 0;
    return PE_parse_boot_argn(name, &value, sizeof(value));
}

void putNumber(OSDictionary *dict, const char *key, unsigned long long value, unsigned int bits)
{
    if (!dict)
        return;
    if (OSNumber *n = OSNumber::withNumber(value, bits)) {
        dict->setObject(key, n);
        n->release();
    }
}

void putString(OSDictionary *dict, const char *key, const char *value)
{
    if (!dict || !value)
        return;
    if (OSString *s = OSString::withCString(value)) {
        dict->setObject(key, s);
        s->release();
    }
}

void putBool(OSDictionary *dict, const char *key, bool value)
{
    if (dict)
        dict->setObject(key, value ? kOSBooleanTrue : kOSBooleanFalse);
}

// The first bytes of an OSData property (at most capacity), copied out under a retain so a concurrent replacement can't
// free them under us. A longer property is not an error: "reg" is 20 bytes per entry and only its first cell is needed
// (120 bytes on this card, 25G241), and a longer "assigned-addresses" is cut to whole entries by its parser.
bool copyDataProperty(IORegistryEntry *entry, const char *key, uint8_t *buffer, size_t capacity, size_t *length)
{
    *length = 0;
    OSObject *object = entry->copyProperty(key);
    if (!object)
        return false;
    bool ok = false;
    if (OSData *data = OSDynamicCast(OSData, object)) {
        const void *bytes = data->getBytesNoCopy();
        const size_t n = data->getLength();
        if (bytes) {
            *length = n < capacity ? n : capacity;
            memcpy(buffer, bytes, *length);
            ok = true;
        }
    }
    object->release();
    return ok;
}

uint32_t pciCell(IORegistryEntry *entry, const char *key, bool *ok)
{
    uint8_t bytes[8];
    size_t length = 0;
    uint32_t value = 0;
    *ok = copyDataProperty(entry, key, bytes, sizeof(bytes), &length) && readPciCell(bytes, length, &value);
    return value;
}

} // namespace

IOService *RyzentoshGPUIdentify::probe(IOService *provider, SInt32 *score)
{
    if (bootArgPresent(kKillSwitch)) {
        os_log(logger(), "RyzentoshGPU: identify: kill switch %{public}s set: not started", kKillSwitch);
        return nullptr;
    }
    if (!bootArgPresent(kGate)) {
        os_log(logger(), "RyzentoshGPU: identify: boot-arg %{public}s absent: not started", kGate);
        return nullptr;
    }
    if (!OSDynamicCast(IOPCIDevice, provider))
        return nullptr;
    return IOService::probe(provider, score);
}

bool RyzentoshGPUIdentify::start(IOService *provider)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci)
        return false;
    // Allocated before IOService::start, so no failure path runs after it.
    OSDictionary *report = OSDictionary::withCapacity(8);
    if (!report) {
        os_log_error(logger(), "RyzentoshGPU: identify: no memory for the report: not started");
        return false;
    }
    if (!IOService::start(provider)) {
        report->release();
        return false;
    }
    os_log(logger(), "RyzentoshGPU: identify: start (rung 1, boot-arg %{public}s): read-only, no register, "
                     "configuration-space or VRAM access",
           kGate);

    PciLocation location = {};
    uint16_t vendor = 0, device = 0;
    const bool haveLocation = identifyPci(pci, report, &location, &vendor, &device);
    identifyConsole(report);
    identifyVbios(pci, report, location, haveLocation, vendor, device);
    putString(report, "Gate", kGate);
    putString(report, "Status", identifyStatusName(fResult.status));
    setProperty(kReportKey, report);
    report->release();
    os_log(logger(), "RyzentoshGPU: identify: done: %{public}s; properties under \"%{public}s\" (ioreg -l -w0 -r -c "
                     "RyzentoshGPUIdentify)",
           identifyStatusName(fResult.status), kReportKey);
    // Not registerService(): nothing is meant to match on this object. It stays attached so the properties stay.
    return true;
}

void RyzentoshGPUIdentify::stop(IOService *provider)
{
    // start() acquires nothing beyond its own properties, which go with the object.
    IOService::stop(provider);
}

// Fills fBars/fBarCount. Returns whether the location ("reg") was there.
bool RyzentoshGPUIdentify::identifyPci(IOPCIDevice *pci, OSDictionary *report, PciLocation *location,
                                       uint16_t *vendor, uint16_t *device)
{
    OSDictionary *dict = OSDictionary::withCapacity(8);
    uint8_t reg[20]; // the first entry: phys.hi holds the location
    size_t length = 0;
    const bool haveLocation = copyDataProperty(pci, "reg", reg, sizeof(reg), &length) &&
                              parsePciLocation(reg, length, location);
    bool okVendor = false, okDevice = false, okRevision = false, okSubVendor = false, okSub = false, okClass = false;
    const uint32_t vendorId = pciCell(pci, "vendor-id", &okVendor);
    const uint32_t deviceId = pciCell(pci, "device-id", &okDevice);
    const uint32_t revision = pciCell(pci, "revision-id", &okRevision);
    const uint32_t subVendor = pciCell(pci, "subsystem-vendor-id", &okSubVendor);
    const uint32_t subsystem = pciCell(pci, "subsystem-id", &okSub);
    const uint32_t classCode = pciCell(pci, "class-code", &okClass);
    *vendor = static_cast<uint16_t>(vendorId);
    *device = static_cast<uint16_t>(deviceId);
    if (haveLocation) {
        putNumber(dict, "Bus", location->bus, 8);
        putNumber(dict, "Device", location->device, 8);
        putNumber(dict, "Function", location->function, 8);
    }
    if (okVendor) putNumber(dict, "VendorID", vendorId & 0xffff, 16);
    if (okDevice) putNumber(dict, "DeviceID", deviceId & 0xffff, 16);
    if (okRevision) putNumber(dict, "RevisionID", revision & 0xff, 8);
    if (okSubVendor) putNumber(dict, "SubsystemVendorID", subVendor & 0xffff, 16);
    if (okSub) putNumber(dict, "SubsystemID", subsystem & 0xffff, 16);
    if (okClass) putNumber(dict, "ClassCode", classCode & 0xffffff, 32);
    os_log(logger(), "RyzentoshGPU: identify: pci %u:%u.%u %04x:%04x rev %02x subsystem %04x:%04x class %06x%{public}s",
           location->bus, location->device, location->function, vendorId & 0xffff, deviceId & 0xffff,
           revision & 0xff, subVendor & 0xffff, subsystem & 0xffff, classCode & 0xffffff,
           haveLocation && okVendor && okDevice ? "" : " (some properties missing)");

    // The BARs as IOPCIFamily assigned them ("assigned-addresses"): addresses only, nothing is mapped.
    uint8_t assigned[20 * kMaxPciBars];
    size_t barCount = 0;
    if (copyDataProperty(pci, "assigned-addresses", assigned, sizeof(assigned), &length))
        barCount = parseAssignedAddresses(assigned, length, fBars, kMaxPciBars);
    OSArray *bars = OSArray::withCapacity(kMaxPciBars);
    for (size_t i = 0; i < barCount; i++) {
        const PciBar &bar = fBars[i];
        os_log(logger(), "RyzentoshGPU: identify: bar reg 0x%02x space %u%{public}s base 0x%llx length 0x%llx",
               bar.configRegister, bar.space, bar.prefetchable ? " prefetchable" : "",
               static_cast<unsigned long long>(bar.base), static_cast<unsigned long long>(bar.length));
        OSDictionary *entry = OSDictionary::withCapacity(5);
        putNumber(entry, "Register", bar.configRegister, 8);
        putNumber(entry, "Space", bar.space, 8);
        putBool(entry, "Prefetchable", bar.prefetchable);
        putNumber(entry, "Base", bar.base, 64);
        putNumber(entry, "Length", bar.length, 64);
        if (bars && entry)
            bars->setObject(entry);
        if (entry)
            entry->release();
    }
    if (barCount == 0)
        os_log(logger(), "RyzentoshGPU: identify: no BARs in assigned-addresses");
    if (dict && bars)
        dict->setObject("BARs", bars);
    if (bars)
        bars->release();
    if (dict) {
        report->setObject("PCI", dict);
        dict->release();
    }
    fBarCount = barCount; // kept for the console placement
    return haveLocation;
}

void RyzentoshGPUIdentify::identifyConsole(OSDictionary *report)
{
    // The boot console: the framebuffer GOP left, as the booter described it to the kernel. getConsoleInfo() is
    // IOPlatformExpert's (AppleACPIPlatformExpert doesn't override it, KDK 25G241); it reads PE_state, not hardware.
    IOPlatformExpert *platform = getPlatform();
    PE_Video video;
    memset(&video, 0, sizeof(video));
    const IOReturn ret = platform ? platform->getConsoleInfo(&video) : kIOReturnNotReady;
    OSDictionary *dict = OSDictionary::withCapacity(10);
    if (ret != kIOReturnSuccess) {
        os_log(logger(), "RyzentoshGPU: identify: console: no description (0x%x)", ret);
        putNumber(dict, "Error", static_cast<uint32_t>(ret), 32);
    } else {
        putNumber(dict, "Base", video.v_baseAddr, 64);
        putNumber(dict, "RowBytes", video.v_rowBytes, 64);
        putNumber(dict, "Width", video.v_width, 64);
        putNumber(dict, "Height", video.v_height, 64);
        putNumber(dict, "Depth", video.v_depth, 64);
        putNumber(dict, "Display", video.v_display, 64);
        ConsolePlacement place;
        const bool sized = placeConsole(video.v_baseAddr, video.v_rowBytes, video.v_height, fBars, fBarCount, &place);
        if (sized)
            putNumber(dict, "Bytes", place.bytes, 64);
        if (place.inside) {
            putNumber(dict, "BAR", place.configRegister, 8);
            putNumber(dict, "Offset", place.offset, 64);
        }
        os_log(logger(), "RyzentoshGPU: identify: console: base 0x%llx %lux%lu depth %lu rowBytes %lu display %lu",
               static_cast<unsigned long long>(video.v_baseAddr), video.v_width, video.v_height, video.v_depth,
               video.v_rowBytes, video.v_display);
        if (place.inside)
            os_log(logger(), "RyzentoshGPU: identify: console: in bar reg 0x%02x at offset 0x%llx, %llu bytes",
                   place.configRegister, static_cast<unsigned long long>(place.offset),
                   static_cast<unsigned long long>(place.bytes));
        else
            os_log(logger(), "RyzentoshGPU: identify: console: not inside one memory bar (%llu bytes)",
                   static_cast<unsigned long long>(place.bytes));
    }
    if (dict) {
        report->setObject("Console", dict);
        dict->release();
    }
}

void RyzentoshGPUIdentify::identifyVbios(IOPCIDevice *pci, OSDictionary *report, const PciLocation &location,
                                         bool haveLocation, uint16_t vendor, uint16_t device)
{
    // VFCT through the GPU's own ACPI node ("acpi-device" on the PCI nub). IOACPIPlatformDevice::getACPITableData is
    // public (the platform expert's is protected) and hands the name to AppleACPIPlatformExpert::getACPITableData,
    // which looks it up in its table dictionary (OSDictionary::getObject, KDK 25G241): the OSData is borrowed, so it
    // is retained only while it is read.
    memset(&fResult, 0, sizeof(fResult));
    fResult.status = IdentifyStatus::NoVfct;
    OSDictionary *dict = OSDictionary::withCapacity(6);
    OSObject *node = pci->copyProperty("acpi-device");
    IOACPIPlatformDevice *acpi = OSDynamicCast(IOACPIPlatformDevice, node);
    const OSData *table = acpi ? acpi->getACPITableData("VFCT", 0) : nullptr;
    size_t tableLength = 0;
    if (table) {
        table->retain();
        tableLength = table->getLength();
        const VfctAddress address = {location.bus, location.device, location.function};
        identifyFromVfct(static_cast<const uint8_t *>(table->getBytesNoCopy()), tableLength, vendor, device,
                         haveLocation ? &address : nullptr, &fResult);
        table->release();
    }
    putString(dict, "Status", identifyStatusName(fResult.status));
    putNumber(dict, "TableLength", tableLength, 64);
    putNumber(dict, "ImageLength", fResult.imageLength, 64);
    if (fResult.status == IdentifyStatus::ParseFailed)
        putString(dict, "ParseError", vbiosErrorName(fResult.vbiosError));
    os_log(logger(), "RyzentoshGPU: identify: vfct: %{public}s (%{public}s; table %llu bytes, image %llu bytes, "
                     "parser: %{public}s)",
           identifyStatusName(fResult.status), acpi ? "from the GPU's ACPI node" : "the PCI nub has no acpi-device",
           static_cast<unsigned long long>(tableLength), static_cast<unsigned long long>(fResult.imageLength),
           vbiosErrorName(fResult.vbiosError));
    if (node)
        node->release();
    if (dict) {
        report->setObject("VFCT", dict);
        dict->release();
    }
    if (fResult.status != IdentifyStatus::Ok)
        return;

    const VbiosInfo &info = fResult.info;
    char part[sizeof(info.partNumber) + 1];
    memcpy(part, info.partNumber, sizeof(info.partNumber));
    part[sizeof(info.partNumber)] = 0;
    OSDictionary *vbios = OSDictionary::withCapacity(12);
    putBool(vbios, "ChecksumOK", info.checksumOk);
    putBool(vbios, "IDsMatch", fResult.idMatches);
    putString(vbios, "PartNumber", part);
    putNumber(vbios, "VendorID", info.pciVendor, 16);
    putNumber(vbios, "DeviceID", info.pciDevice, 16);
    putNumber(vbios, "FirmwareRevision", info.firmwareRevision, 32);
    putNumber(vbios, "BootupEngineKHz", info.bootupEngineKHz, 32);
    putNumber(vbios, "BootupMemoryKHz", info.bootupMemoryKHz, 32);
    putNumber(vbios, "BootupDispclkKHz", info.bootupDispclkKHz, 32);
    putNumber(vbios, "DceRefclkKHz", info.dceRefclkKHz, 32);
    putNumber(vbios, "I2cRefclkKHz", info.i2cRefclkKHz, 32);
    putNumber(vbios, "DisplayTableRevision", info.displayTableRevision, 8);
    putNumber(vbios, "GPIOCount", info.gpioCount, 8);
    os_log(logger(), "RyzentoshGPU: identify: vbios: checksum %{public}s, ids %04x:%04x (%{public}s), part "
                     "%{public}s, firmware 0x%x, boot sclk %u kHz mclk %u kHz dispclk %u kHz, dce ref %u kHz, i2c ref "
                     "%u kHz, display table rev %u, %u gpio, %u paths",
           info.checksumOk ? "ok" : "BAD", info.pciVendor, info.pciDevice, fResult.idMatches ? "match" : "MISMATCH",
           part, info.firmwareRevision, info.bootupEngineKHz, info.bootupMemoryKHz, info.bootupDispclkKHz,
           info.dceRefclkKHz, info.i2cRefclkKHz, info.displayTableRevision, info.gpioCount, info.pathCount);

    OSArray *paths = OSArray::withCapacity(info.pathCount);
    for (size_t i = 0; i < info.pathCount && i < kMaxVbiosPaths; i++) {
        const VbiosPath &p = info.paths[i];
        OSDictionary *entry = OSDictionary::withCapacity(10);
        putString(entry, "Connector", connectorName(p.connector));
        putNumber(entry, "Instance", p.connectorInstance, 8);
        putString(entry, "Transmitter", transmitterName(p.transmitter));
        if (p.hasDdc)
            putNumber(entry, "DDCLine", p.ddcLine, 8);
        if (p.hasHpd) {
            putNumber(entry, "HPDPin", p.hpdPinId, 8);
            putNumber(entry, "HPDLevel", p.hpdPinState, 8);
        }
        putNumber(entry, "DeviceTag", p.deviceTag, 16);
        putNumber(entry, "ConnectorCaps", p.connectorCaps, 32);
        putNumber(entry, "MaxSpeed", p.maxSpeedMHz, 32);
        putNumber(entry, "EncoderCaps", p.encoderCaps, 32);
        if (paths && entry)
            paths->setObject(entry);
        if (entry)
            entry->release();
        os_log(logger(), "RyzentoshGPU: identify: path %u: %{public}s %u, UNIPHY %{public}s, ddc %d, hpd %d "
                         "(level %u), tag 0x%04x, caps 0x%x, max speed %u, encoder caps 0x%x",
               static_cast<unsigned>(i), connectorName(p.connector), p.connectorInstance,
               transmitterName(p.transmitter), p.hasDdc ? p.ddcLine : -1, p.hasHpd ? p.hpdPinId : -1, p.hpdPinState,
               p.deviceTag,
               static_cast<unsigned>(p.connectorCaps), p.maxSpeedMHz, p.encoderCaps);
    }
    if (vbios && paths)
        vbios->setObject("Paths", paths);
    if (paths)
        paths->release();
    if (vbios) {
        report->setObject("VBIOS", vbios);
        vbios->release();
    }
}
