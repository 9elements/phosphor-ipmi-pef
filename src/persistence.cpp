#include "persistence.hpp"

#include <nlohmann/json.hpp>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace phosphor::pef::persist
{
namespace fs = std::filesystem;
using nlohmann::json;

// ---------------------------
// JSON (de)serialization
// ---------------------------
static void to_json(json& j, const FilterEntry& e)
{
    j = json{
        {"id", e.id},
        {"enabled", e.enabled},
        {"sensorType", e.sensorType},
        {"sensorNumber", e.sensorNumber},
        {"eventType", e.eventType},
        {"eventOffsetMask", e.eventOffsetMask},
        {"actionMask", e.actionMask},
        {"description", e.description},
    };
}

static void from_json(const json& j, FilterEntry& e)
{
    j.at("id").get_to(e.id);
    e.enabled = j.value("enabled", true);
    e.sensorType = j.value("sensorType", 0);
    e.sensorNumber = j.value("sensorNumber", 0);
    e.eventType = j.value("eventType", 0);
    e.eventOffsetMask = j.value("eventOffsetMask", 0U);
    e.actionMask = j.value("actionMask", 0);
    e.description = j.value("description", std::string{});
}

static void to_json(json& j, const PefModel& m)
{
    j = json{
        {"schemaVersion", m.configVersion},
        {"enabled", m.enabled},
        {"postponeTimerSec", m.postponeTimerSec},
        {"postponeArmed", m.postponeArmed},
        {"lastProcessedEventId", m.lastProcessedEventId},
        {"filters", m.filters},
    };
}

static void from_json(const json& j, PefModel& m)
{
    m.configVersion = j.value("schemaVersion", std::string{"1"});
    m.enabled = j.value("enabled", false);
    m.postponeTimerSec = j.value("postponeTimerSec", 0U);
    m.postponeArmed = j.value("postponeArmed", false);
    m.lastProcessedEventId = j.value("lastProcessedEventId", 0ULL);

    if (j.contains("filters"))
    {
        m.filters = j.at("filters").get<std::vector<FilterEntry>>();
    }
    else
    {
        m.filters.clear();
    }
}

// ---------------------------
// Atomic save helpers
// ---------------------------
static std::string sysErr()
{
    return std::string(std::strerror(errno));
}

static bool ensureDir(const fs::path& dir, std::string& err)
{
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
    {
        err = "create_directories(" + dir.string() + ") failed: " + ec.message();
        return false;
    }
    return true;
}

static bool fsyncFd(int fd, std::string& err)
{
    if (::fsync(fd) != 0)
    {
        err = "fsync failed: " + sysErr();
        return false;
    }
    return true;
}

static bool fsyncPath(const fs::path& p, int flags, std::string& err)
{
    const int fd = ::open(p.c_str(), flags);
    if (fd < 0)
    {
        err = "open(" + p.string() + ") failed: " + sysErr();
        return false;
    }

    bool ok = fsyncFd(fd, err);
    ::close(fd);
    return ok;
}

static std::string randomSuffix()
{
    // Uniqueness sufficient for tmp-file names in same directory.
    std::random_device rd;
    std::mt19937_64 gen(rd());
    const uint64_t v = gen();
    return std::to_string(static_cast<unsigned long long>(v));
}

static fs::path makeTempPathSameDir(const fs::path& finalPath)
{
    const auto dir = finalPath.parent_path();
    const auto base = finalPath.filename().string();
    return dir / (base + ".tmp." + std::to_string(::getpid()) + "." + randomSuffix());
}

// ---------------------------
// Public API (try/catch based)
// ---------------------------
Status loadModel(PefModel& outModel, const fs::path& filePath) noexcept
{
    try
    {
        std::error_code ec;
        if (!fs::exists(filePath, ec))
        {
            // Not an error: first boot / no config yet.
            return Status{true, {}};
        }
        if (ec)
        {
            return Status{false, "exists(" + filePath.string() + ") failed: " + ec.message()};
        }

        std::ifstream in(filePath, std::ios::binary);
        if (!in.is_open())
        {
            return Status{false, "open for read failed: " + filePath.string()};
        }

        json j;
        in >> j; // may throw on parse errors
        outModel = j.get<PefModel>(); // may throw on type errors

        return Status{true, {}};
    }
    catch (const std::exception& e)
    {
        return Status{false, std::string("loadModel exception: ") + e.what()};
    }
    catch (...)
    {
        return Status{false, "loadModel exception: unknown"};
    }
}

Status saveModel(const PefModel& model, const fs::path& filePath) noexcept
{
    try
    {
        std::string err;

        if (!ensureDir(filePath.parent_path(), err))
        {
            return Status{false, err};
        }

        // Serialize first: fail fast without touching files.
        json j = model;
        const std::string payload = j.dump(2) + "\n";

        const fs::path tmpPath = makeTempPathSameDir(filePath);

        // 1) Write temp file
        int tmpFd = ::open(tmpPath.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0644);
        if (tmpFd < 0)
        {
            return Status{false, "open temp for write failed: " + tmpPath.string() +
                                     ": " + sysErr()};
        }

        // Ensure fd closed on all paths.
        auto closeTmp = [&]() {
            if (tmpFd >= 0)
            {
                ::close(tmpFd);
                tmpFd = -1;
            }
        };

        ssize_t written = 0;
        const char* buf = payload.data();
        size_t remaining = payload.size();

        while (remaining > 0)
        {
            const ssize_t n = ::write(tmpFd, buf + written, remaining);
            if (n < 0)
            {
                const std::string werr = "write temp failed: " + sysErr();
                closeTmp();
                std::error_code rmEc;
                fs::remove(tmpPath, rmEc);
                return Status{false, werr};
            }
            written += n;
            remaining -= static_cast<size_t>(n);
        }

        // 2) fsync temp file
        if (!fsyncFd(tmpFd, err))
        {
            closeTmp();
            std::error_code rmEc;
            fs::remove(tmpPath, rmEc);
            return Status{false, err};
        }

        closeTmp();

        // 3) Atomic rename into place (must be same dir)
        {
            std::error_code ec;
            fs::rename(tmpPath, filePath, ec);
            if (ec)
            {
                std::error_code rmEc;
                fs::remove(tmpPath, rmEc);
                return Status{false, "rename(" + tmpPath.string() + " -> " +
                                         filePath.string() + ") failed: " + ec.message()};
            }
        }

        // 4) fsync directory to persist rename metadata
        //    Use O_DIRECTORY when available; fallback to O_RDONLY if needed.
        int dirFlags = O_RDONLY;
#ifdef O_DIRECTORY
        dirFlags |= O_DIRECTORY;
#endif
        if (!fsyncPath(filePath.parent_path(), dirFlags, err))
        {
            // File is already in place; report error but do not attempt rollback.
            return Status{false, "fsync directory failed: " + err};
        }

        return Status{true, {}};
    }
    catch (const std::exception& e)
    {
        return Status{false, std::string("saveModel exception: ") + e.what()};
    }
    catch (...)
    {
        return Status{false, "saveModel exception: unknown"};
    }
}

} // namespace phosphor::pef::persist
