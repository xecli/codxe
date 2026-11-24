#pragma once
#include "loader_gate.h"
namespace iw5_normal_file
{
enum ManifestRole
{
    ManifestPrelude = 0,
    ManifestMain = 1,
    NoManifest = 2
};
struct PairObservation
{
    bool configured, sealed, active, mainCompleted;
    unsigned activeRole, lastConsumedRole;
    std::uint64_t observed[2], owned[2], consumed[2], totalObserved, totalOwned, totalConsumed, physicalGeneration,
        mainLogicalGeneration;
};
// Opt-in fixed two-entry bank. One NativePolicy and the caller's one Reader
// lease remain shared. The legacy singleton API and implementation are unchanged.
class NativeManifestPair
{
    NativePolicy policy_;
    ManifestEntry entries_[2];
    GateRuntime runtime_;
    bool configured_, sealed_;
    unsigned activeRole_, lastConsumedRole_;
    std::uint64_t observed_[2], owned_[2], consumed_[2], totalObserved_, totalOwned_, totalConsumed_;
    static bool EntryValid(const ManifestEntry &e)
    {
        if (!ValidManifest(e.file))
            return false;
        std::size_t n = 0;
        for (; n < sizeof(e.name) && e.name[n]; ++n)
        {
            const unsigned char c = static_cast<unsigned char>(e.name[n]);
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
                return false;
        }
        return n && n < sizeof(e.name);
    }
    unsigned Role(std::uint32_t record) const
    {
        if (record < 0x82C23E18u + 0x8Cu || record >= 0x82C23E18u + 33u * 0x8Cu || (record - 0x82C23E18u) % 0x8Cu)
            return NoManifest;
        unsigned char bytes[0x8C];
        if (!runtime_.read(runtime_.user, record, bytes, sizeof(bytes)))
            return NoManifest;
        for (unsigned i = 0; i < 2u; ++i)
            if (!std::memcmp(bytes + 12u, entries_[i].name, std::strlen(entries_[i].name) + 1u))
                return i;
        return NoManifest;
    }
    NativeManifestPair(const NativeManifestPair &);
    NativeManifestPair &operator=(const NativeManifestPair &);

  public:
    NativeManifestPair()
        : runtime_(), configured_(false), sealed_(false), activeRole_(NoManifest), lastConsumedRole_(NoManifest),
          totalObserved_(0), totalOwned_(0), totalConsumed_(0)
    {
        std::memset(entries_, 0, sizeof(entries_));
        std::memset(observed_, 0, sizeof(observed_));
        std::memset(owned_, 0, sizeof(owned_));
        std::memset(consumed_, 0, sizeof(consumed_));
    }
    bool Prepare(const ManifestEntry (&entries)[2], const GateRuntime &runtime, bool lifetime)
    {
        if (configured_ || !runtime.retireHash || !EntryValid(entries[0]) || !EntryValid(entries[1]) ||
            !std::strcmp(entries[0].name, entries[1].name))
            return false;
        const std::size_t n = std::strlen(entries[1].name);
        if (n + 5u >= sizeof(entries[0].name) || std::strlen(entries[0].name) != n + 5u ||
            std::memcmp(entries[0].name, entries[1].name, n) || std::strcmp(entries[0].name + n, "_load"))
            return false;
        if (!policy_.Prepare(entries[0], runtime, lifetime))
            return false;
        entries_[0] = entries[0];
        entries_[1] = entries[1];
        runtime_ = runtime;
        configured_ = true;
        return true;
    }
    HeaderDecision BeginHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller)
    {
        if (policy_.active())
            return BlockHeader;
        if (!configured_)
            return ForwardHeader;
        const unsigned role = Role(record);
        if (role == NoManifest)
            return ForwardHeader;
        if (sealed_)
            return BlockHeader;
        if (observed_[role] == ~std::uint64_t(0) || totalObserved_ == ~std::uint64_t(0))
        {
            sealed_ = true;
            return BlockHeader;
        }
        ++observed_[role];
        ++totalObserved_;
        // Only PRELUDE is supported before the first consumed PRELUDE. Thereafter
        // both transitions are allowed; no transition itself claims UI registration.
        if (role == ManifestMain && !consumed_[ManifestPrelude])
        {
            sealed_ = true;
            return BlockHeader;
        }
        if (owned_[role] == ~std::uint64_t(0) || totalOwned_ == ~std::uint64_t(0))
        {
            sealed_ = true;
            return BlockHeader;
        }
        const HeaderDecision d = policy_.BeginManifestHeader(entries_[role], output, record, caller);
        if (d != OwnedHeader)
        {
            sealed_ = true;
            return d;
        }
        activeRole_ = role;
        ++owned_[role];
        ++totalOwned_;
        return OwnedHeader;
    }
    AuthDecision Auth(std::uint64_t arg, std::uint32_t caller)
    {
        return policy_.Auth(arg, caller);
    }
    AuthDecision DrainAuthRefusal()
    {
        return policy_.DrainAuthRefusal();
    }
    bool Gate(unsigned operation, std::uint32_t handle)
    {
        return policy_.Gate(operation, handle);
    }
    bool EndHeader()
    {
        if (activeRole_ >= 2u || !policy_.EndHeader())
            return false;
        const unsigned role = activeRole_;
        activeRole_ = NoManifest;
        if (!policy_.transportCompleted())
        {
            sealed_ = true;
            return true;
        }
        ++consumed_[role];
        ++totalConsumed_;
        lastConsumedRole_ = role;
        return true;
    }
    bool Disable()
    {
        if (!policy_.Disable())
            return false;
        sealed_ = true;
        return true;
    }
    // Explicit first-MAIN unload retirement. Actual caller must independently
    // prove engine unload and match the complete paired transport snapshot.
    bool RearmMainCompleted(std::uint64_t expectedPhysical)
    {
        if (!configured_ || sealed_ || policy_.active() || lastConsumedRole_ != ManifestMain ||
            consumed_[ManifestMain] != 1u || observed_[ManifestMain] != 1u || owned_[ManifestMain] != 1u ||
            expectedPhysical != policy_.generation() || !policy_.transportCompleted())
            return false;
        if (!runtime_.tryOwner(runtime_.user))
            return false;
        if (!runtime_.thread(runtime_.user))
        {
            runtime_.releaseOwner(runtime_.user);
            return false;
        }
        const bool ok = policy_.RearmCompleted(expectedPhysical);
        runtime_.releaseOwner(runtime_.user);
        if (!ok)
            sealed_ = true;
        return ok;
    }
    bool enabled() const
    {
        return configured_ && !sealed_ && policy_.enabled();
    }
    bool transportCompleted() const
    {
        return configured_ && !sealed_ && policy_.transportCompleted();
    }
    bool MayRelease() const
    {
        return policy_.MayRelease();
    }
    bool active() const
    {
        return policy_.active();
    }
    bool MainTransportCompleted() const
    {
        return configured_ && !sealed_ && !policy_.active() && lastConsumedRole_ == ManifestMain &&
               consumed_[ManifestMain] != 0u && policy_.transportCompleted();
    }
    PairObservation Snapshot() const
    {
        PairObservation r = {};
        r.configured = configured_;
        r.sealed = sealed_;
        r.active = policy_.active();
        r.mainCompleted = MainTransportCompleted();
        r.activeRole = activeRole_;
        r.lastConsumedRole = lastConsumedRole_;
        for (unsigned i = 0; i < 2u; ++i)
        {
            r.observed[i] = observed_[i];
            r.owned[i] = owned_[i];
            r.consumed[i] = consumed_[i];
        }
        r.totalObserved = totalObserved_;
        r.totalOwned = totalOwned_;
        r.totalConsumed = totalConsumed_;
        r.physicalGeneration = policy_.generation();
        r.mainLogicalGeneration = consumed_[ManifestMain];
        return r;
    }
};
} // namespace iw5_normal_file
