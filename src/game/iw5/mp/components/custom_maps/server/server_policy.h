#pragma once
#include <cstdint>
#include "server_clock.h"
namespace iw5_normal_file
{
// A frame invocation is supplied by the authenticated title frame consumer.
// No callback pumps the engine or repeats a side effect. Busy waits return to it.
enum EngineCheck
{
    EngineInvalid,
    EngineBusy,
    EngineReady
};
enum EnginePhase
{
    EngineDormant,
    EngineSetup,
    EngineSettings,
    EngineTransport,
    EngineGraphFirst,
    EngineGraphSecond,
    EngineObserveFirst,
    EngineObserveLater,
    EngineExact,
    EngineRefused
};
enum EngineFailure
{
    EngineNoFailure,
    EngineBadOps,
    EngineWrongOwner,
    EngineDeadline,
    EngineBadEnvironment,
    EngineSetupFailed,
    EngineSettingsFailed,
    EngineStartFailed,
    EngineTransportFailed,
    EngineGraphFailed,
    EngineServerFailed,
    EngineBadFrame,
    EngineProgressUnqualified
};
// Busy abandons this capture; callers must discard every local pointer/witness.
// The next authenticated callback begins again, never resumes a partial pass.
inline EngineCheck ClassifyEngineGraphAdmission(EngineCheck observed, bool /*lookupStarted*/)
{
    if (observed == EngineReady)
        return EngineReady;
    if (observed == EngineBusy)
        return EngineBusy;
    return EngineInvalid;
}
// Consume only after strict initial/prelookup readiness, before the first lookup.
inline bool BeginEngineGraphCapture(unsigned used[2], unsigned pass, unsigned &attempt)
{
    attempt = 0u;
    if (!used || pass > 1u || used[pass] >= 8u)
        return false;
    attempt = ++used[pass];
    return true;
}
struct EngineSample
{
    bool running, exactMap, exactGametype, progressQualified;
    std::uint32_t serverProgress;
};
struct EngineStartOps
{
    void *user;
    bool (*owner)(void *);
    // Identity/code/import/hook checks apply in every phase; frontend applies
    // only before start. Busy never means an invalid identity can be retried.
    EngineCheck (*environment)(void *, bool started);
    // Busy is retryable only with issued=false: no command was appended.
    // Callback sets issued immediately before mutation and never clears it.
    EngineCheck (*setupOnce)(void *, bool &issued);
    EngineCheck (*settings)(void *);
    // Issued means the UI StartServer request, not the separate guarded client
    // activation in settings. Set before any cursor/issued/UI request mutation.
    // Busy is retryable only when that UI request remains unissued.
    EngineCheck (*startOnce)(void *, bool &issued);
    EngineCheck (*transportAndIdle)(void *);
    EngineCheck (*graphPass)(void *, unsigned pass);
    EngineCheck (*serverSample)(void *, EngineSample &);
};
struct EngineStartResult
{
    EnginePhase phase;
    EngineFailure failure;
    unsigned frames, setupCalls, startCalls, graphPasses, serverSamples;
    std::uint32_t lastFrame;
};
class NormalEngineStartPolicy
{
    EngineStartResult r_;
    std::uint32_t begin_, firstServerProgress_;
    bool began_;
    bool pauseSignedOut_;
    bool inEnvironment_, signedOutDeclared_, accountingBegan_, previousSignedOut_;
    std::uint32_t lastAccounting_, activeMillis_;
    unsigned activeFrames_;
    bool ActiveBudget(std::uint32_t now, bool signedOut)
    {
        if (!accountingBegan_)
            accountingBegan_ = true;
        else if (!previousSignedOut_)
        {
            const std::uint32_t elapsed = now - lastAccounting_;
            activeMillis_ = elapsed >= 60000u - activeMillis_ ? 60000u : activeMillis_ + elapsed;
        }
        lastAccounting_ = now;
        previousSignedOut_ = signedOut;
        if (!signedOut)
            ++activeFrames_;
        return activeMillis_ < 60000u && activeFrames_ <= 3600u;
    }
    bool valid(const EngineStartOps &o) const
    {
        return o.owner && o.environment && o.setupOnce && o.settings && o.startOnce && o.transportAndIdle &&
               o.graphPass && o.serverSample;
    }
    void refuse(EngineFailure f)
    {
        r_.phase = EngineRefused;
        r_.failure = f;
    }
    bool stillOwned(const EngineStartOps &o)
    {
        if (o.owner(o.user))
            return true;
        refuse(EngineWrongOwner);
        return false;
    }

  public:
    explicit NormalEngineStartPolicy(bool pauseSignedOut = false)
        : begin_(0), firstServerProgress_(0), began_(false), pauseSignedOut_(pauseSignedOut), inEnvironment_(false),
          signedOutDeclared_(false), accountingBegan_(false), previousSignedOut_(false), lastAccounting_(0),
          activeMillis_(0), activeFrames_(0)
    {
        EngineStartResult zero = {};
        r_ = zero;
        r_.phase = EngineDormant;
    }
    // Only the actual authenticated first-load SigninBusy branch calls this.
    // Calls outside this frame's environment or outside exact phase refuse.
    bool RecordSignedOutWait()
    {
        if (!pauseSignedOut_ || !inEnvironment_ || r_.phase != EngineSettings || r_.setupCalls != 1u ||
            r_.startCalls != 0u)
            return false;
        signedOutDeclared_ = true;
        return true;
    }
    const EngineStartResult &result() const
    {
        return r_;
    }
    bool arm()
    {
        if (r_.phase != EngineDormant)
            return false;
        r_.phase = EngineSetup;
        return true;
    }
    const EngineStartResult &frame(const EngineStartOps &o, std::uint32_t frameOrdinal, std::uint32_t monotonicMs)
    {
        if (r_.phase == EngineDormant || r_.phase == EngineExact || r_.phase == EngineRefused)
            return r_;
        if (!frameOrdinal)
        {
            refuse(EngineBadFrame);
            return r_;
        }
        if (!valid(o))
        {
            refuse(EngineBadOps);
            return r_;
        }
        if (!stillOwned(o))
            return r_;
        if (!began_)
        {
            begin_ = monotonicMs;
            began_ = true;
        }
        else if (frameOrdinal <= r_.lastFrame)
        {
            refuse(EngineBadFrame);
            return r_;
        }
        r_.lastFrame = frameOrdinal;
        ++r_.frames;
        if (!pauseSignedOut_ && (r_.frames > 3600u || static_cast<std::uint32_t>(monotonicMs - begin_) >= 60000u))
        {
            refuse(EngineDeadline);
            return r_;
        }
        signedOutDeclared_ = false;
        inEnvironment_ = pauseSignedOut_;
        const EngineCheck env = o.environment(o.user, r_.startCalls != 0u);
        inEnvironment_ = false;
        if (!stillOwned(o))
            return r_;
        if (pauseSignedOut_)
        {
            if (env != EngineReady && env != EngineBusy)
            {
                refuse(EngineBadEnvironment);
                return r_;
            }
            if (!ActiveBudget(monotonicMs, env == EngineBusy && signedOutDeclared_))
            {
                refuse(EngineDeadline);
                return r_;
            }
        }
        if (env == EngineBusy)
            return r_;
        if (env != EngineReady)
        {
            refuse(EngineBadEnvironment);
            return r_;
        }
        switch (r_.phase)
        {
        case EngineSetup:
        {
            bool issued = false;
            const EngineCheck setup = o.setupOnce(o.user, issued);
            if (issued)
                ++r_.setupCalls; // Count the sole append, including postappend failure.
            if (!stillOwned(o))
                break;
            if (setup == EngineBusy && !issued)
                break; // Proven premutation wait, next real frame.
            if (setup != EngineReady || !issued)
            {
                refuse(EngineSetupFailed);
                break;
            }
            r_.phase = EngineSettings;
            break;
        } // The settings cannot be observed in this same frame.
        case EngineSettings:
        {
            const EngineCheck ready = o.settings(o.user);
            if (!stillOwned(o))
                break;
            if (ready == EngineBusy)
                break;
            if (ready != EngineReady)
            {
                refuse(EngineSettingsFailed);
                break;
            }
            bool issued = false;
            const EngineCheck started = o.startOnce(o.user, issued);
            if (issued)
                ++r_.startCalls; // Count the sole UI mutation, including postcall failure.
            if (!stillOwned(o))
                break;
            if (started == EngineBusy && !issued)
                break; // Proven pre-UI-request wait only.
            if (started != EngineReady || !issued)
            {
                refuse(EngineStartFailed);
                break;
            }
            r_.phase = EngineTransport;
            break;
        }
        case EngineTransport:
        {
            const EngineCheck ready = o.transportAndIdle(o.user);
            if (!stillOwned(o))
                break;
            if (ready == EngineBusy)
                break;
            if (ready != EngineReady)
            {
                refuse(EngineTransportFailed);
                break;
            }
            r_.phase = EngineGraphFirst;
            break;
        }
        case EngineGraphFirst:
        case EngineGraphSecond:
        {
            // Recheck transport and strict reader-idle immediately before any lookup.
            const EngineCheck ready = o.transportAndIdle(o.user);
            if (!stillOwned(o))
                break;
            if (ready == EngineBusy)
                break;
            if (ready != EngineReady)
            {
                refuse(EngineTransportFailed);
                break;
            }
            const unsigned pass = r_.graphPasses;
            const EngineCheck graph = o.graphPass(o.user, pass);
            if (graph == EngineBusy)
            {
                if (!stillOwned(o))
                    break;
                break;
            }
            if (graph != EngineReady)
            {
                refuse(EngineGraphFailed);
                break;
            }
            if (!stillOwned(o))
                break;
            ++r_.graphPasses;
            r_.phase = pass == 0u ? EngineGraphSecond : EngineObserveFirst;
            break;
        }
        case EngineObserveFirst:
        case EngineObserveLater:
        {
            EngineSample sample = {};
            const EngineCheck sampled = o.serverSample(o.user, sample);
            if (sampled == EngineBusy)
            {
                if (!stillOwned(o))
                    break;
                break;
            }
            if (sampled != EngineReady)
            {
                refuse(EngineServerFailed);
                break;
            }
            if (!stillOwned(o))
                break;
            if (!sample.running || !sample.exactMap || !sample.exactGametype)
            {
                refuse(EngineServerFailed);
                break;
            }
            if (!sample.progressQualified)
            {
                refuse(EngineProgressUnqualified);
                break;
            }
            if (!r_.serverSamples)
            {
                firstServerProgress_ = sample.serverProgress;
                ++r_.serverSamples;
                r_.phase = EngineObserveLater;
            }
            else
            {
                const ServerClockAdvance advance =
                    ClassifyServerClockAdvance(firstServerProgress_, sample.serverProgress);
                if (advance == ServerClockInvalidAdvance)
                {
                    refuse(EngineServerFailed);
                    break;
                }
                if (advance == ServerClockForward)
                {
                    ++r_.serverSamples;
                    r_.phase = EngineExact;
                }
            }
            // Repeated UI callbacks with no qualified server advancement never pass.
            break;
        }
        default:
            refuse(EngineBadOps);
            break;
        }
        return r_;
    }
};
} // namespace iw5_normal_file
