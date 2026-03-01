#pragma once

#include <nlohmann/json.hpp>
#include <sdbusplus/asio/object_server.hpp>

#include <cstdint>

constexpr auto PefConfigObjectPath = "/xyz/openbmc_project/pef/config";
constexpr auto PefConfigInterfaceName = "xyz.openbmc_project.PEF.Config";

static constexpr uint8_t diagInterruptMask = (1 << 5);
static constexpr uint8_t oemActionMask = (1 << 4);
static constexpr uint8_t powerCycleActionMask = (1 << 3);
static constexpr uint8_t resetActionMask = (1 << 2);
static constexpr uint8_t powerDownActionMask = (1 << 1);
static constexpr uint8_t alertActionMask = (1 << 0);

static constexpr uint8_t globalActionsMaskAllowed =
    diagInterruptMask | powerDownActionMask | alertActionMask;

struct GlobalActions
{
    bool diagInterruptEnabled{false};
    bool oemActionEnabled{false};
    bool powerCycleActionEnabled{false};
    bool resetActionEnabled{false};
    bool powerDownActionEnabled{false};
    bool alertActionEnabled{false};
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GlobalActions, diagInterruptEnabled,
                                   oemActionEnabled, powerCycleActionEnabled,
                                   resetActionEnabled, powerDownActionEnabled,
                                   alertActionEnabled);

class PefConfig
{
  public:
    PefConfig(const std::shared_ptr<sdbusplus::asio::connection>& conn,
              sdbusplus::asio::object_server& srv);

    // Non-copyable
    PefConfig(const PefConfig&) = delete;
    PefConfig& operator=(const PefConfig&) = delete;

  private:
    // Private
    std::shared_ptr<sdbusplus::asio::connection> conn;
    sdbusplus::asio::object_server& srv;

    std::shared_ptr<sdbusplus::asio::dbus_interface> iface;

    bool pefEnabled{false};

    bool postponeArmed{false};
    uint8_t postponeTimerSec{0};

    bool setInProgress{false};
    bool actionsEventMessagesEnabled{false};

    struct GlobalActions globalActions;

    uint8_t pefStartupDelay{0};
    uint8_t pefAlertStartupDelay{0};

    bool lastProcessedEventIdByBMC{true};

    std::string petSystemGuid{0};
    bool petSystemGuidOverride{false};

    // Methods
    void handleSetPostponeTimer(uint8_t newTimeout);

    void handleSetPefGlobalActionsConfig(uint8_t flags);
    uint8_t handleGetPefGlobalActionsConfig();

    void handleSetStartupDelay(uint8_t newDelay);
    void handleSetAlertStartupDelay(uint8_t newDelay);

    void handleSetPETSystemGUID(std::string guid);
    void handleSetPETSystemGUIDOverride(bool enable);

    void loadFromDisk();
    void saveToDisk();
};
