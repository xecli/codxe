#pragma once

#if defined(TU24_PROBE_SEQUENCE_HOST_TEST)
#include <cstddef>
#include <cstdint>
#else
#include "pch.h"
#endif

namespace iw5
{
namespace mp
{
namespace tu24
{
// 12-byte caller-owned record shape used by the retail %s_load caller. The
// diagnostic probe supplies local loader bindings only after live entry-window
// fingerprints match; product defaults remain unbound.
// Pointers are four bytes in the Xbox 360 build, so the retail record is 12 bytes.
struct XZoneInfo
{
    const char *name;
    int allocFlags;
    int freeFlags;
};

#ifdef _XBOX
static_assert(sizeof(XZoneInfo) == 12, "TU24 XZoneInfo size mismatch");
#endif
static_assert(offsetof(XZoneInfo, allocFlags) == sizeof(const char *), "TU24 XZoneInfo alloc offset mismatch");
static_assert(offsetof(XZoneInfo, freeFlags) == sizeof(const char *) + sizeof(int),
              "TU24 XZoneInfo free offset mismatch");

static const std::size_t MAX_SIMPLE_ZONE_NAME = 63;
static const char *const DEVELOPER_COMMAND = "iw5_custom_zone";

// The TU24 registrar stores exactly these three words in caller-owned storage.
// Keep this record resident for the process lifetime: the proven registrar has
// no removal path, and the engine retains the record and callback pointers.
struct cmd_function_s
{
    cmd_function_s *next;
    const char *name;
    void (*function)();
};

#ifdef _XBOX
static_assert(sizeof(cmd_function_s) == 12, "TU24 command record size mismatch");
#endif

// This is intentionally platform-neutral so it can be checked without the Xbox SDK.
struct XZoneInfoLayout
{
    std::uint32_t name;
    std::int32_t allocFlags;
    std::int32_t freeFlags;
};

static_assert(sizeof(XZoneInfoLayout) == 12, "TU24 XZoneInfo layout mismatch");
static_assert(offsetof(XZoneInfoLayout, allocFlags) == 4, "TU24 XZoneInfo layout alloc offset mismatch");
static_assert(offsetof(XZoneInfoLayout, freeFlags) == 8, "TU24 XZoneInfo layout free offset mismatch");

struct CommandRecordLayout
{
    std::uint32_t next;
    std::uint32_t name;
    std::uint32_t function;
};

static_assert(sizeof(CommandRecordLayout) == 12, "TU24 command layout mismatch");
static_assert(offsetof(CommandRecordLayout, next) == 0, "TU24 command layout next offset mismatch");
static_assert(offsetof(CommandRecordLayout, name) == 4, "TU24 command layout name offset mismatch");
static_assert(offsetof(CommandRecordLayout, function) == 8, "TU24 command layout function offset mismatch");

typedef void (*Cmd_AddCommandInternal_TU24_t)(const char *name, void (*function)(), cmd_function_s *storage);
typedef void (*Cmd_ArgvBuffer_TU24_t)(int index, char *buffer, int bufferLength);

// Diagnostic-only bindings. The frame-gated probe reuses the engine's own text
// queue and command-list lookup instead of invoking the registered handler.
typedef const char *(*TopStateName_TU24_t)(int localClientNum);
typedef void (*Cbuf_AddText_TU24_t)(int clientIndex, const char *text);
typedef cmd_function_s *(*Cmd_FindCommand_TU24_t)(const char *name);

// Read-only actual provider state, also required by the normal-file profile.
bool NormalFileSubstitutionsInactive();
bool IsSimpleZoneName(const char *name);
bool ParseDeveloperCommand(const char *commandLine, char *zoneName, std::size_t zoneNameCapacity);
XZoneInfo MakeZoneInfo(const char *zoneName);

typedef void (*DB_LoadXAssets_TU24_t)(XZoneInfo *zoneInfo, unsigned int zoneCount, int sync);
typedef int (*DB_IsZoneLoaded_TU24_t)(const char *name);

enum RawFilePresenceResult
{
    RawFileUnobserved,
    RawFileUnavailable,
    RawFileAbsent,
    RawFilePresent,
};

// This callback probes only the fixed candidate RawFile key and returns a
// scalar tri-state. It never exposes the engine's returned header pointer.
typedef RawFilePresenceResult (*RawFilePresenceProbe_TU24_t)();

enum ProbeSequenceStop
{
    ProbePreexistingZone,
    ProbeBaselineUnavailable,
    ProbeBaselinePresent,
    ProbeLoadDidNotReturn,
    ProbePostZoneAbsent,
    ProbePostUnavailable,
    ProbeComplete,
};

struct ProbeSequenceResult
{
    bool zoneExistedBefore;
    bool loadReturned;
    bool zoneExistsAfter;
    RawFilePresenceResult before;
    RawFilePresenceResult after;
    ProbeSequenceStop stop;
};

// Shared one-shot claim used by production before it mutates resident request
// storage and by host tests to exercise re-entry behavior.
inline bool TryClaimProbeRequest(bool &submitted)
{
    if (submitted)
        return false;
    submitted = true;
    return true;
}

inline bool ProbeSequenceIndicatesLoaded(const ProbeSequenceResult &result)
{
    return result.loadReturned && result.zoneExistsAfter;
}

// Shared production/test sequencing seam. The callbacks perform the real
// engine operations in production; host tests inject deterministic callbacks.
template <typename ZoneProbe, typename RawFileProbe, typename Loader>
ProbeSequenceResult RunProbeSequence(ZoneProbe zoneProbe, RawFileProbe rawFileProbe, Loader loader)
{
    ProbeSequenceResult result = {};
    result.zoneExistedBefore = zoneProbe();
    if (result.zoneExistedBefore)
    {
        result.zoneExistsAfter = true;
        result.stop = ProbePreexistingZone;
        return result;
    }

    result.before = rawFileProbe();
    if (result.before == RawFilePresent)
    {
        result.stop = ProbeBaselinePresent;
        return result;
    }
    if (result.before != RawFileAbsent)
    {
        result.stop = ProbeBaselineUnavailable;
        return result;
    }

    result.loadReturned = loader();
    if (!result.loadReturned)
    {
        result.stop = ProbeLoadDidNotReturn;
        return result;
    }

    result.zoneExistsAfter = zoneProbe();
    if (!result.zoneExistsAfter)
    {
        result.stop = ProbePostZoneAbsent;
        return result;
    }

    result.after = rawFileProbe();
    result.stop =
        result.after != RawFileAbsent && result.after != RawFilePresent ? ProbePostUnavailable : ProbeComplete;
    return result;
}

struct RuntimeBindings
{
    DB_LoadXAssets_TU24_t loadXAssets;
    DB_IsZoneLoaded_TU24_t isZoneLoaded;
    RawFilePresenceProbe_TU24_t rawFilePresenceProbe;
};

struct ClaimedProbeSequenceResult
{
    bool claimed;
    ProbeSequenceResult sequence;
};

template <typename Prepare, typename ZoneProbe, typename RawFileProbe, typename Loader>
ClaimedProbeSequenceResult RunClaimedProbeSequence(bool &submitted, Prepare prepare, ZoneProbe zoneProbe,
                                                   RawFileProbe rawFileProbe, Loader loader)
{
    ClaimedProbeSequenceResult result = {};
    if (!TryClaimProbeRequest(submitted))
        return result;
    prepare();
    result.sequence = RunProbeSequence(zoneProbe, rawFileProbe, loader);
    result.claimed = true;
    return result;
}

struct LoadResult
{
    bool accepted;
    bool loaded;
    bool zoneExistedBefore;
    bool zoneExistsAfter;
    RawFilePresenceResult rawFilePresenceBefore;
    RawFilePresenceResult rawFilePresenceAfter;
};

// Implemented beside the DB_FindXAssetHeader detour so the diagnostic always
// calls its verified original trampoline rather than re-entering the hook.
RawFilePresenceResult ProbeCandidateRawFileMode0();

// The defaults intentionally bind no engine address; a non-null entry must come
// from a separately verified image. LoadCustomZone refuses to call the engine
// while either required binding is null.
RuntimeBindings DefaultRuntimeBindings();
LoadResult LoadCustomZone(const char *zoneName, const RuntimeBindings &bindings);

// The proven TU24 handler ABI is no-argument. It retrieves argument 1 from the
// current command context with Cmd_ArgvBuffer before validating the stem.
void RegisterDeveloperCommand();
void ShutdownResidentRoomProvider();
void ExecuteDeveloperCommand();

// Diagnostic-only: the bounded frame hook calls this for local client 0. Once
// the engine reports the exact top state "main" and entry guards pass, it queues
// one valid diagnostic command through the engine text buffer and arms one
// atomic dispatch token. The handler can construct call-local loader bindings
// only after consuming that token and rechecking both live fingerprints. Every
// guard fails closed, logs one bounded reason and is never retried; this callback
// never directly calls the handler or loader.
void TryEnqueueInvalidTopProbe(int localClientNum);

} // namespace tu24
} // namespace mp
} // namespace iw5
