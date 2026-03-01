
#include "pef-manager.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/asio/property.hpp>

#include <algorithm>

namespace fs = std::filesystem;
using json = nlohmann::json;

PefManager::PefManager(const std::shared_ptr<sdbusplus::asio::connection>& conn,
                       sdbusplus::asio::object_server& objectServer,
                       const std::string& objectPath,
                       const std::string& ifaceName) :
    conn(conn), objServer(objectServer), rootPath(objectPath),
    ifaceName(ifaceName)
{
    // ----------------------------------------------------------------------
    // Config interface
    cfg = std::make_unique<PefConfig>(conn, objServer);

    // Restore persistent data
    restoreState();

    // ----------------------------------------------------------------------
    //
    ifaceManager = objServer.add_interface(rootPath, ifaceName);

    //
    ifaceManager->register_property(
        "LastSoftwareProcessedEventId", lastSoftwareProcessedEventId,
        sdbusplus::asio::PropertyPermission::readOnly);

    ifaceManager->register_property(
        "LastBmcProcessedEventId", lastBmcProcessedEventId,
        sdbusplus::asio::PropertyPermission::readOnly);

    ifaceManager->register_method(
        "SetLastProcessedEventId", [this](bool softwareFlag, uint16_t eventId) {
            if (softwareFlag)
            {
                lastSoftwareProcessedEventId = eventId;
                ifaceManager->set_property("LastSoftwareProcessedEventId",
                                           lastSoftwareProcessedEventId);
                ifaceManager->signal_property("LastSoftwareProcessedEventId");
            }
            else
            {
                lastBmcProcessedEventId = eventId;
                ifaceManager->set_property("LastBmcProcessedEventId",
                                           lastBmcProcessedEventId);
                ifaceManager->signal_property("LastBmcProcessedEventId");
            }
        });

    ifaceManager->register_method(
        "TriggerAlert",
        [this](uint8_t channelNo,   //
               uint8_t destination,
               bool sendString,     //
               uint8_t alertStrSel, //
                                    // Event data
               uint8_t generatorId, //
               uint8_t evMRev,      //
               uint8_t sensorType,  //
               uint8_t sensorNum,   //
               uint8_t evtDirType,  //
               uint8_t evtData1,    //
               uint8_t evtData2,    //
               uint8_t evtData3) -> bool {
            //
            PlatformEventParameters param{
                .generatorId = generatorId,
                .msgRev = evMRev,
                .sensorType = sensorType,
                .sensorNum = sensorNum,
                .eventDirType = evtDirType,
                .eventData1 = evtData1,
                .eventData2 = evtData2,
                .eventData3 = evtData3

            };
            return this->triggerAlert(channelNo, destination, sendString,
                                      alertStrSel, param);
        });

    ifaceManager->register_method(
        "GetAlertStatus", [this](uint8_t channelNo) -> uint8_t {
            //
            return this->getAlertStatus(channelNo);
        });

    ifaceManager->register_method(
        "ClearAlertStatus", [this](uint8_t channelNo) {
            //
            return this->clearAlertStatus(channelNo);
        });

    ifaceManager->register_method(
        "AcknowledgePET",
        [this](uint16_t sequenceNum, // Bytes 1-2
               uint32_t timestamp,   // Bytes 3-6
               uint8_t eventSrcType, // Byte 7
               uint8_t sensorDevice, // Byte 8
               uint8_t sensorNum,    // Byte 9
               uint8_t eventData1) {
            // TODO: rewrite ackAlert to verify against PET active alert
            return this->ackAlert(sequenceNum);
        });

    ifaceManager->initialize();

    // Initialize Platform Alert Status
    // TODO: Get available ipmi channels. Set from config? or fetch from
    // host-ipmid?

    for (int i = 0; i <= 0xF; ++i)
    {
        platformAlertStatus.emplace(i, AlertStatus::NoStatus);
    }

    // ----------------------------------------------------------------------
    // Filter interface
    std::string filtersRootPath = rootPath + "/filters";
    ifaceFilterCreate = objServer.add_interface(
        filtersRootPath, "xyz.openbmc_project.PEF.Filter.Create");

    ifaceFilterCreate->register_method(
        "Create",
        [this](uint8_t _id, bool _enabled,
               //
               uint8_t eventFilterAction, uint8_t alertPolicyNumber,
               uint8_t eventSeverity, uint16_t generatorID,
               //
               uint8_t sensorType, uint8_t sensorNumber, uint8_t eventType,
               uint16_t event1OffsetMask, uint8_t event1AndMask,
               uint8_t event1Compare1, uint8_t event1Compare2,

               uint16_t event2OffsetMask, uint8_t event2AndMask,
               uint8_t event2Compare1, uint8_t event2Compare2,

               uint16_t event3OffsetMask, uint8_t event3AndMask,
               uint8_t event3Compare1, uint8_t event3Compare2

               ) -> sdbusplus::message::object_path {
            EventData ev1, ev2, ev3;

            ev1.offsetMask = event1OffsetMask;
            ev1.andMask = event1AndMask;
            ev1.compare1 = event1Compare1;
            ev1.compare2 = event1Compare2;

            ev2.offsetMask = event2OffsetMask;
            ev2.andMask = event2AndMask;
            ev2.compare1 = event2Compare1;
            ev2.compare2 = event2Compare2;

            ev3.offsetMask = event3OffsetMask;
            ev3.andMask = event3AndMask;
            ev3.compare1 = event3Compare1;
            ev3.compare2 = event3Compare2;

            FilterFields fields{
                .enabled = _enabled,
                .writeProtected = false,
                .eventFilterAction = eventFilterAction,
                .alertPolicyNumber = alertPolicyNumber,
                .eventSeverity = eventSeverity,
                .generatorID = generatorID,
                //
                .sensorType = sensorType,
                .sensorNumber = sensorNumber,
                .eventType = eventType,
                //
                .event1 = ev1,
                .event2 = ev2,
                .event3 = ev3};

            return this->createFilterEntry(_id, fields);
        });

    ifaceFilterCreate->register_method(
        "CreateFromIPMI",
        [this](uint8_t id, std::vector<uint8_t> rawData)
            -> sdbusplus::message::object_path {
            FilterFields f = pef::filterFieldsFromRawData(rawData);

            return this->createFilterEntry(id, f);
        });

    ifaceFilterCreate->initialize();

    // ----------------------------------------------------------------------
    std::string alertsRootPath = rootPath + "/alerts";
    ifaceAlertPolicyCreate = objServer.add_interface(
        alertsRootPath, "xyz.openbmc_project.PEF.AlertPolicy.Create");

    ifaceAlertPolicyCreate->register_method(
        "Create",
        [this](uint8_t id, bool enabled, uint8_t type, uint8_t channel,
               uint8_t destination, bool eventSpecific, uint8_t alertStringSet
               //
               ) -> sdbusplus::message::object_path {
            AlertPolicyFields f{.enabled = enabled,
                                .type = type,
                                .channel = channel,
                                .destination = destination,
                                .eventSpecific = eventSpecific,
                                .alertStringSet = alertStringSet};

            return this->createAlertPolicyEntry(id, f);
        });

    ifaceAlertPolicyCreate->initialize();

    // ----------------------------------------------------------------------
    ifaceAlertStringKeyCreate = objServer.add_interface(
        alertsRootPath, "xyz.openbmc_project.PEF.AlertStringKey.Create");

    ifaceAlertStringKeyCreate->register_method(
        "Create",
        [this](uint8_t id, uint8_t eventFilterNum, uint8_t stringKeySet) {
            //
            this->createAlertStringKeyEntry(id, eventFilterNum, stringKeySet);
        });

    ifaceAlertStringKeyCreate->initialize();

    ifaceAlertStringKeyManager = objServer.add_interface(
        alertsRootPath, "xyz.openbmc_project.PEF.AlertStringKey.Manager");

    ifaceAlertStringKeyManager->register_method("Delete", [this](uint8_t id) {
        //
        this->deleteAlertStringKeyEntry(id);
    });

    ifaceAlertStringKeyManager->register_method("GetCount", [this]() -> size_t {
        //
        return alertStringKeyMap.size();
    });

    ifaceAlertStringKeyManager->register_method(
        "GetStringKeyById", [this](uint8_t id) -> std::vector<uint8_t> {
            //
            return this->getStringKeyById(id);
        });

    ifaceAlertStringKeyManager->initialize();

    // ----------------------------------------------------------------------
    ifaceAlertStringCreate = objServer.add_interface(
        alertsRootPath, "xyz.openbmc_project.PEF.AlertString.Create");

    ifaceAlertStringCreate->register_method(
        "UpdateAlertString",
        [this](uint8_t id, uint8_t blockSel, std::vector<uint8_t> data
               //
               ) -> bool {
            return this->createAlertStringEntry(id, blockSel, data);
        });

    ifaceAlertStringCreate->initialize();

    ifaceAlertStringManager = objServer.add_interface(
        alertsRootPath, "xyz.openbmc_project.PEF.AlertString.Manager");

    ifaceAlertStringManager->register_method("Delete", [this](uint8_t id) {
        //
        this->deleteAlertStringEntry(id);
    });

    ifaceAlertStringManager->register_method("GetCount", [this]() -> size_t {
        //
        return alertStringTable.size();
    });

    ifaceAlertStringManager->register_method(
        "GetStringBlock",
        [this](uint8_t id, uint8_t blockNum) -> std::vector<uint8_t> {
            //
            return this->getStringBlock(id, blockNum);
        });

    ifaceAlertStringManager->initialize();
}

sdbusplus::message::object_path PefManager::createFilterEntry(
    uint8_t _id, FilterFields fields)
{
    if (filterTable.contains(_id))
    {
        lg2::info("Filter Entry ID already exists. Replacing entry.");
        deleteFilterEntry(_id);
    }

    auto entry = std::make_shared<PefFilterEntry>(objServer, _id, fields);

    filterTable.emplace(_id, entry);
    saveFilters();

    return sdbusplus::message::object_path(entry->getEntryPath());
}

void PefManager::deleteFilterEntry(uint8_t _id)
{
    auto it = filterTable.find(_id);
    if (it == filterTable.end())
    {
        lg2::debug("deleteFilterEntry: id not found");
        return;
    }

    const std::string path = it->second->getEntryPath();

    // Remove dbus interface
    it->second->removeEntry();

    // Remove from table
    filterTable.erase(it);

    // TODO: Update Collection
}

sdbusplus::message::object_path PefManager::createAlertPolicyEntry(
    uint8_t _id, AlertPolicyFields f)
{
    if (alertPolicyTable.contains(_id))
    {
        lg2::info("Alert Policy Entry ID already exists. Replacing entry.");
        deleteAlertPolicyEntry(_id);
    }

    auto entry = std::make_shared<PefAlertPolicyEntry>(
        objServer, _id, f.enabled, f.type, f.channel, f.destination,
        f.eventSpecific, f.alertStringSet);

    alertPolicyTable.emplace(_id, entry);

	savePolicies();

    return sdbusplus::message::object_path(entry->getEntryPath());
}

void PefManager::deleteAlertPolicyEntry(uint8_t _id)
{
    auto it = alertPolicyTable.find(_id);
    if (it == alertPolicyTable.end())
    {
        lg2::debug("deleteAlertPolicyEntry: id not found");
        return;
    }

    const std::string path = it->second->getEntryPath();

    // Remove dbus interface
    it->second->removeEntry();

    // Remove from table
    alertPolicyTable.erase(it);

    // TODO: Update Collection
}

void PefManager::createAlertStringKeyEntry(uint8_t _id, uint8_t _eventFilterNum,
                                           uint8_t _alertStringSet)
{
    //
    if (alertStringKeyMap.contains(_id))
    {
        lg2::info("Alert Policy Entry ID already exists. Replacing entry.");
        deleteAlertStringKeyEntry(_id);
    }

    alertStringKeyMap.emplace(_id,
                              std::tuple(_eventFilterNum, _alertStringSet));
}

void PefManager::deleteAlertStringKeyEntry(uint8_t _id)
{
    //
    auto it = alertStringKeyMap.find(_id);
    if (it == alertStringKeyMap.end())
    {
        lg2::debug("deleteAlertStringKeyEntry: id not found");
        return;
    }

    // Remove from table
    alertStringKeyMap.erase(it);
}

std::vector<uint8_t> PefManager::getStringKeyById(uint8_t id)
{
    std::vector<uint8_t> out;

    auto it = alertStringKeyMap.find(id);

    if (it == alertStringKeyMap.end())
    {
        lg2::error("Alert String Key id {ID} not found.", "ID", id);
        return out;
    }
    auto [eventFilterNumber, AlertStringSet] = it->second;
    out.push_back(eventFilterNumber);
    out.push_back(AlertStringSet);

    return out;
}

bool PefManager::createAlertStringEntry(uint8_t _id, uint8_t _blockSel,
                                        std::vector<uint8_t> _data)
{
    if (_id >= stringSelectorSize)
    {
        lg2::error("PefAlertStringEntry: id selector out of range.");
        return false;
    }

    if (!alertStringTable.contains(_id))
    {
        // Create the entry
        auto entry = std::make_shared<PefAlertStringEntry>(objServer, _id);
        alertStringTable.emplace(_id, entry);
        lg2::info("Alert String Entry ID created.");
    }

    auto it = alertStringTable.find(_id);

    if (it == alertStringTable.end())
    {
        lg2::error("Alert String Entry ID not found");
        return false;
    }

    it->second->setBlock(_blockSel, _data);
    it->second->updateStringFromBlocks();

    return true;
}

void PefManager::deleteAlertStringEntry(uint8_t _id)
{
    auto it = alertStringTable.find(_id);
    if (it == alertStringTable.end())
    {
        lg2::debug("deleteAlertStringEntry: id not found");
        return;
    }

    // Remove from table
    alertStringTable.erase(it);

    // TODO: Update Collection
}

std::vector<uint8_t> PefManager::getStringBlock(uint8_t _id, uint8_t _blockNum)
{
    std::vector<uint8_t> out;
    auto it = alertStringTable.find(_id);
    if (it == alertStringTable.end())
    {
        lg2::debug("AlertStringEntry: id not found");
        return out;
    }

    auto entry = it->second;

    out = entry->getBlock(_blockNum);

    lg2::info("TRACE: AlertStringEntry: getBlock DONE!");
    return out;
}

bool PefManager::triggerAlert(uint8_t channel, uint8_t destination,
                              bool sendString, uint8_t alertStrSel,
                              PlatformEventParameters& param)
{
    //

    // TODO: Populate PET and send SNMP trap

    // Generate unique PET sequence number
    // TODO: handle overflow
    sequenceNumCount++;

    // Add the PET alert to active Alerts table
    activeAlerts.emplace(sequenceNumCount, true);

    lg2::info("Alert {SEQ} created", "SEQ", sequenceNumCount);

    return true;
}

uint8_t PefManager::getAlertStatus(uint8_t channel)
{
    //
    uint8_t status;

    auto it = platformAlertStatus.find(channel);

    if (it == platformAlertStatus.end())
    {
        lg2::error(
            "getAlertStatus: Failed to find status for channel {CHANNEL}",
            "CHANNEL", channel);
        return AlertStatus::NoStatus;
    }

    status = static_cast<uint8_t>(it->second);

    return status;
}

void PefManager::clearAlertStatus(uint8_t channel)
{
    auto it = platformAlertStatus.find(channel);

    if (it == platformAlertStatus.end())
    {
        lg2::error(
            "clearAlertStatus: Failed to find status for channel {CHANNEL}",
            "CHANNEL", channel);
    }

    it->second = AlertStatus::NoStatus;
}

void PefManager::ackAlert(uint16_t sequenceNum)
{
    // TODO: implement correct logic (this is just a placeholder for ipmi
    // command)

    auto it = activeAlerts.find(sequenceNum);
    if (it == activeAlerts.end())
    {
        lg2::error("Ack received for unknown Sequence {SEQ}", "SEQ",
                   sequenceNum);
    }

    activeAlerts.erase(it);

    lg2::info("Alert {SEQ} acknowledged and cleared.", "SEQ", sequenceNum);
}

// =============================================================================
//
// =============================================================================

void PefManager::saveToJson(const std::string& filename, const json& data)
{
    //
    fs::path dir(persistDirPath);
    if (!fs::exists(dir))
    {
        lg2::debug("Creating persistent directory");
        fs::create_directories(dir);
    }

    fs::path filePath = dir / filename;
    fs::path tmpPath = dir / (filename + ".tmp");

    try
    {
        std::ofstream file(tmpPath);
        file << data.dump(4);
        file.close();

        // Atomic replace
        fs::rename(tmpPath, filePath);
    }
    catch (const std::exception& e)
    {
        lg2::error("Failed to save {FILE}: {ERR}", "FILE", filename, "ERR",
                   e.what());
    }
}

json PefManager::loadFromJson(const std::string& filename)
{
    fs::path filePath = fs::path(persistDirPath) / filename;
    if (!fs::exists(filePath))
    {
        // Return empty array if no file exists
        return json::array();
    }

    try
    {
        std::ifstream file(filePath);
        return json::parse(file);
    }
    catch (const std::exception& e)
    {
        lg2::error("Corrupt config {FILE}, starting empty: {ERR}", "FILE",
                   filename, "ERR", e.what());
        return json::array();
    }
}

void PefManager::saveFilters()
{
    json j = json::array();
    for (const auto& [id, entryPtr] : filterTable)
    {
        if (!entryPtr)
            continue;

        FilterFields f = entryPtr->getFilterFields();

        j.push_back({{"id", id}, {"fields", f}});
    }
    saveToJson("filters.json", j);
}

void PefManager::loadFilters()
{
    json j = loadFromJson("filters.json");
    for (const auto& item : j)
    {
        try
        {
            uint8_t id = item.at("id").get<uint8_t>();
            FilterFields fields = item.at("fields").get<FilterFields>();

            createFilterEntry(id, fields);
        }
        catch (const std::exception& e)
        {
            lg2::error("Failed to load a filter entry: {ERR}", "ERR", e.what());
        }
    }
}

void PefManager::savePolicies()
{
    json j = json::array();
    for (const auto& [id, entryPtr] : alertPolicyTable)
    {
        if (entryPtr)
        {
            j.push_back({{"id", id}, {"fields", entryPtr->getPolicyFields()}});
        }
    }
    saveToJson("policies.json", j);
}

void PefManager::loadPolicies()
{
    json j = loadFromJson("policies.json");
    for (const auto& item : j)
    {
        try
        {
            uint8_t id = item.at("id").get<uint8_t>();
            AlertPolicyFields fields =
                item.at("fields").get<AlertPolicyFields>();
            createAlertPolicyEntry(id, fields);
        }
        catch (const std::exception& e)
        {
            lg2::error("Load Policy Err: {E}", "E", e.what());
        }
    }
}

void PefManager::restoreState()
{
    loadFilters();
    loadPolicies();
    // loadStringKeys();
    // loadStrings();
    lg2::info("PEF Configuration restored from persistence.");
}
