#pragma once
#include "map_picker.h"
namespace iw5_custom_map_menu
{
// Source-only adapter for the qualified void(int localClient) queued callback.
// read() copies bounded TARGET32BE dvar strings and their actual pointer fields;
// it never returns a borrowed native string. All callbacks are synchronous.
struct StartString
{
    std::uint32_t object, name, value;
    char text[64];
};
struct StartSnapshot
{
    StartString map, uiGametype, serverGametype;
    Session session;
};
struct StartOps
{
    void *user;
    bool (*identity)(void *); // exact title/module/installed-hook identity
    bool (*read)(void *, bool includeGametype, StartSnapshot &);
    bool (*customOwnerReady)(void *, int);             // current owner/client0/frontend/strict DB
    void (*load)(void *, int, const char *, int, int); // qualified 822C4EF0; no getter
};
enum StartResult
{
    StartStock,
    StartCustom,
    StartEmpty,
    StartInvalid,
    StartChanged,
    StartRejected,
    StartReentrant
};
inline bool StartTerminated(const StartString &s)
{
    return std::memchr(s.text, 0, sizeof(s.text)) != 0;
}
inline bool SameStartString(const StartString &a, const StartString &b)
{
    return a.object == b.object && a.name == b.name && a.value == b.value && !std::strcmp(a.text, b.text);
}
extern "C" volatile unsigned LoaderStartDiag[8];
// 1467: record why a Start attempt refuses. [0] calls, [1] last result, [2] localClient,
// [3] entry.main present, [4] last non-zero result, [5..7] reserved.
class StartGuard
{
    bool active_;
    StartGuard(const StartGuard &);
    StartGuard &operator=(const StartGuard &);
    struct Active
    {
      private:
        Active(const Active &);
        Active &operator=(const Active &);

      public:
        bool &value;
        explicit Active(bool &x) : value(x)
        {
            value = true;
        }
        ~Active()
        {
            value = false;
        }
    };

  public:
    StartGuard() : active_(false)
    {
    }
    StartResult Run(int localClient, Picker &picker, const Entry &entry, const StartOps &o)
    {
        const StartResult runResult = RunBody(localClient, picker, entry, o);
        ++LoaderStartDiag[0];
        LoaderStartDiag[1] = static_cast<unsigned>(runResult);
        LoaderStartDiag[2] = static_cast<unsigned>(localClient);
        LoaderStartDiag[3] = entry.main ? 1u : 0u;
        if (runResult != 0u)
            LoaderStartDiag[4] = static_cast<unsigned>(runResult);
        return runResult;
    }
    StartResult RunBody(int localClient, Picker &picker, const Entry &entry, const StartOps &o)
    {
        if (active_)
            return StartReentrant;
        Active active(active_);
        if (!o.identity || !o.read || !o.load || !o.identity(o.user) || !entry.main || !Zone(entry.main->name))
            return StartInvalid;
        StartSnapshot first = {};
        if (!o.read(o.user, false, first) || !StartTerminated(first.map) || !o.identity(o.user))
            return StartInvalid;
        if (!first.map.text[0])
            return StartEmpty;
        const bool custom = !std::strcmp(first.map.text, entry.main->name);
        if (custom)
        {
            // 1484: record which Start condition refused. [5] BeforeStart result, [6] ui/server gametype agree,
            // [7] custom owner ready. Measured on 1474: [5] unset because the guard rejected earlier.
            if (localClient != 0 || !o.customOwnerReady || !o.customOwnerReady(o.user, localClient))
            {
                LoaderStartDiag[7] = 0u;
                return StartRejected;
            }
            LoaderStartDiag[7] = 1u;
            StartSnapshot full = {};
            if (!o.read(o.user, true, full) || !StartTerminated(full.map) || !StartTerminated(full.uiGametype) ||
                !StartTerminated(full.serverGametype))
                return StartInvalid;
            if (!SameStartString(first.map, full.map))
                return StartChanged;
            if (!Bounded(full.uiGametype.text, 15) || !Bounded(full.serverGametype.text, 15) ||
                std::strcmp(full.uiGametype.text, full.serverGametype.text))
            {
                LoaderStartDiag[6] = 0u;
                return StartRejected;
            }
            LoaderStartDiag[6] = 1u;
            const Result beforeStart = picker.BeforeStart(full.session, full.map.text, full.uiGametype.text);
            LoaderStartDiag[5] = static_cast<unsigned>(beforeStart);
            if (beforeStart != Ready)
                return StartRejected;
            StartSnapshot last = {};
            if (!o.read(o.user, true, last) || !StartTerminated(last.map) || !StartTerminated(last.uiGametype) ||
                !StartTerminated(last.serverGametype))
                return StartInvalid;
            if (last.session != full.session || !SameStartString(full.map, last.map) ||
                !SameStartString(full.uiGametype, last.uiGametype) ||
                !SameStartString(full.serverGametype, last.serverGametype))
                return StartChanged;
            if (!o.identity(o.user) || !o.customOwnerReady(o.user, localClient))
                return StartRejected;
        }
        else
        {
            StartSnapshot last = {};
            if (!o.read(o.user, false, last) || !StartTerminated(last.map))
                return StartInvalid;
            if (!SameStartString(first.map, last.map))
                return StartChanged;
            if (!o.identity(o.user))
                return StartInvalid;
        }
        // Exact original body after its single getter: nonempty map -> this call.
        // Use the private first copy, never a second getter or the original trampoline.
        o.load(o.user, localClient, first.map.text, 0, 0);
        return custom ? StartCustom : StartStock;
    }
};
} // namespace iw5_custom_map_menu
