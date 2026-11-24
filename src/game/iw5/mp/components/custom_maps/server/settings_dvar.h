#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "server_policy.h"
namespace iw5_normal_file
{
// Fresh local scalar capture only. A Busy metadata result abandons the lookup;
// no returned native pointer or partial value may be followed on another frame.
enum SettingsDvarFailure
{
    SettingsPreMetadata,
    SettingsPostMetadata,
    SettingsAbsent,
    SettingsRecordRead,
    SettingsType,
    SettingsName,
    SettingsStringValue
};
struct SettingsDvarOps
{
    void *user;
    EngineCheck (*metadata)(void *);
    std::uint32_t (*find)(void *, const char *);
    bool (*read)(void *, std::uint32_t, void *, std::size_t);
    bool (*equalString)(void *, std::uint32_t, const char *, std::size_t);
    void (*diagnostic)(void *, SettingsDvarFailure, const char *, std::uint32_t, unsigned, unsigned);
};
struct SettingsDvarValue
{
    std::uint32_t value, object;
};
inline EngineCheck SettingsMetadata(const SettingsDvarOps &o)
{
    const EngineCheck state = o.metadata(o.user);
    return state == EngineReady ? EngineReady : state == EngineBusy ? EngineBusy : EngineInvalid;
}
inline std::uint32_t SettingsBe32(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
inline EngineCheck ReadSettingsDvar(const SettingsDvarOps &o, const char *name, unsigned type, const char *expected,
                                    SettingsDvarValue &out)
{
    SettingsDvarValue zero = {};
    out = zero;
    if (!o.metadata || !o.find || !o.read || !o.equalString || !o.diagnostic || !name)
        return EngineInvalid;
    EngineCheck state = SettingsMetadata(o);
    if (state != EngineReady)
    {
        o.diagnostic(o.user, SettingsPreMetadata, name, 0u, 0u, 0u);
        return state;
    }
    const std::uint32_t address = o.find(o.user, name);
    state = SettingsMetadata(o);
    if (state != EngineReady)
    {
        o.diagnostic(o.user, SettingsPostMetadata, name, address, 0u, 0u);
        return state;
    }
    if (!address)
    {
        o.diagnostic(o.user, SettingsAbsent, name, 0u, 0u, 0u);
        return EngineInvalid;
    }
    unsigned char record[12];
    if (!o.read(o.user, address, record, sizeof(record)))
    {
        o.diagnostic(o.user, SettingsRecordRead, name, address, 0u, 0u);
        return EngineInvalid;
    }
    if (record[6] != type)
    {
        o.diagnostic(o.user, SettingsType, name, address, record[6], type);
        return EngineInvalid;
    }
    const std::uint32_t nameAddress = SettingsBe32(record);
    if (!o.equalString(o.user, nameAddress, name, std::strlen(name) + 1u))
    {
        o.diagnostic(o.user, SettingsName, name, nameAddress, 0u, 0u);
        return EngineInvalid;
    }
    const std::uint32_t value = type == 0u ? record[8] : SettingsBe32(record + 8u);
    if (expected && !o.equalString(o.user, value, expected, std::strlen(expected) + 1u))
    {
        o.diagnostic(o.user, SettingsStringValue, name, value, 0u, 0u);
        return EngineInvalid;
    }
    // Publish only complete qualified scalars. No later metadata call can mask
    // an actual read/type/name/value error as a retryable Busy result.
    out.value = value;
    out.object = address;
    return EngineReady;
}
} // namespace iw5_normal_file
