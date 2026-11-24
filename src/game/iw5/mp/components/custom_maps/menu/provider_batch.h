#pragma once
#include "menu_publish.h"
#include "map_list_read.h"
#include <new>
namespace iw5_custom_map_menu
{
// Synchronous CPU-read segments only. Every engine lookup ends the segment,
// invokes the unchanged fully guarded lookup, then acquires fresh admission.
class NativeUiProviderBatch
{
    const UiPublishOps &original_;
    bool resolving_;
    NativeUiProviderBatch(const NativeUiProviderBatch &);
    NativeUiProviderBatch &operator=(const NativeUiProviderBatch &);
    struct State
    {
        const UiPublishOps &o;
        UiReadBatch batch;
        bool active;
        UiReadState failure;
        explicit State(const UiPublishOps &ops) : o(ops), batch(ops.ui), active(false), failure(UiReady)
        {
        }
        State(const State &);
        State &operator=(const State &);
        UiReadState Record(UiReadState s)
        {
            if (s != UiReady && s != UiPending)
                s = UiRefused;
            if (s == UiRefused || failure == UiReady)
                failure = s;
            return s;
        }
        UiReadState Begin()
        {
            if (active)
                return Record(UiRefused);
            UiReadState s = batch.Begin();
            active = s == UiReady;
            return Record(s);
        }
        UiReadState End()
        {
            if (!active)
                return Record(UiRefused);
            active = false;
            return Record(batch.End());
        }
        UiReadState Finish()
        {
            if (active)
                End();
            return failure;
        }
        static UiReadState Guard(void *u, unsigned client)
        {
            State &s = *static_cast<State *>(u);
            if (client || !s.active)
                return s.Record(UiRefused);
            return s.Record(s.batch.Lite());
        }
        static std::uint32_t Thread(void *u)
        {
            State &s = *static_cast<State *>(u);
            return s.o.ui.currentThread ? s.o.ui.currentThread(s.o.ui.user) : 0u;
        }
        static bool Read(void *u, std::uint32_t a, unsigned char *b, std::size_t n)
        {
            State &s = *static_cast<State *>(u);
            if (!s.active)
            {
                s.Record(UiRefused);
                return false;
            }
            return s.Record(s.batch.Read(a, b, n)) == UiReady;
        }
        static bool Lookup(void *u, unsigned type, const char *name, unsigned allow, std::uint32_t &out)
        {
            State &s = *static_cast<State *>(u);
            out = 0;
            if (!s.active || !s.o.lookup)
            {
                s.Record(UiRefused);
                return false;
            }
            if (s.End() != UiReady)
                return false;
            // No live CPU-read segment or shared lock crosses this pumping callback.
            std::uint32_t candidate = 0;
            const bool found = s.o.lookup(s.o.ui.user, type, name, allow, candidate);
            s.batch.~UiReadBatch();
            new (&s.batch) UiReadBatch(s.o.ui);
            if (s.Begin() != UiReady)
                return false;
            if (!found)
                return false;
            out = candidate;
            return true;
        }
    };
    struct Scope
    {
        bool &busy;
        explicit Scope(bool &b) : busy(b)
        {
            busy = true;
        }
        ~Scope()
        {
            busy = false;
        }

      private:
        Scope(const Scope &);
        Scope &operator=(const Scope &);
    };

  public:
    explicit NativeUiProviderBatch(const UiPublishOps &ops) : original_(ops), resolving_(false)
    {
    }
    UiReadState Resolve(const UiSnapshot &snapshot, UiProviders &out)
    {
        out = UiProviders();
        if (resolving_)
            return UiPending;
        Scope scope(resolving_);
        State s(original_);
        UiReadState r = s.Begin();
        if (r != UiReady)
            return r;
        UiPublishOps adapted = original_;
        adapted.ui.user = &s;
        adapted.ui.guard = State::Guard;
        adapted.ui.currentThread = State::Thread;
        adapted.ui.read = State::Read;
        adapted.lookup = State::Lookup;
        NativeUiPublisher resolver(adapted);
        UiProviders candidate = {};
        r = resolver.Resolve(snapshot, candidate);
        const UiReadState end = s.Finish();
        if (end == UiRefused || r == UiRefused)
            return UiRefused;
        if (end != UiReady || r != UiReady)
            return UiPending;
        out = candidate;
        return UiReady;
    }
};
} // namespace iw5_custom_map_menu
