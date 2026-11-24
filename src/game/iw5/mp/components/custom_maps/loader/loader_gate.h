#pragma once
#include "file_hash.h"
namespace iw5_normal_file
{
struct ManifestEntry
{
    char name[32];
    Manifest file;
};
enum HeaderDecision
{
    ForwardHeader,
    OwnedHeader,
    BlockHeader
};
enum AuthDecision
{
    ForwardAuth,
    InitializedAuth,
    BlockAuth,
    QuarantineAuth
};
// Trusted application callbacks, no-throw; no guest function pointer admission.
struct GateRuntime
{
    void *user;
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
    std::uint32_t (*thread)(void *);
    bool (*tryOwner)(void *);
    void (*releaseOwner)(void *);
    bool (*substitutionsInactive)(void *);
    bool (*qualified)(void *, unsigned);
    Phase (*runHash)(void *, const Manifest &, std::uint32_t);
    Phase (*drainHash)(void *);
    bool (*hashQuiescent)(void *);
    bool (*consumeHash)(void *);
    int (*initialize)(void *, std::uint32_t, std::uint32_t, std::uint32_t);
    // Optional for legacy one-use profiles; mandatory for explicit completed rearm.
    bool (*retireHash)(void *);
};
class NativePolicy
{
  public:
    NativePolicy();
    bool Prepare(const ManifestEntry &, const GateRuntime &, bool controlledImmutableLifetime);
    HeaderDecision BeginHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller);
    // Standalone opt-in: each fully validated target header gets a fresh hash
    // generation only after the previous successful private generation retires.
    HeaderDecision BeginReusableHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller);
    // Opt-in bank entry: trusted immutable candidate; owner acquired before retirement.
    HeaderDecision BeginManifestHeader(const ManifestEntry &, std::uint32_t output, std::uint32_t record,
                                       std::uint32_t caller);
    bool EndHeader();
    bool RearmCompleted(std::uint64_t expectedGeneration);
    AuthDecision Auth(std::uint64_t argument, std::uint32_t caller);
    AuthDecision DrainAuthRefusal();
    bool Gate(unsigned operation, std::uint32_t handle);
    bool MayRelease() const;
    bool Disable();
    bool active() const
    {
        return active_;
    }
    bool enabled() const
    {
        return enabled_;
    }
    bool transportCompleted() const
    {
        return prepared_ && !enabled_ && !active_ && initialized_;
    }
    std::uint64_t generation() const
    {
        return generation_;
    }

  private:
    HeaderDecision BeginHeaderImpl(std::uint32_t output, std::uint32_t record, std::uint32_t caller, bool reusable);
    bool Ownership(bool activeRecord) const;
    bool RecordMatches() const;
    bool CallbacksComplete() const;
    bool CurrentThread() const;
    bool enabled_, prepared_, active_, inRoute_, routeAttempted_, blocked_, lifetime_, initialized_;
    std::uint64_t generation_;
    std::uint32_t thread_, record_, output_, handle_;
    unsigned char prefix_[12], name_[64], flags_[4];
    ManifestEntry manifest_;
    GateRuntime runtime_;
    bool repeatSealed_; // explicit disable or failed retirement never rearms
    NativePolicy(const NativePolicy &);
    NativePolicy &operator=(const NativePolicy &);
};
} // namespace iw5_normal_file
