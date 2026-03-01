#pragma once

#include <filesystem>
#include <string>

// Forward declare or include your model header.
// Prefer: #include "Model.hpp"
#include "pef-manager.hpp" // contains PefModel / FilterEntry in your current layout

namespace phosphor::pef::persist
{
struct Status
{
    bool ok{false};
    std::string error{};
};

// Loads JSON into `outModel`. If the file does not exist, returns ok=true and
// leaves `outModel` as default constructed (or whatever it already is).
Status loadModel(PefModel& outModel,
                 const std::filesystem::path& filePath =
                     "/var/lib/phosphor-pef/pef.json") noexcept;

// Atomically saves JSON: write temp in same dir -> fsync temp -> rename -> fsync dir.
Status saveModel(const PefModel& model,
                 const std::filesystem::path& filePath =
                     "/var/lib/phosphor-pef/pef.json") noexcept;

} // namespace phosphor::pef::persist
