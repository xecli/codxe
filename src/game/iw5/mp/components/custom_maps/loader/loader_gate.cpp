#include "loader_gate.h"
#include "../hooks/resident_state.h"
namespace iw5_normal_file
{
namespace
{
std::uint32_t Word(const unsigned char *p)
{
    return Be32(p);
}
bool AllowedOperation(unsigned op)
{
    return (op >= 1u && op <= 5u) || op == 7u;
}
} // namespace
NativePolicy::NativePolicy()
    : enabled_(false), prepared_(false), active_(false), inRoute_(false), routeAttempted_(false), blocked_(false),
      lifetime_(false), initialized_(false), generation_(0), thread_(0), record_(0), output_(0), handle_(0), runtime_(),
      repeatSealed_(false)
{
    std::memset(prefix_, 0, sizeof(prefix_));
    std::memset(name_, 0, sizeof(name_));
    std::memset(flags_, 0, sizeof(flags_));
    std::memset(&manifest_, 0, sizeof(manifest_));
}
bool NativePolicy::CallbacksComplete() const
{
    return runtime_.read && runtime_.thread && runtime_.tryOwner && runtime_.releaseOwner &&
           runtime_.substitutionsInactive && runtime_.qualified && runtime_.runHash && runtime_.drainHash &&
           runtime_.hashQuiescent && runtime_.consumeHash && runtime_.initialize;
}
bool NativePolicy::Prepare(const ManifestEntry &entry, const GateRuntime &runtime, bool controlled)
{
    if (prepared_ || active_ || !controlled || !ValidManifest(entry.file))
        return false;
    std::size_t n = 0;
    for (; n < sizeof(entry.name) && entry.name[n]; ++n)
    {
        const unsigned char c = static_cast<unsigned char>(entry.name[n]);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    if (!n || n == sizeof(entry.name))
        return false;
    runtime_ = runtime;
    if (!CallbacksComplete() || !runtime_.substitutionsInactive(runtime_.user) ||
        !runtime_.hashQuiescent(runtime_.user))
        return false;
    manifest_ = entry;
    lifetime_ = true;
    prepared_ = true;
    enabled_ = true;
    return true;
}
bool NativePolicy::CurrentThread() const
{
    return runtime_.thread(runtime_.user) == thread_;
}
bool NativePolicy::RecordMatches() const
{
    unsigned char bytes[0x8C];
    if (!runtime_.read(runtime_.user, record_, bytes, sizeof(bytes)))
        return false;
    return Word(bytes) == handle_ && std::memcmp(bytes, prefix_, 12u) == 0 &&
           std::memcmp(bytes + 12u, name_, 64u) == 0 && std::memcmp(bytes + 0x4Cu, flags_, 4u) == 0;
}
bool NativePolicy::Ownership(bool activeRecord) const
{
    if (!active_ || !enabled_ || !lifetime_ || blocked_ || !generation_ || !CurrentThread() ||
        output_ != record_ + 0x54u || !handle_ || handle_ == 0xFFFFFFFFu ||
        !runtime_.substitutionsInactive(runtime_.user) || !RecordMatches())
        return false;
    if (activeRecord)
    {
        unsigned char p[4];
        if (!runtime_.read(runtime_.user, 0x8288F780u, p, 4u) || Word(p) != record_)
            return false;
    }
    return true;
}
HeaderDecision NativePolicy::BeginHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller)
{
    return BeginHeaderImpl(output, record, caller, false);
}
HeaderDecision NativePolicy::BeginReusableHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller)
{
    return BeginHeaderImpl(output, record, caller, true);
}
HeaderDecision NativePolicy::BeginHeaderImpl(std::uint32_t output, std::uint32_t record, std::uint32_t caller,
                                             bool reusable)
{
    // Never forward a nested/foreign header into shared decoder state while owned.
    if (active_)
        return BlockHeader;
    if (generation_ == ~std::uint64_t(0))
        return ForwardHeader;
    // A default one-use or explicitly disabled profile still forwards unchanged.
    if (reusable && repeatSealed_)
        return ForwardHeader;
    if (!enabled_ && (!reusable || !prepared_ || !initialized_ || blocked_ || !lifetime_ || !runtime_.retireHash))
        return ForwardHeader;
    if (caller != 0x821F3B94u || record < 0x82C23E18u + 0x8Cu || record >= 0x82C23E18u + 33u * 0x8Cu ||
        (record - 0x82C23E18u) % 0x8Cu || output != record + 0x54u)
        return ForwardHeader;
    unsigned char bytes[0x8C];
    if (!runtime_.read(runtime_.user, record, bytes, sizeof(bytes)))
        return ForwardHeader;
    const std::uint32_t h = Word(bytes);
    if (!h || h == 0xFFFFFFFFu)
        return ForwardHeader;
    const std::size_t len = std::strlen(manifest_.name);
    if (std::memcmp(bytes + 12u, manifest_.name, len + 1u) != 0)
        return ForwardHeader;
    if (!runtime_.substitutionsInactive(runtime_.user) || !runtime_.hashQuiescent(runtime_.user))
        return ForwardHeader;
    if (!runtime_.tryOwner(runtime_.user))
        return BlockHeader;
    const std::uint32_t newThread = runtime_.thread(runtime_.user);
    if (!newThread)
    {
        runtime_.releaseOwner(runtime_.user);
        return ForwardHeader;
    }
    if (!enabled_)
    {
        // The exact next target record and private owner are established before
        // retiring anything. RetireConsumed closes no source handle and refuses
        // every pending, rejected, retained-event or retained-hash generation.
        repeatSealed_ = true; // a failed private retirement is never retried
        if (!RearmCompleted(generation_))
        {
            runtime_.releaseOwner(runtime_.user);
            return ForwardHeader;
        }
        repeatSealed_ = false;
    }
    thread_ = newThread;
    record_ = record;
    output_ = output;
    handle_ = h;
    std::memcpy(prefix_, bytes, 12u);
    std::memcpy(name_, bytes + 12u, 64u);
    std::memcpy(flags_, bytes + 0x4Cu, 4u);
    ++generation_;
    active_ = true;
    inRoute_ = false;
    routeAttempted_ = false;
    blocked_ = false;
    if (!Ownership(false))
    {
        active_ = false;
        runtime_.releaseOwner(runtime_.user);
        return ForwardHeader;
    }
    return OwnedHeader;
}
bool NativePolicy::Gate(unsigned op, std::uint32_t handle)
{
    if (!AllowedOperation(op) || !inRoute_ || handle != handle_ || !Ownership(true))
        return false;
    // Actual installed-code/host validation is called afresh for every operation.
    if (!runtime_.qualified(runtime_.user, op))
        return false;
    return Ownership(true);
}
AuthDecision NativePolicy::Auth(std::uint64_t argument, std::uint32_t caller)
{
    if (!active_)
        return ForwardAuth;
    if (!CurrentThread() || inRoute_ || routeAttempted_)
    {
        blocked_ = true;
        return BlockAuth;
    }
    if (caller != 0x821AC4F8u || !Ownership(true))
    {
        blocked_ = true;
        return BlockAuth;
    }
    if (argument != 0u)
        return ForwardAuth;
    inRoute_ = true;
    routeAttempted_ = true;
    if (!Gate(7u, handle_))
    {
        inRoute_ = false;
        return ForwardAuth;
    }
    const Phase p = runtime_.runHash(runtime_.user, manifest_.file, handle_);
    if (!runtime_.hashQuiescent(runtime_.user))
        return QuarantineAuth;
    if (p != Verified)
    {
        inRoute_ = false;
        return ForwardAuth;
    }
    if (!Gate(7u, handle_) || !runtime_.consumeHash(runtime_.user) || !Ownership(true))
    {
        inRoute_ = false;
        return ForwardAuth;
    }
    // Only this call owns the native mode1 write; callback returns signed result.
    const int initialized = runtime_.initialize(runtime_.user, 0x8288F7B0u, 0u, record_ + 12u);
    if (!Ownership(true) || !runtime_.qualified(runtime_.user, 7u))
    {
        blocked_ = true;
        return BlockAuth;
    }
    inRoute_ = false;
    initialized_ = initialized == 0;
    return initialized_ ? InitializedAuth : ForwardAuth;
}
AuthDecision NativePolicy::DrainAuthRefusal()
{
    if (!active_ || !inRoute_ || !CurrentThread())
        return BlockAuth;
    runtime_.drainHash(runtime_.user);
    if (!runtime_.hashQuiescent(runtime_.user))
        return QuarantineAuth;
    // No formerly quarantined attempt may initialize, even if a mock says Verified.
    inRoute_ = false;
    return ForwardAuth;
}
bool NativePolicy::EndHeader()
{
    if (!active_ || inRoute_ || !Ownership(false) || !runtime_.hashQuiescent(runtime_.user))
        return false;
    active_ = false;
    enabled_ = false;
    runtime_.releaseOwner(runtime_.user);
    return true;
}
bool NativePolicy::RearmCompleted(std::uint64_t expectedGeneration)
{
    if (!prepared_ || enabled_ || active_ || inRoute_ || blocked_ || !initialized_ || !lifetime_ ||
        !expectedGeneration || expectedGeneration != generation_ || generation_ == ~std::uint64_t(0) ||
        !runtime_.retireHash || !runtime_.hashQuiescent(runtime_.user) ||
        !runtime_.substitutionsInactive(runtime_.user))
        return false;
    if (!runtime_.retireHash(runtime_.user))
        return false;
    initialized_ = false;
    routeAttempted_ = false;
    thread_ = 0;
    record_ = 0;
    output_ = 0;
    handle_ = 0;
    std::memset(prefix_, 0, sizeof(prefix_));
    std::memset(name_, 0, sizeof(name_));
    std::memset(flags_, 0, sizeof(flags_));
    enabled_ = true;
    return true;
}
bool NativePolicy::MayRelease() const
{
    return !active_ && (!prepared_ || runtime_.hashQuiescent(runtime_.user));
}
bool NativePolicy::Disable()
{
    if (!MayRelease())
        return false;
    enabled_ = false;
    repeatSealed_ = true;
    return true;
}

HeaderDecision NativePolicy::BeginManifestHeader(const ManifestEntry &candidate, std::uint32_t output,
                                                 std::uint32_t record, std::uint32_t caller)
{
    if (active_)
        return BlockHeader;
    if (!prepared_ || !lifetime_ || repeatSealed_ || generation_ == ~std::uint64_t(0) || !ValidManifest(candidate.file))
        return BlockHeader;
    if (!enabled_ && (!initialized_ || blocked_ || inRoute_ || !runtime_.retireHash))
        return BlockHeader;
    std::size_t len = 0;
    for (; len < sizeof(candidate.name) && candidate.name[len]; ++len)
    {
        const unsigned char c = static_cast<unsigned char>(candidate.name[len]);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return BlockHeader;
    }
    if (!len || len == sizeof(candidate.name) || caller != 0x821F3B94u || record < 0x82C23E18u + 0x8Cu ||
        record >= 0x82C23E18u + 33u * 0x8Cu || (record - 0x82C23E18u) % 0x8Cu || output != record + 0x54u)
        return BlockHeader;
    unsigned char bytes[0x8C];
    if (!runtime_.read(runtime_.user, record, bytes, sizeof(bytes)))
        return BlockHeader;
    const std::uint32_t h = Word(bytes);
    if (!h || h == 0xFFFFFFFFu || std::memcmp(bytes + 12u, candidate.name, len + 1u))
        return BlockHeader;
    if (!runtime_.substitutionsInactive(runtime_.user) || !runtime_.hashQuiescent(runtime_.user) ||
        !runtime_.tryOwner(runtime_.user))
        return BlockHeader;
    const std::uint32_t newThread = runtime_.thread(runtime_.user);
    if (!newThread)
    {
        runtime_.releaseOwner(runtime_.user);
        return BlockHeader;
    }
    // Neither candidate identity nor generation is published until successful
    // consumed retirement. This is the same private retirement as legacy968.
    if (!enabled_)
    {
        repeatSealed_ = true;
        if (!RearmCompleted(generation_))
        {
            runtime_.releaseOwner(runtime_.user);
            return BlockHeader;
        }
        repeatSealed_ = false;
    }
    const ManifestEntry previous = manifest_;
    const std::uint64_t previousGeneration = generation_;
    manifest_ = candidate;
    thread_ = newThread;
    record_ = record;
    output_ = output;
    handle_ = h;
    std::memcpy(prefix_, bytes, 12u);
    std::memcpy(name_, bytes + 12u, 64u);
    std::memcpy(flags_, bytes + 0x4Cu, 4u);
    ++generation_;
    active_ = true;
    inRoute_ = false;
    routeAttempted_ = false;
    blocked_ = false;
    if (!Ownership(false))
    {
        manifest_ = previous;
        generation_ = previousGeneration;
        active_ = false;
        enabled_ = false;
        repeatSealed_ = true;
        runtime_.releaseOwner(runtime_.user);
        return BlockHeader;
    }
    return OwnedHeader;
}
} // namespace iw5_normal_file
