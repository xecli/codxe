#pragma once
#include "../loader/load_dispatch.h"
namespace iw5_normal_file
{
enum FrontendHeaderTarget
{
    FrontendOther,
    FrontendUi,
    FrontendConflict
};
enum FrontendAuthOwner
{
    FrontendAuthStock,
    FrontendAuthPair,
    FrontendAuthUi,
    FrontendAuthConflict
};
struct FrontendObservation
{
    bool nameValid, bound, attempted, active, completed, failed;
    std::uint64_t generation, observedHeaders, ownedHeaders, initializedAuth, completedHeaders;
    Phase requestPhase;
};
// Separate singleton transport; never calls a PairPolicy or modifies pair counts.
// Caller serializes through the existing HeaderEntry/AdmissionScope protocol.
class FrontendArtworkTransport
{
    NativeDispatch dispatch_;
    char name_[32];
    bool nameValid_, bound_, attempted_, failed_;
    std::uint64_t observed_, owned_, initialized_, completed_;
    FrontendArtworkTransport(const FrontendArtworkTransport &);
    FrontendArtworkTransport &operator=(const FrontendArtworkTransport &);
    static bool Equal(const char *a, const char *b, unsigned n)
    {
        if (!a || !b)
            return false;
        for (unsigned i = 0; i < n; ++i)
        {
            if (a[i] != b[i])
                return false;
            if (!a[i])
                return true;
        }
        return false;
    }
    static bool NameCopy(const char *s, char *out)
    {
        if (!s)
            return false;
        for (unsigned i = 0; i < 32u; ++i)
        {
            const char c = s[i];
            out[i] = c;
            if (!c)
                return i != 0u;
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
                return false;
        }
        return false;
    }
    bool ExactName(const unsigned char *b, std::size_t n) const
    {
        if (!nameValid_ || !b || n != 0x8cu)
            return false;
        for (unsigned i = 0; i < 32u; ++i)
        {
            if (b[12u + i] != static_cast<unsigned char>(name_[i]))
                return false;
            if (!name_[i])
                return true;
        }
        return false;
    }

  public:
    explicit FrontendArtworkTransport(const char *exactUiName)
        : nameValid_(false), bound_(false), attempted_(false), failed_(false), observed_(0), owned_(0), initialized_(0),
          completed_(0)
    {
        std::memset(name_, 0, sizeof(name_));
        nameValid_ = NameCopy(exactUiName, name_);
    }
    // authenticatedBinding is external actual-package/manifest authority. False or
    // missing manifest stays unbound. No built-in hash or invented package exists.
    bool Bind(const ManifestEntry *manifest, const GateRuntime &runtime, const ManifestEntry (&pair)[2], bool lifetime,
              bool authenticatedBinding)
    {
        if (!nameValid_ || bound_ || attempted_ || failed_ || observed_ || !authenticatedBinding || !manifest ||
            !lifetime || !Equal(manifest->name, name_, 32u) || Equal(name_, pair[0].name, 32u) ||
            Equal(name_, pair[1].name, 32u) || !ValidManifest(manifest->file))
            return false;
        if (!dispatch_.Prepare(*manifest, runtime, lifetime))
            return false;
        bound_ = true;
        return true;
    }
    FrontendHeaderTarget Classify(const unsigned char *record, std::size_t n, bool pairTarget) const
    {
        const bool ui = ExactName(record, n);
        return ui ? (pairTarget ? FrontendConflict : FrontendUi) : FrontendOther;
    }
    HeaderDecision Begin(std::uint32_t output, std::uint32_t record, std::uint32_t caller,
                         const unsigned char *captured, std::size_t n, bool pairTarget, bool pairActive)
    {
        const FrontendHeaderTarget target = Classify(captured, n, pairTarget);
        if (target == FrontendOther)
            return dispatch_.active() ? BlockHeader : ForwardHeader;
        if (target == FrontendConflict)
        {
            failed_ = true;
            return BlockHeader;
        }
        if (observed_ == ~std::uint64_t(0))
        {
            failed_ = true;
            return BlockHeader;
        }
        ++observed_;
        if (!bound_ || attempted_ || pairActive || dispatch_.active())
        {
            failed_ = true;
            return BlockHeader;
        }
        attempted_ = true;
        const HeaderDecision d = dispatch_.BeginReusableHeader(output, record, caller);
        if (d != OwnedHeader || dispatch_.generation() != 1u)
        {
            failed_ = true;
            return BlockHeader;
        }
        ++owned_;
        return OwnedHeader;
    }
    FrontendAuthOwner AuthOwner(bool pairActive) const
    {
        if (dispatch_.active())
            return pairActive ? FrontendAuthConflict : FrontendAuthUi;
        return pairActive ? FrontendAuthPair : FrontendAuthStock;
    }
    AuthDecision Auth(std::uint64_t argument, std::uint32_t caller, bool pairActive)
    {
        if (AuthOwner(pairActive) != FrontendAuthUi)
        {
            if (pairActive && dispatch_.active())
                failed_ = true;
            return pairActive && dispatch_.active() ? BlockAuth : ForwardAuth;
        }
        const AuthDecision d = dispatch_.Auth(argument, caller);
        if (d == InitializedAuth)
        {
            if (initialized_ == ~std::uint64_t(0))
            {
                failed_ = true;
                return BlockAuth;
            }
            ++initialized_;
        }
        if (d == BlockAuth)
            failed_ = true;
        return d;
    }
    AuthDecision Drain()
    {
        if (!dispatch_.active())
        {
            failed_ = true;
            return BlockAuth;
        }
        const AuthDecision d = dispatch_.DrainAuthRefusal();
        if (d == BlockAuth)
            failed_ = true;
        return d;
    }
    bool Gate(unsigned op, std::uint32_t handle)
    {
        return bound_ && dispatch_.active() && dispatch_.Gate(op, handle);
    }
    bool End(Phase actualUiRequestPhase)
    {
        if (!dispatch_.active() || !dispatch_.EndHeader())
        {
            failed_ = true;
            return false;
        }
        if (dispatch_.transportCompleted() && actualUiRequestPhase == Consumed && dispatch_.generation() == 1u &&
            owned_ == 1u && initialized_ == 1u)
        {
            completed_ = 1u;
            return true;
        }
        failed_ = true;
        return true;
    }
    FrontendObservation Observe(Phase actualUiRequestPhase) const
    {
        FrontendObservation o = {};
        o.nameValid = nameValid_;
        o.bound = bound_;
        o.attempted = attempted_;
        o.active = dispatch_.active();
        o.generation = dispatch_.generation();
        o.observedHeaders = observed_;
        o.ownedHeaders = owned_;
        o.initializedAuth = initialized_;
        o.completedHeaders = completed_;
        o.requestPhase = actualUiRequestPhase;
        o.failed = failed_;
        o.completed = bound_ && !failed_ && !o.active && completed_ == 1u && actualUiRequestPhase == Consumed &&
                      dispatch_.transportCompleted();
        return o;
    }
    bool Active() const
    {
        return dispatch_.active();
    }
    bool Bound() const
    {
        return bound_;
    }
    bool MayRelease() const
    {
        return dispatch_.MayRelease();
    }
    bool Disable()
    {
        return dispatch_.Disable();
    }
};
} // namespace iw5_normal_file
