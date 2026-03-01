
#include "pef-alert.hpp"

#include <phosphor-logging/lg2.hpp>

PefAlertPolicyEntry::PefAlertPolicyEntry(
    sdbusplus::asio::object_server& srv, uint8_t _id, bool enabled,
    uint8_t type, uint8_t channel, uint8_t destination, bool eventSpecific,
    uint8_t alertStringSet) : srv(srv)
{
    id = _id;
    fields.enabled = enabled;
    fields.type = type;
    fields.channel = channel;
    fields.destination = destination;
    fields.eventSpecific = eventSpecific;
    fields.alertStringSet = alertStringSet;

    entryPath = "/xyz/openbmc_project/pef/alerts/" + std::to_string(id);

    iface = srv.add_interface(entryPath,
                              "xyz.openbmc_project.PEF.AlertPolicy.Entry");

    iface->register_property("Id", id,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property_rw(
        "Enabled", fields.enabled, sdbusplus::vtable::property_::emits_change,
        // Setter
        [this](const bool& newValue, bool& property) {
            property = newValue;
            fields.enabled = property;
            return true;
        },
        // Getter
        [this](bool& property) { return fields.enabled; });

    iface->register_property("PolicyType", fields.type,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("AlertChannel", fields.channel,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("AlertDestination", fields.destination,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("EventSpecificAlert", fields.eventSpecific,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("AlertStringSet", fields.alertStringSet,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->initialize();
}
