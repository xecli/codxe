#pragma once
#include "category_artwork.h"
namespace iw5_custom_map_menu
{
struct FrontendLoadOps
{
    UiReadOps ui;
    UiReadState (*completion)(void *, ArtworkCompletion &);
    // Fresh selected-main-frame physical title/module/owner,client0,connection0,
    // frontend DB queues/event/readers/code and inactive registered stock menus.
    // MUST ALSO prove FrameBusy,admission/selection/sharedScopeOwner are NOT HELD.
    // No cached readiness lease; no native pumping inside this predicate.
    UiReadState (*admit)(void *);
    // Native adapter below; host controls may substitute an observer.
    void (*load)(void *, const char *, unsigned allocFlags, unsigned freeFlags, int syncMode);
};
class NativeFrontendLoad
{
    const FrontendLoadOps &o_;
    bool attempted_, failed_, running_;
    NativeFrontendLoad(const NativeFrontendLoad &);
    NativeFrontendLoad &operator=(const NativeFrontendLoad &);
    UiReadState Observation(ArtworkCompletion &c)
    {
        return o_.completion ? o_.completion(o_.ui.user, c) : UiRefused;
    }

  public:
    explicit NativeFrontendLoad(const FrontendLoadOps &o) : o_(o), attempted_(false), failed_(false), running_(false)
    {
    }
    bool Attempted() const
    {
        return attempted_;
    }
    bool Failed() const
    {
        return failed_;
    }
    UiReadState Poll()
    {
        if (running_)
            return UiPending;
        if (failed_)
            return UiRefused;
        if (!attempted_)
            return UiPending;
        ArtworkCompletion c = {};
        UiReadState s = Observation(c);
        if (s != UiReady)
            return s;
        s = ArtworkCompleted(c);
        if (s == UiRefused)
        {
            failed_ = true;
            return s;
        }
        if (s != UiReady)
            return s;
        return o_.admit ? o_.admit(o_.ui.user) : UiRefused;
    }
    UiReadState Run()
    {
        if (running_)
            return UiPending;
        if (failed_)
            return UiRefused;
        if (attempted_)
            return Poll();
        if (!o_.admit || !o_.load)
            return UiRefused;
        ArtworkCompletion c = {};
        UiReadState s = Observation(c);
        if (s != UiReady)
            return s;
        if (c.failed || c.attempted || c.active || c.completed || c.consumed || c.generation || c.observedHeaders ||
            c.ownedHeaders || c.initializedAuth || c.completedHeaders)
            return UiRefused;
        if (!c.authenticated || !c.bound)
            return UiPending;
        if ((s = o_.admit(o_.ui.user)) != UiReady)
            return s;
        // Source-qualified outer TU24 entry, distinct from Start-only prelude path.
        static const unsigned char entry[] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x36, 0x52, 0x05,
                                              0x94, 0x21, 0xff, 0x30, 0x39, 0x65, 0xff, 0xfd};
        UiReadBatch b(o_.ui);
        if ((s = b.Begin()) != UiReady)
            return s;
        unsigned char actual[16];
        if ((s = b.Read(0x821f30a8u, actual, 16)) != UiReady)
            return s;
        if (std::memcmp(actual, entry, 16))
            return UiRefused;
        if ((s = b.End()) != UiReady)
            return s;
        if ((s = o_.admit(o_.ui.user)) != UiReady)
            return s;
        attempted_ = true;
        running_ = true; // Module-owned one-shot latch, NOT a held native/admission lock.
        // No ACTIVE UiReadBatch or owner lock survives this call. Native mode1 may pump and
        // reenter; reentrant Run observes attempted and cannot invoke load twice.
        o_.load(o_.ui.user, "iw5_custom_maps_ui", 1u, 0u, 1);
        running_ = false;
        // Void return proves nothing. Only independent UIcompleted+Consumed counters
        // plus a fresh actual frontend DB admission can make Poll Ready.
        return Poll();
    }
};
#if defined(_XBOX)
inline void LoadNativeFrontend(void *, const char *name, unsigned alloc, unsigned freeFlags, int sync)
{
    struct Zone12
    {
        const char *name;
        std::uint32_t alloc, freeFlags;
    };
    typedef char ZoneLayout[(sizeof(Zone12) == 12u) ? 1 : -1];
    (void)sizeof(ZoneLayout);
    Zone12 z = {name, alloc, freeFlags};
    typedef void (*Load)(Zone12 *, unsigned, int);
    reinterpret_cast<Load>(0x821f30a8u)(&z, 1u, sync);
}
#endif
} // namespace iw5_custom_map_menu
