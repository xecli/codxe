#pragma once
#if defined(_XBOX)
#include "artwork_transport.h"
#include "../loader/file_adapter.h"
namespace iw5_normal_file
{
// A physically separate resident hash/request/OVERLAPPED/buffer. Nonhash native
// operations delegate the existing exact owner/read/attestation/init callbacks.
// Hash Run/Drain/Consume/phase never reach the pair Request instance.
class FrontendNativeRequest
{
    FrontendArtworkTransport &transport_;
    const GateRuntime &shared_;
    NativeGate gate_;
    NativeHashRequest request_;
    FrontendNativeRequest(const FrontendNativeRequest &);
    FrontendNativeRequest &operator=(const FrontendNativeRequest &);
    static FrontendNativeRequest &Self(void *p)
    {
        return *static_cast<FrontendNativeRequest *>(p);
    }
    static bool Check(void *p, NativeOperation op, std::uint32_t h)
    {
        return static_cast<FrontendArtworkTransport *>(p)->Gate(static_cast<unsigned>(op), h);
    }
    static NativeGate MakeGate(FrontendArtworkTransport &t)
    {
        NativeGate g = {&t, Check};
        return g;
    }
    static bool Read(void *p, std::uint32_t a, unsigned char *b, std::size_t n)
    {
        FrontendNativeRequest &s = Self(p);
        return s.shared_.read(s.shared_.user, a, b, n);
    }
    static std::uint32_t Thread(void *p)
    {
        FrontendNativeRequest &s = Self(p);
        return s.shared_.thread(s.shared_.user);
    }
    static bool Owner(void *p)
    {
        FrontendNativeRequest &s = Self(p);
        return s.shared_.tryOwner(s.shared_.user);
    }
    static void Release(void *p)
    {
        FrontendNativeRequest &s = Self(p);
        s.shared_.releaseOwner(s.shared_.user);
    }
    static bool Inactive(void *p)
    {
        FrontendNativeRequest &s = Self(p);
        return s.shared_.substitutionsInactive(s.shared_.user);
    }
    static bool Qualified(void *p, unsigned op)
    {
        FrontendNativeRequest &s = Self(p);
        return s.shared_.qualified(s.shared_.user, op);
    }
    static Phase Run(void *p, const Manifest &m, std::uint32_t h)
    {
        return Self(p).request_.Run(m, h);
    }
    static Phase Drain(void *p)
    {
        return Self(p).request_.DrainRefusal();
    }
    static bool Quiescent(void *p)
    {
        const NativeHashRequest &r = Self(p).request_;
        return r.phase() == Idle || r.MayReturnToEngine();
    }
    static bool Consume(void *p)
    {
        return Self(p).request_.ConsumeVerification();
    }
    static int Initialize(void *p, std::uint32_t c, std::uint32_t a, std::uint32_t n)
    {
        FrontendNativeRequest &s = Self(p);
        return s.shared_.initialize(s.shared_.user, c, a, n);
    }

  public:
    FrontendNativeRequest(FrontendArtworkTransport &t, const GateRuntime &shared)
        : transport_(t), shared_(shared), gate_(MakeGate(t)), request_(gate_)
    {
    }
    GateRuntime Runtime()
    {
        GateRuntime r = {};
        if (!shared_.read || !shared_.thread || !shared_.tryOwner || !shared_.releaseOwner ||
            !shared_.substitutionsInactive || !shared_.qualified || !shared_.initialize)
            return r;
        r.user = this;
        r.read = Read;
        r.thread = Thread;
        r.tryOwner = Owner;
        r.releaseOwner = Release;
        r.substitutionsInactive = Inactive;
        r.qualified = Qualified;
        r.runHash = Run;
        r.drainHash = Drain;
        r.hashQuiescent = Quiescent;
        r.consumeHash = Consume;
        r.initialize = Initialize;
        r.retireHash = 0;
        return r;
    }
    Phase phase() const
    {
        return request_.phase();
    }
    Failure failure() const
    {
        return request_.failure();
    }
    bool MayReturnToEngine() const
    {
        return request_.MayReturnToEngine();
    }
};
} // namespace iw5_normal_file
#endif
