#pragma once
#include "zone_pair.h"
#include "../server/server_record.h"
namespace iw5_normal_file
{
enum NativeDispatchMode
{
    DispatchUnset,
    DispatchSingleton,
    DispatchPair
};
// Mode is claimed before preparation and never changes, even on refusal.
// Only one branch can be configured; both use the caller's same Reader lease.
class NativeDispatch
{
    NativePolicy singleton_;
    NativeManifestPair pair_;
    NativeDispatchMode mode_;
    bool configured_;
    ManifestEntry bank_[2];
    NativeDispatch(const NativeDispatch &);
    NativeDispatch &operator=(const NativeDispatch &);

  public:
    NativeDispatch() : mode_(DispatchUnset), configured_(false)
    {
        std::memset(bank_, 0, sizeof(bank_));
    }
    bool Prepare(const ManifestEntry &e, const GateRuntime &r, bool life)
    {
        if (mode_ == DispatchPair)
            return false;
        if (mode_ == DispatchUnset)
            mode_ = DispatchSingleton;
        if (!singleton_.Prepare(e, r, life))
            return false;
        configured_ = true;
        bank_[0] = e;
        return true;
    }
    bool PreparePair(const ManifestEntry (&e)[2], const GateRuntime &r, bool life)
    {
        if (mode_ != DispatchUnset)
            return false;
        mode_ = DispatchPair;
        configured_ = pair_.Prepare(e, r, life);
        if (configured_)
        {
            bank_[0] = e[0];
            bank_[1] = e[1];
        }
        return configured_;
    }
    bool pairMode() const
    {
        return mode_ == DispatchPair;
    }
    bool IsTargetHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller, const unsigned char *bytes,
                        std::size_t n) const
    {
        if (!configured_)
            return false;
        const unsigned count = pairMode() ? 2u : 1u;
        for (unsigned i = 0; i < count; ++i)
            if (IsFixedTargetHeader(output, record, caller, bytes, n, bank_[i].name))
                return true;
        return false;
    }
    HeaderDecision BeginReusableHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller)
    {
        return pairMode() ? pair_.BeginHeader(output, record, caller)
                          : singleton_.BeginReusableHeader(output, record, caller);
    }
    AuthDecision Auth(std::uint64_t arg, std::uint32_t caller)
    {
        return pairMode() ? pair_.Auth(arg, caller) : singleton_.Auth(arg, caller);
    }
    AuthDecision DrainAuthRefusal()
    {
        return pairMode() ? pair_.DrainAuthRefusal() : singleton_.DrainAuthRefusal();
    }
    bool Gate(unsigned op, std::uint32_t h)
    {
        return pairMode() ? pair_.Gate(op, h) : singleton_.Gate(op, h);
    }
    bool EndHeader()
    {
        return pairMode() ? pair_.EndHeader() : singleton_.EndHeader();
    }
    bool enabled() const
    {
        return pairMode() ? pair_.enabled() : singleton_.enabled();
    }
    bool active() const
    {
        return pairMode() ? pair_.active() : singleton_.active();
    }
    bool transportCompleted() const
    {
        return pairMode() ? pair_.transportCompleted() : singleton_.transportCompleted();
    }
    bool mainTransportCompleted() const
    {
        return pairMode() ? pair_.MainTransportCompleted() : singleton_.transportCompleted();
    }
    std::uint64_t generation() const
    {
        return pairMode() ? pair_.Snapshot().physicalGeneration : singleton_.generation();
    }
    PairObservation PairSnapshot() const
    {
        if (pairMode())
            return pair_.Snapshot();
        PairObservation z = {};
        return z;
    }
    bool RearmCompleted(std::uint64_t g)
    {
        return !pairMode() && singleton_.RearmCompleted(g);
    }
    bool RearmMainCompleted(std::uint64_t g)
    {
        return pairMode() && pair_.RearmMainCompleted(g);
    }
    bool MayRelease() const
    {
        return pairMode() ? pair_.MayRelease() : singleton_.MayRelease();
    }
    bool Disable()
    {
        return pairMode() ? pair_.Disable() : singleton_.Disable();
    }
};
} // namespace iw5_normal_file
