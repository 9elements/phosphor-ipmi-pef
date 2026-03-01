#pragma once

#include <nlohmann/json.hpp>
#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/asio/object_server.hpp>
#include <xyz/openbmc_project/Common/error.hpp>
#include <xyz/openbmc_project/Object/Delete/server.hpp>

#include <map>

using InvalidArgument =
    sdbusplus::xyz::openbmc_project::Common::Error::InvalidArgument;

constexpr auto AlertEntryInterfaceName = "xyz.openbmc_project.PEF.Alert";

struct AlertPolicyFields
{
    bool enabled{false};
    uint8_t type{};
    uint8_t channel{};
    uint8_t destination{};
    bool eventSpecific{false};
    uint8_t alertStringSet{};
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(AlertPolicyFields, enabled, type, channel,
                                   destination, eventSpecific, alertStringSet);

class PefAlertPolicyEntry
{
  public:
    PefAlertPolicyEntry(sdbusplus::asio::object_server& srv, uint8_t id,
                        bool enabled, uint8_t type, uint8_t channel,
                        uint8_t destination, bool eventSpecific,
                        uint8_t alertStringSet);

    // Non-copyable
    PefAlertPolicyEntry(const PefAlertPolicyEntry&) = delete;
    PefAlertPolicyEntry& operator=(const PefAlertPolicyEntry&) = delete;

    std::string getEntryPath()
    {
        return "/xyz/openbmc_project/pef/alerts/" + std::to_string(id);
    }

    bool removeEntry()
    {
        if (iface)
        {
            srv.remove_interface(iface);
            return true;
        }
        return false;
    }

    AlertPolicyFields getPolicyFields()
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
    AlertPolicyFields fields;

    std::array<uint8_t, 3> rawData;
};

// Max id for alert string is 0x3f. Id=0 is for volatile string.
constexpr size_t stringSelectorSize = 64;

// Block Selector = string block number to set, 1 based. Blocks are 16
// bytes.
static constexpr size_t blockSize = 16;
using StringBlock = std::array<uint8_t, blockSize>;

class PefAlertStringEntry
{
  public:
    PefAlertStringEntry(sdbusplus::asio::object_server& srv, uint8_t _id) :
        srv(srv)
    {
        id = _id;
        (void)srv;
        // For the constructor, just allocate the entry with the id.
        // Use `setBlock` to update string content.
    }

    // Non-copyable
    PefAlertStringEntry(const PefAlertStringEntry&) = delete;
    PefAlertStringEntry& operator=(const PefAlertStringEntry&) = delete;

    // std::string getEntryPath()
    // {
    //     return "/xyz/openbmc_project/pef/alerts/strings/" +
    //     std::to_string(id);
    // }

    // bool removeEntry()
    // {
    //     if (iface)
    //     {
    //         srv.remove_interface(iface);
    //         return true;
    //     }
    //     return false;
    // }

    // Update String from string blocks
    void updateStringFromBlocks()
    {
        std::string out;
        out.reserve(stringSelectorSize * blockSize);

        // Iterate through string blocks to construct the text string
        for (const auto& [_, block] : stringBlockMap)
        {
            for (uint8_t byte : block)
            {
                // NULL terminating string
                if (byte == 0x00)
                {
                    continue;
                }
                out.push_back(static_cast<char>(byte));
            }
        }
        alertString = std::move(out);
    }

    // Insert a block into the string entry
    bool setBlock(uint8_t blockSelector, const std::vector<uint8_t> data)
    {
        //
        if (blockSelector == 0)
        {
            lg2::error("PefAlertStringEntry: blockSelector is 1-based");
            return false;
        }

        if (data.size() > blockSize)
        {
            lg2::error(
                "PefAlertStringEntry: data size is larger than block size");
            return false;
        }

        //
        StringBlock strBlock{};
        std::copy(data.begin(), data.end(), strBlock.begin());
        stringBlockMap.emplace(blockSelector, strBlock);

        return true;
    }

    // Get a block from the string entry
    std::vector<uint8_t> getBlock(uint8_t blockSelector)
    {
        std::vector<uint8_t> out{};

        if (blockSelector == 0)
        {
            lg2::error("PefAlertStringEntry: blockSelector is 1-based");
            return out;
        }

        //
        auto it = stringBlockMap.find(blockSelector);
        if (it == stringBlockMap.end())
        {
            lg2::error("PefAlertStringEntry: invalid blockSelector");
            return out;
        }

        auto entry = it->second;

        out.reserve(entry.size());
        out.assign(entry.begin(), entry.end());

        return out;
    }

  private:
    sdbusplus::asio::object_server& srv;

    //
    uint8_t id;
    std::string alertString;

    // String data. Null terminated 8-bit ASCII string. 16-bytes max per
    // block.
    std::map<uint8_t, StringBlock> stringBlockMap;
};
