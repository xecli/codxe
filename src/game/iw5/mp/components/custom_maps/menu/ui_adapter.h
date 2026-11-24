#pragma once
#include "../loader/load_permission.h"
#include "../server/zone_pair_counters.h"
#include "ui_state.h"
namespace iw5_normal_file
{
// Post-consumption inspection only. Startup/idle readiness remains unchanged.
inline AdmissionResult ClassifyPairInspection(const NativeTransportObservation &t, const PairObservation &p)
{
    if (!PairTotalsConsistent(t, p))
        return AdmissionResult(AdmissionRefused, AdmissionProbeState);
    if (p.active || !p.consumed[ManifestPrelude] || !t.completedConsumed)
        return AdmissionResult(AdmissionBusy, AdmissionProbeState);
    if (p.totalObserved != p.totalOwned || p.totalOwned != p.totalConsumed)
        return AdmissionResult(AdmissionRefused, AdmissionProbeState);
    return AdmissionResult();
}
struct UiNativeOps
{
    void *user;
    bool (*identity)(void *);
    AdmissionResult (*snapshot)(void *, NativeTransportObservation &, PairObservation &);
    EngineCheck (*registration)(void *);
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
    bool (*lookup)(void *, unsigned, const char *, std::uint32_t &);
};
inline bool UiFixedName(unsigned type, const char *name)
{
    return name && ((type == 23u && !std::strcmp(name, "ui_mp/code.txt")) ||
                    (type == 5u && !std::strcmp(name, "$levelbriefing")) || (type == 7u && !std::strcmp(name, "2d")) ||
                    (type == 8u && !std::strcmp(name, "loadscreen_mp_codex_room01")));
}
class UiNativeAdapter
{
  private:
    UiNativeAdapter &operator=(const UiNativeAdapter &); // Reference binding is immutable; no assignment.
    const UiNativeOps &o_;
    bool pinned_;
    NativeTransportObservation total_;
    PairObservation pair_;
    static iw5_ui_observer::State Convert(const AdmissionResult &r)
    {
        return r.state == AdmissionReady  ? iw5_ui_observer::Ready
               : r.state == AdmissionBusy ? iw5_ui_observer::Pending
                                          : iw5_ui_observer::Refused;
    }
    static iw5_ui_observer::State CheckThunk(void *p)
    {
        return static_cast<UiNativeAdapter *>(p)->Check();
    }
    static bool PreludeThunk(void *p)
    {
        const UiNativeAdapter &a = *static_cast<UiNativeAdapter *>(p);
        return a.pinned_ && a.pair_.consumed[ManifestPrelude] != 0u;
    }
    static bool ReadThunk(void *p, std::uint32_t a, unsigned char *b, std::size_t n)
    {
        UiNativeAdapter &x = *static_cast<UiNativeAdapter *>(p);
        return x.o_.read(x.o_.user, a, b, n);
    }
    static bool LookupThunk(void *p, unsigned type, const char *name, std::uint32_t &out)
    {
        UiNativeAdapter &x = *static_cast<UiNativeAdapter *>(p);
        out = 0;
        if (!UiFixedName(type, name) || x.Check() != iw5_ui_observer::Ready)
            return false;
        const bool found = x.o_.lookup(x.o_.user, type, name, out);
        if (x.Check() != iw5_ui_observer::Ready)
        {
            out = 0;
            return false;
        }
        return found;
    }

  public:
    explicit UiNativeAdapter(const UiNativeOps &o) : o_(o), pinned_(false), total_(), pair_()
    {
    }
    iw5_ui_observer::State Check()
    {
        using namespace iw5_ui_observer;
        if (!o_.identity || !o_.snapshot || !o_.registration || !o_.read || !o_.lookup || !o_.identity(o_.user))
            return Refused;
        NativeTransportObservation total = {};
        PairObservation pair = {};
        AdmissionResult native = o_.snapshot(o_.user, total, pair);
        if (native.state != AdmissionReady)
            return Convert(native);
        native = ClassifyPairInspection(total, pair);
        if (native.state != AdmissionReady)
            return Convert(native);
        const EngineCheck registered = o_.registration(o_.user);
        if (registered != EngineReady)
            return registered == EngineBusy ? Pending : Refused;
        if (!o_.identity(o_.user))
            return Refused;
        NativeTransportObservation after = {};
        PairObservation pairAfter = {};
        native = o_.snapshot(o_.user, after, pairAfter);
        if (native.state != AdmissionReady)
            return Convert(native);
        if (ClassifyPairInspection(after, pairAfter).state != AdmissionReady || !SamePhysicalTransport(total, after) ||
            !SamePairObservation(pair, pairAfter))
            return Pending;
        if (pinned_ && (!SamePhysicalTransport(total_, after) || !SamePairObservation(pair_, pairAfter)))
            return Pending;
        total_ = after;
        pair_ = pairAfter;
        pinned_ = true;
        return Ready;
    }
    iw5_ui_observer::Ops ObserverOps()
    {
        iw5_ui_observer::Ops o = {this, CheckThunk, PreludeThunk, ReadThunk, LookupThunk};
        return o;
    }
    std::uint64_t PhysicalGeneration() const
    {
        return pinned_ ? total_.generation : 0u;
    }
};
// No frame budget before the first atomic consumed-PRELUDE Ready snapshot.
// Then at most256 consecutive real-frame samples (including Pending),
// 4 walks lifetime and2 walks per current file; the window never restarts.
// No result changes engine state; optional Pending/Refused remains diagnostic.
class UiAttemptBudget
{
    bool started_;
    unsigned frames_, attempts_, perFile_;
    std::uint64_t generation_;

  public:
    UiAttemptBudget() : started_(false), frames_(0), attempts_(0), perFile_(0), generation_(0)
    {
    }
    bool Frame(const AdmissionResult &consumedPrelude)
    {
        if (!started_)
        {
            if (consumedPrelude.state != AdmissionReady)
                return false;
            started_ = true;
        }
        if (frames_ >= 256u || attempts_ >= 4u)
            return false;
        ++frames_;
        return true;
    }
    bool Attempt(std::uint64_t generation)
    {
        if (!generation || attempts_ >= 4u)
            return false;
        if (generation != generation_)
        {
            generation_ = generation;
            perFile_ = 0u;
        }
        if (perFile_ >= 2u)
            return false;
        ++perFile_;
        ++attempts_;
        return true;
    }
};
} // namespace iw5_normal_file
