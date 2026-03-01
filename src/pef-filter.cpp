
#include "pef-filter.hpp"

#include <phosphor-logging/lg2.hpp>

PefFilterEntry::PefFilterEntry(sdbusplus::asio::object_server& srv, uint8_t _id,
                               FilterFields _fields) : srv(srv)
{
    id = _id;
    fields = _fields;

    entryPath = "/xyz/openbmc_project/pef/filters/" + std::to_string(id);

    iface =
        srv.add_interface(entryPath, "xyz.openbmc_project.PEF.Filter.Entry");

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

    iface->register_property("WriteProtected", fields.writeProtected,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("EventFilterAction", fields.eventFilterAction,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("AlertPolicyNumber", fields.alertPolicyNumber,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("EventSeverity", fields.eventSeverity,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("GeneratorID", fields.generatorID,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("SensorType", fields.sensorType,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("SensorNumber", fields.sensorNumber,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_property("EventType", fields.eventType,
                             sdbusplus::asio::PropertyPermission::readOnly);

    iface->register_method("GetFilterDataAsRawIPMI",
                           [this]() -> std::array<uint8_t, 20> {
                               rawData = pef::filterFieldsToRaw(fields);
                               return rawData;
                           });

    iface->initialize();
}
