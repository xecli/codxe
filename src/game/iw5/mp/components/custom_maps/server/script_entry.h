#pragma once
#include "settings_dvar.h"
namespace iw5_normal_file
{
static const char ScriptEntryMarkerName[] = "iw5dev_script_entry";
static const char ScriptEntryMarkerValue[] = "room01_proper_v1";
// One first-start proof per resident profile lifetime. Never reset for a rematch.
// Caller retains existing exact title/owner/native/DB readiness checks in Ops.
struct ScriptEntryMarkerState
{
    bool absentBeforeFirstStart, observedAfterFirstStart;
};
inline EngineCheck PrepareScriptEntryMarker(const SettingsDvarOps &o, bool firstStartAlreadyIssued,
                                            ScriptEntryMarkerState &state)
{
    if (firstStartAlreadyIssued || state.observedAfterFirstStart)
        return EngineInvalid;
    state.absentBeforeFirstStart = false;
    if (!o.metadata || !o.find)
        return EngineInvalid;
    EngineCheck ready = SettingsMetadata(o);
    if (ready != EngineReady)
        return ready;
    const std::uint32_t existing = o.find(o.user, ScriptEntryMarkerName);
    ready = SettingsMetadata(o);
    if (ready != EngineReady)
        return ready;
    if (existing)
        return EngineInvalid;
    state.absentBeforeFirstStart = true;
    return EngineReady;
}
inline EngineCheck ObserveScriptEntryMarker(const SettingsDvarOps &o, bool firstStartIssued, bool fullGraphAccepted,
                                            ScriptEntryMarkerState &state)
{
    // Already-observed is refused, not recycled as proof of another execution.
    if (!firstStartIssued || !fullGraphAccepted || !state.absentBeforeFirstStart || state.observedAfterFirstStart)
        return EngineInvalid;
    // VM initialization may still be pending after graph registration.
    // This fresh guarded lookup grants no cached pointer/readiness across frames.
    if (!o.metadata || !o.find)
        return EngineInvalid;
    EngineCheck pending = SettingsMetadata(o);
    if (pending != EngineReady)
        return pending;
    const std::uint32_t present = o.find(o.user, ScriptEntryMarkerName);
    pending = SettingsMetadata(o);
    if (pending != EngineReady)
        return pending;
    if (!present)
        return EngineBusy;
    SettingsDvarValue actual = {};
    const EngineCheck result = ReadSettingsDvar(o, ScriptEntryMarkerName, 7u, ScriptEntryMarkerValue, actual);
    if (result != EngineReady)
        return result;
    // Recheck readiness after the typed read before publishing this one observation.
    const EngineCheck ready = SettingsMetadata(o);
    if (ready != EngineReady)
        return ready;
    state.observedAfterFirstStart = true;
    return EngineReady;
}
} // namespace iw5_normal_file
