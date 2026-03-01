#pragma once

#include <nlohmann/json.hpp>
#include <sdbusplus/asio/object_server.hpp>
#include <xyz/openbmc_project/Object/Delete/server.hpp>

#include <map>

constexpr auto FilterEntryInterfaceName = "xyz.openbmc_project.PEF.Filter";

struct EventData
{
    uint16_t offsetMask{};
    uint8_t andMask{};
    uint8_t compare1{};
    uint8_t compare2{};
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(EventData, offsetMask, andMask, compare1,
                                   compare2);

struct FilterFields
{
    bool enabled;
    bool writeProtected;

    uint8_t eventFilterAction{};
    uint8_t alertPolicyNumber{};
    uint8_t eventSeverity{};
    uint16_t generatorID{};

    //
    uint8_t sensorType{};
    uint8_t sensorNumber{};
    uint8_t eventType{};
    //
    EventData event1;
    EventData event2;
    EventData event3;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    FilterFields, enabled, writeProtected, eventFilterAction, alertPolicyNumber,
    eventSeverity, generatorID, sensorType, sensorNumber, eventType, event1,
    event2, event3);

namespace pef
{
// Table 17-2 entry payload is 20 bytes (Filter Configuration byte is [0])
inline FilterFields filterFieldsFromRawData(std::span<const uint8_t> raw)
{
    FilterFields f{};

    f.enabled = (raw[0] << 7) == 1;

    // write protection is only for manufacturer defined entry
    f.writeProtected = false;

    f.eventFilterAction = raw[1]; // Byte 2
    f.alertPolicyNumber = raw[2]; // Byte 3
    f.eventSeverity = raw[3];     // Byte 4

    // Generator ID (bytes 5-6). On the wire it's two bytes; represent as
    // uint16_t. Keep as little-endian composition (raw[4] = LSB, raw[5] = MSB)
    // consistent with how we marshal.
    f.generatorID = static_cast<uint16_t>(raw[4]) |
                    (static_cast<uint16_t>(raw[5]) << 8);

    f.sensorType = raw[6];   // Byte 7
    f.sensorNumber = raw[7]; // Byte 8
    f.eventType = raw[8];    // Byte 9 (Event/Reading Type)

    // Event Data 1 Offset Mask: bytes 10-11 (LSB first)
    f.event1.offsetMask = static_cast<uint16_t>(raw[9]) |
                          (static_cast<uint16_t>(raw[10]) << 8);
    f.event1.andMask = raw[11];  // Byte 12
    f.event1.compare1 = raw[12]; // Byte 13
    f.event1.compare2 = raw[13]; // Byte 14

    f.event2.offsetMask = 0;     // Table 17-2 doesn't carry offsets for ED2/ED3
    f.event2.andMask = raw[14];  // Byte 15
    f.event2.compare1 = raw[15]; // Byte 16
    f.event2.compare2 = raw[16]; // Byte 17

    f.event3.offsetMask = 0;     // Table 17-2 doesn't carry offsets for ED2/ED3
    f.event3.andMask = raw[17];  // Byte 18
    f.event3.compare1 = raw[18]; // Byte 19
    f.event3.compare2 = raw[19]; // Byte 20

    return f;
}

inline std::array<uint8_t, 20> filterFieldsToRaw(
    const FilterFields& f) // Byte 1 (Filter Configuration)
{
    std::array<uint8_t, 20> raw{};

    // Byte 1: Filter Configuration

    raw[0] = 0;
    if (f.enabled)
    {
        raw[0] |= (1 << 7);
    }

    if (f.writeProtected)
    {
        raw[0] |= (1 << 6);
    }

    // Bytes 2..4
    raw[1] = f.eventFilterAction;
    raw[2] = f.alertPolicyNumber;
    raw[3] = f.eventSeverity;

    // Bytes 5..6: Generator ID (LSB first)
    raw[4] = static_cast<uint8_t>(f.generatorID & 0xFF);
    raw[5] = static_cast<uint8_t>((f.generatorID >> 8) & 0xFF);

    // Bytes 7..9
    raw[6] = f.sensorType;
    raw[7] = f.sensorNumber;
    raw[8] = f.eventType;

    // Bytes 10..14: Event Data 1 (offset mask LSB first, then AND/CMP/CMP)
    raw[9] = static_cast<uint8_t>(f.event1.offsetMask & 0xFF);
    raw[10] = static_cast<uint8_t>((f.event1.offsetMask >> 8) & 0xFF);
    raw[11] = f.event1.andMask;
    raw[12] = f.event1.compare1;
    raw[13] = f.event1.compare2;

    // Bytes 15..17: Event Data 2 (AND/CMP/CMP)
    raw[14] = f.event2.andMask;
    raw[15] = f.event2.compare1;
    raw[16] = f.event2.compare2;

    // Bytes 18..20: Event Data 3 (AND/CMP/CMP)
    raw[17] = f.event3.andMask;
    raw[18] = f.event3.compare1;
    raw[19] = f.event3.compare2;

    return raw;
}
} // namespace pef

class PefFilterEntry
{
  public:
    PefFilterEntry(sdbusplus::asio::object_server& srv, uint8_t _id,
                   FilterFields _fields);

    // Non-copyable
    PefFilterEntry(const PefFilterEntry&) = delete;
    PefFilterEntry& operator=(const PefFilterEntry&) = delete;

    std::string getEntryPath()
    {
        return "/xyz/openbmc_project/pef/filters/" + std::to_string(id);
    }

    bool removeEntry()
    {
        if (fields.writeProtected)
        {
            // Cannot delete this entry, only disable
            return false;
        }
        if (iface)
        {
            srv.remove_interface(iface);
            return true;
        }
        return false;
    }

    FilterFields getFilterFields()
    {
        return fields;
    }

  private:
    sdbusplus::asio::object_server& srv;

    //
    std::shared_ptr<sdbusplus::asio::dbus_interface> iface;

    //
    std::string entryPath;

    // Properties
    uint8_t id;
    FilterFields fields;

    // For ipmi filter entry raw data
    std::array<uint8_t, 20> rawData;
};
