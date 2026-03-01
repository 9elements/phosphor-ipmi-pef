#pragma once

#include "pef-alert.hpp"
#include "pef-config.hpp"
#include "pef-filter.hpp"

#include <nlohmann/json.hpp>
#include <sdbusplus/asio/connection.hpp>
#include <sdbusplus/asio/object_server.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

enum AlertStatus
{
    NoStatus = 0x00,
    NormalEnd = 0x01,
    RetriesFailed = 0x02,
    Timeout = 0x03,
    Pending = 0xFF
};

// IPMI Spec v2.0 Table 30-9: Event Data bytes 4-11
struct PlatformEventParameters
{
    uint8_t generatorId;
    uint8_t msgRev;
    uint8_t sensorType;
    uint8_t sensorNum;
    uint8_t eventDirType;
    uint8_t eventData1;
    uint8_t eventData2;
    uint8_t eventData3;
} __attribute__((packed));

constexpr auto persistDirPath = "/var/lib/phosphor-ipmi-pef/";

constexpr auto PefRootObjectPath = "/xyz/openbmc_project/pef";
constexpr auto PefServiceName = "xyz.openbmc_project.PEF";
constexpr auto PefManagerInterfaceName = "xyz.openbmc_project.PEF.Manager";

constexpr uint8_t FilterTableSize = 0x28;

using EntryId = uint8_t;

class PefManager
{
  public:
    PefManager(const std::shared_ptr<sdbusplus::asio::connection>& conn,
               sdbusplus::asio::object_server& objectServer,
               const std::string& objectPath, const std::string& ifaceName);

    // Non-copyable
    PefManager(const PefManager&) = delete;
    PefManager& operator=(const PefManager&) = delete;

    // Internal/event ingestion entry point (initial testing hook)
    std::pair<bool, std::string> processEvent(
        const std::vector<uint8_t>& bytes);

  private:
    std::shared_ptr<sdbusplus::asio::connection> conn;
    sdbusplus::asio::object_server& objServer;
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceManager;
    std::string rootPath;
    std::string ifaceName;

    //
    uint16_t lastSoftwareProcessedEventId{0};
    uint16_t lastBmcProcessedEventId{0};

    // Config
    std::unique_ptr<PefConfig> cfg;

    // Filters =================================================================
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceFilterCreate;
    std::unordered_map<EntryId, std::shared_ptr<PefFilterEntry>> filterTable;
    std::vector<sdbusplus::message::object_path> filterMembers;

    // Add Filter entry methods handlers
    sdbusplus::message::object_path createFilterEntry(uint8_t _id,
                                                      FilterFields filter);
    void deleteFilterEntry(uint8_t _id);

    // ====================================================================
    // Alerts
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceAlertPolicyCreate;
    std::unordered_map<EntryId, std::shared_ptr<PefAlertPolicyEntry>>
        alertPolicyTable;

    // Alert Policy Table
    sdbusplus::message::object_path createAlertPolicyEntry(uint8_t _id,
                                                           AlertPolicyFields f);
    void deleteAlertPolicyEntry(uint8_t _id);

    // Alert String Key
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceAlertStringKeyCreate;
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceAlertStringKeyManager;
    using EventFilterNumber = uint8_t;
    using AlertStringSet = uint8_t;
    std::map<EntryId, std::tuple<EventFilterNumber, AlertStringSet>>
        alertStringKeyMap;

    void createAlertStringKeyEntry(uint8_t _id, uint8_t _eventFilterNum,
                                   uint8_t _alertStringSet);
    void deleteAlertStringKeyEntry(uint8_t _id);
    std::vector<uint8_t> getStringKeyById(uint8_t id);

    // ====================================================================
    // Alert String Table
    std::unordered_map<EntryId, std::shared_ptr<PefAlertStringEntry>>
        alertStringTable;
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceAlertStringCreate;
    std::shared_ptr<sdbusplus::asio::dbus_interface> ifaceAlertStringManager;

    bool createAlertStringEntry(uint8_t _id, uint8_t _blockSel,
                                std::vector<uint8_t> _data);
    void deleteAlertStringEntry(uint8_t _id);
    std::vector<uint8_t> getStringBlock(uint8_t _id, uint8_t _blockNum);

    // ====================================================================
    // Platform Event Alert
    // Alert Immediate Status, each channel has it's status tracking
    std::map<uint8_t, AlertStatus> platformAlertStatus;

    // Active Alert map, <sequenceNum, isActive> for PET Acknowledge
    uint16_t sequenceNumCount{0};
    std::map<uint16_t, bool> activeAlerts;

    //
    bool triggerAlert(uint8_t channel, uint8_t destination, bool sendString,
                      uint8_t alertStrSel, PlatformEventParameters& param);
    uint8_t getAlertStatus(uint8_t channel);
    void clearAlertStatus(uint8_t channel);

    // For PET Acknowledge
    void ackAlert(uint16_t sequenceNum);

    // ====================================================================
    // Config and tables persistence

    void saveToJson(const std::string& filename, const nlohmann::json& data);
    nlohmann::json loadFromJson(const std::string& filename);

    void saveFilters();
    void loadFilters();

    void savePolicies();
    void loadPolicies();

    void saveStringKeys();
    void loadStringKeys();

    void saveStrings();
    void loadStrings();

    void restoreState();
};
