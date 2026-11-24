#pragma once
#include <cstdint>
#include "../loader/load_permission.h"
namespace iw5_normal_file
{
enum StartupPhase
{
    StartupWaiting,
    StartupPrepared,
    StartupActive,
    StartupRefused
};
struct StartupOps
{
    void *user;
    AdmissionResult (*preflight)(void *);
    AdmissionResult (*prepare)(void *);
    AdmissionResult (*arm)(void *);
    void (*start)(void *);
};
// Called only from serialized real owner frames. Preparation is one-shot;
// only a classified Busy arm can be attempted again. No waiting/native work
// is performed inside a private admission lock by this coordinator.
class Startup
{
  public:
    Startup() : phase_(StartupWaiting), begun_(false), firstTick_(0u), lastTick_(0u), frames_(0u), last_()
    {
    }
    StartupPhase phase() const
    {
        return phase_;
    }
    bool begun() const
    {
        return begun_;
    }
    unsigned frames() const
    {
        return frames_;
    }
    const AdmissionResult &last() const
    {
        return last_;
    }
    const AdmissionResult &frame(const StartupOps &ops, std::uint32_t now)
    {
        if (phase_ == StartupActive || phase_ == StartupRefused)
            return last_;
        if (!begun_)
        {
            begun_ = true;
            firstTick_ = now;
            lastTick_ = now;
        }
        const std::uint32_t sinceLast = now - lastTick_;
        lastTick_ = now;
        if (now - firstTick_ >= 30000u)
            return refuse(AdmissionDeadline);
        if (frames_ >= 4096u)
            return refuse(AdmissionFrameLimit);
        ++frames_;
        if (!ops.preflight || !ops.prepare || !ops.arm || !ops.start)
            return refuse(AdmissionCallbacks);
        last_ = ops.preflight(ops.user);
        // Waiting for the main menu is not a failure and has no time limit: such a frame is taken back out of
        // the deadline and the frame count. Every other wait keeps both.
        if (last_.state == AdmissionBusy && last_.reason == AdmissionFrontend)
        {
            firstTick_ += sinceLast;
            --frames_;
            return last_;
        }
        if (!accept(false))
            return last_;
        if (phase_ == StartupWaiting)
        {
            last_ = ops.prepare(ops.user);
            // Preparation includes one-use physical initialization and command storage;
            // it cannot be retried, even if a faulty callback labels failure Busy.
            if (!accept(true))
                return last_;
            phase_ = StartupPrepared;
        }
        last_ = ops.arm(ops.user);
        if (last_.state == AdmissionBusy && last_.reason != AdmissionLockBusy && last_.reason != AdmissionCallsBusy)
            return refuse(AdmissionInvalidResult);
        if (!accept(false))
            return last_;
        phase_ = StartupActive; // publish before start so reentry cannot start twice
        ops.start(ops.user);
        return last_;
    }

  private:
    const AdmissionResult &refuse(unsigned reason)
    {
        last_ = AdmissionResult(AdmissionRefused, reason, last_.reason);
        phase_ = StartupRefused;
        return last_;
    }
    bool accept(bool oneUse)
    {
        if (last_.state == AdmissionReady)
            return true;
        if (last_.state == AdmissionBusy && !oneUse)
            return false;
        if (last_.state != AdmissionRefused)
            last_ = AdmissionResult(AdmissionRefused, AdmissionInvalidResult, last_.reason);
        phase_ = StartupRefused;
        return false;
    }
    StartupPhase phase_;
    bool begun_;
    std::uint32_t firstTick_, lastTick_;
    unsigned frames_;
    AdmissionResult last_;
    Startup(const Startup &);
    Startup &operator=(const Startup &);
};
} // namespace iw5_normal_file
