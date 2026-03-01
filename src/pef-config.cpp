
#include "pef-config.hpp"

#include "config.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/message.hpp>
#include <xyz/openbmc_project/Common/UUID/server.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using json = nlohmann::json;

static constexpr const char* systemPath =
    "/xyz/openbmc_project/inventory/system";
static constexpr const char* uuidIface = "xyz.openbmc_project.Common.UUID";

PefConfig::PefConfig(const std::shared_ptr<sdbusplus::asio::connection>& conn,
                     sdbusplus::asio::object_server& srv) : conn(conn), srv(srv)
{
    // Restore persistent data
    loadFromDisk();

    iface = srv.add_interface(PefConfigObjectPath, PefConfigInterfaceName);

    // PEF Enable <persistent>
    iface->register_property_rw(
        "Enabled", pefEnabled, sdbusplus::vtable::property_::emits_change,
        // Setter
        [this](const bool& newValue, bool& property) {
            property = newValue;
            pefEnabled = property;

            //
            this->saveToDisk();

            return true;
        },
        // Getter
        [this](bool& property) { return pefEnabled; });

    //
    iface->register_property("PostponeTimerSec", postponeTimerSec,
                             sdbusplus::asio::PropertyPermission::readOnly);

    //
    iface->register_property("PostponeTimerEnabled", postponeArmed,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_method("SetPostponeTimer", [this](uint8_t sec) {
        this->handleSetPostponeTimer(sec);
    });

    // Set In Progress Parameter <non persistent>
    iface->register_property_rw(
        "SetInProgress", setInProgress,
        sdbusplus::vtable::property_::emits_change,
        // Setter
        [this](const bool& newValue, bool& property) {
            property = newValue;
            setInProgress = property;

            //
            this->saveToDisk();

            return true;
        },
        // Getter
        [this](bool& property) { return setInProgress; });

    // Event Messages for PEF actions flag <persistent>
    iface->register_property_rw(
        "ActionsEventMessageEnabled", actionsEventMessagesEnabled,
        sdbusplus::vtable::property_::emits_change,
        // Setter
        [this](const bool& newValue, bool& property) {
            property = newValue;
            actionsEventMessagesEnabled = property;

            //
            this->saveToDisk();

            return true;
        },
        // Getter
        [this](bool& property) { return actionsEventMessagesEnabled; });

    // Global Action Config
    iface->register_method("SetPefGlobalActionsConfig", [this](uint8_t flags) {
        this->handleSetPefGlobalActionsConfig(flags);
    });

    iface->register_method("GetPefGlobalActionsConfig", [this]() -> uint8_t {
        return this->handleGetPefGlobalActionsConfig();
    });

    // PEF Startup Delay
    iface->register_property("StartupDelaySec", pefStartupDelay,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_method("SetStartupDelay", [this](uint8_t sec) {
        this->handleSetStartupDelay(sec);
    });

    // PEF Alert Startup Delay
    iface->register_property("AlertStartupDelaySec", pefAlertStartupDelay,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_method("SetAlertStartupDelay", [this](uint8_t sec) {
        this->handleSetAlertStartupDelay(sec);
    });

    // PET SystemGuid
    iface->register_property("PETSystemGUIDOverride", petSystemGuidOverride,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("PETSystemGUID", petSystemGuid,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_method("SetPETSystemGUIDOverride",
                           [this](const bool enable) {
                               this->handleSetPETSystemGUIDOverride(enable);
                           });

    iface->register_method("SetPETSystemGUID", [this](const std::string& data) {
        this->handleSetPETSystemGUID(data);
    });

    iface->initialize();
}

void PefConfig::handleSetPefGlobalActionsConfig(uint8_t flags)
{
    if (flags & ~globalActionsMaskAllowed)
    {
        lg2::error(
            "handleSetPefGlobalActionsConfig: Trying to set unallowed flag");
        return;
    }

    if ((flags & diagInterruptMask) != 0)
    {
        globalActions.diagInterruptEnabled = true;
    }
    else
    {
        globalActions.diagInterruptEnabled = false;
    }

    if ((flags & oemActionMask) != 0)
    {
        globalActions.oemActionEnabled = true;
    }
    else
    {
        globalActions.oemActionEnabled = false;
    }

    if ((flags & powerCycleActionMask) != 0)
    {
        globalActions.powerCycleActionEnabled = true;
    }
    else
    {
        globalActions.powerCycleActionEnabled = false;
    }

    if ((flags & resetActionMask) != 0)
    {
        globalActions.resetActionEnabled = true;
    }
    else
    {
        globalActions.resetActionEnabled = false;
    }

    if ((flags & powerDownActionMask) != 0)
    {
        globalActions.powerDownActionEnabled = true;
    }
    else
    {
        globalActions.powerDownActionEnabled = false;
    }

    if ((flags & alertActionMask) != 0)
    {
        globalActions.alertActionEnabled = true;
    }
    else
    {
        globalActions.alertActionEnabled = false;
    }

    //
    this->saveToDisk();
}

uint8_t PefConfig::handleGetPefGlobalActionsConfig()
{
    uint8_t flags{0};

    if (globalActions.diagInterruptEnabled)
    {
        flags |= diagInterruptMask;
    }

    if (globalActions.oemActionEnabled)
    {
        flags |= oemActionMask;
    }

    if (globalActions.powerCycleActionEnabled)
    {
        flags |= powerCycleActionMask;
    }

    if (globalActions.resetActionEnabled)
    {
        flags |= resetActionMask;
    }

    if (globalActions.powerDownActionEnabled)
    {
        flags |= powerDownActionMask;
    }

    if (globalActions.alertActionEnabled)
    {
        flags |= alertActionMask;
    }

    //
    this->saveToDisk();

    return flags;
}

void PefConfig::handleSetPostponeTimer(uint8_t newTimeout)
{
    postponeTimerSec = newTimeout;
    postponeArmed = true;

    if (postponeTimerSec == 0x00)
    {
        postponeArmed = false;
    }

    iface->set_property("PostponeTimerSec", postponeTimerSec);
    iface->set_property("PostponeTimerEnabled", postponeArmed);

    iface->signal_property("PostponeTimerSec");
    iface->signal_property("PostponeTimerEnabled");

    //
    this->saveToDisk();
}

void PefConfig::handleSetStartupDelay(uint8_t newDelay)
{
    pefStartupDelay = newDelay;

    iface->set_property("StartupDelaySec", pefStartupDelay);
    iface->signal_property("StartupDelaySec");

    //
    this->saveToDisk();
}

void PefConfig::handleSetAlertStartupDelay(uint8_t newDelay)
{
    pefAlertStartupDelay = newDelay;

    iface->set_property("AlertStartupDelaySec", pefAlertStartupDelay);
    iface->signal_property("AlertStartupDelaySec");

    //
    this->saveToDisk();
}

void PefConfig::handleSetPETSystemGUID(std::string guid)
{
    // TODO: Validate GUID string
    petSystemGuid = guid;

    iface->set_property("PETSystemGUID", petSystemGuid);
    iface->signal_property("PETSystemGUID");

    //
    this->saveToDisk();
}

void PefConfig::handleSetPETSystemGUIDOverride(bool enable)
{
    petSystemGuidOverride = enable;

    iface->set_property("PETSystemGUIDOverride", petSystemGuidOverride);
    iface->signal_property("PETSystemGUIDOverride");

    //
    this->saveToDisk();
}

void PefConfig::saveToDisk()
{
    fs::path PefGlobalConfigFile =
			fs::path(PEF_PERSIST_DIR_PATH) / "config.json";

    // Build JSON object from private members
    json j;
    j["pefEnabled"] = pefEnabled;
    j["postponeTimerSec"] = postponeTimerSec;
    j["actionsEventMessagesEnabled"] = actionsEventMessagesEnabled;
    j["globalActions"] = globalActions; // Uses the macro we defined
    j["pefStartupDelay"] = pefStartupDelay;
    j["pefAlertStartupDelay"] = pefAlertStartupDelay;
    j["lastProcessedEventIdByBMC"] = lastProcessedEventIdByBMC;
    j["petSystemGuid"] = petSystemGuid;
    j["petSystemGuidOverride"] = petSystemGuidOverride;

    // Atomic Save (Write tmp -> Rename)
    fs::path filePath(PefGlobalConfigFile);
    fs::path tmpPath = filePath;
    tmpPath += ".tmp";

    try
    {
        if (!fs::exists(filePath.parent_path()))
        {
            fs::create_directories(filePath.parent_path());
        }

        std::ofstream file(tmpPath);
        file << j.dump(4);
        file.close();

        fs::rename(tmpPath, filePath);
    }
    catch (const std::exception& e)
    {
        lg2::error("Failed to save global PEF config: {ERR}", "ERR", e.what());
    }
}

void PefConfig::loadFromDisk()
{
    fs::path PefGlobalConfigFile =
			fs::path(PEF_PERSIST_DIR_PATH) / "config.json";

    if (!fs::exists(PefGlobalConfigFile))
    {
        lg2::info("No global PEF config found. Using defaults.");
        return;
    }

    try
    {
        std::ifstream file(PefGlobalConfigFile);
        json j;
        file >> j;

        // Safe extraction (contains check is implied by value_or-like behavior
        // or manual check if using .at())

        if (j.contains("pefEnabled"))
            pefEnabled = j.at("pefEnabled");
        if (j.contains("postponeTimerSec"))
            postponeTimerSec = j.at("postponeTimerSec");
        if (j.contains("actionsEventMessagesEnabled"))
            actionsEventMessagesEnabled = j.at("actionsEventMessagesEnabled");

        // Load Global Actions Struct
        if (j.contains("globalActions"))
        {
            globalActions = j.at("globalActions").get<GlobalActions>();
        }

        if (j.contains("pefStartupDelay"))
            pefStartupDelay = j.at("pefStartupDelay");
        if (j.contains("pefAlertStartupDelay"))
            pefAlertStartupDelay = j.at("pefAlertStartupDelay");
        if (j.contains("lastProcessedEventIdByBMC"))
            lastProcessedEventIdByBMC = j.at("lastProcessedEventIdByBMC");
        if (j.contains("petSystemGuid"))
            petSystemGuid = j.at("petSystemGuid");
        if (j.contains("petSystemGuidOverride"))
            petSystemGuidOverride = j.at("petSystemGuidOverride");

        lg2::info("Global PEF config loaded.");
    }
    catch (const std::exception& e)
    {
        lg2::error("Corrupt global config: {ERR}", "ERR", e.what());
    }
}
