#pragma once
#include <cstdint>
namespace iw5_custom_map_menu
{
// Page slots: one. The engine rebuilds the map-list menus after a match (observed on hardware), and a frontend
// menu reload (entering split screen or System Link) can bring them back too; the slot is then published again,
// but only when the rebuilt menus are stock and no old page reference is left (oldOwnedReferencesAbsent, checked
// against the old page's address range). A return from a game is no longer required (CX-141: a frontend reload
// with fresh menus left the page refused until MW3 was relaunched). Any other rebuild still refuses. A reload that
// keeps the patched menus and only drops the page from the registry is repaired by the publisher (Reregister).
enum
{
    UiLifetimeSlots = 1u
};
// Pure policy: no asset lookups, UI writes or inferred gameplay success.
// The caller must qualify current physical title/module and real UI-owner on
// each observation, and fully revalidate DB/providers/snapshot before Decide.
struct UiLifetimeIdentity
{
    std::uint32_t title, module, owner;
};
enum UiBothRouteLayout
{
    UiBothStock,
    UiBothManaged,
    UiMixedRoutes
};
struct UiLifetimeView
{
    bool qualified, activeGraphMatches, oldOwnedReferencesAbsent;
    UiBothRouteLayout layout;
};
enum UiLifetimeAction
{
    LifetimeBusy,
    LifetimeKeep,
    LifetimeReserve,
    LifetimeRefused
};
class NativeUiLifecycle
{
    enum
    {
        Capacity = UiLifetimeSlots,
        NoSlot = UiLifetimeSlots,
        GameConnection = 4u
    };
    UiLifetimeIdentity identity_;
    unsigned used_, active_, reserved_, reuses_;
    bool bound_, observed_, nonzero_, returned_, poisoned_, recycled_, inGame_;
    NativeUiLifecycle(const NativeUiLifecycle &);
    NativeUiLifecycle &operator=(const NativeUiLifecycle &);
    static bool Same(const UiLifetimeIdentity &a, const UiLifetimeIdentity &b)
    {
        return a.title == b.title && a.module == b.module && a.owner == b.owner;
    }

  public:
    NativeUiLifecycle()
        : identity_(), used_(0), active_(NoSlot), reserved_(NoSlot), reuses_(0), bound_(false), observed_(false),
          nonzero_(false), returned_(false), poisoned_(false), recycled_(false), inGame_(false)
    {
    }
    // physicalQualified deliberately excludes the frontend-only guard: connection
    // may be nonzero. It must still verify title/module/hooks and native owner.
    bool ObserveConnection(bool physicalQualified, const UiLifetimeIdentity &id, std::uint32_t connection)
    {
        if (poisoned_)
            return false;
        if (!physicalQualified)
        {
            // A sample that cannot be trusted says nothing about the connection. What was already seen of a match
            // (inGame_, returned_) is kept: such samples come exactly on the way into and out of a match, and
            // forgetting the match there left the return unrecorded and the page refused for the launch.
            observed_ = false;
            nonzero_ = false;
            return false;
        }
        if (!id.title || !id.module || !id.owner)
        {
            poisoned_ = true;
            return false;
        }
        if (!bound_)
        {
            identity_ = id;
            bound_ = true;
        }
        else if (!Same(identity_, id))
        {
            poisoned_ = true;
            return false;
        }
        // A return from a game is a return to 0 after a connection state of a real match (observed on hardware: 0 4 6 5 9 10 0). The idle frontend flaps 0 1 0 about every 73 s and is not a game.
        if (active_ != NoSlot && connection >= GameConnection)
            inGame_ = true;
        if (active_ != NoSlot && !connection && inGame_)
        {
            returned_ = true;
            inGame_ = false;
        }
        observed_ = true;
        nonzero_ = connection != 0;
        return true;
    }
    UiLifetimeAction Decide(const UiLifetimeView &v)
    {
        if (poisoned_)
            return LifetimeRefused;
        if (!bound_ || !observed_ || nonzero_ || !v.qualified)
            return LifetimeBusy;
        if (reserved_ != NoSlot)
            return LifetimeRefused;
        if (active_ != NoSlot && v.layout == UiBothManaged && v.activeGraphMatches)
        {
            returned_ = false;
            return LifetimeKeep;
        }
        // Current dual graph must prove both complete stock routes43/48 and absence of EVERY old
        // owned registry/menu/table/launcher pointer/name. The active graph matcher
        // retains its existing full provider checks; no byte masks are introduced.
        if (v.layout != UiBothStock || !v.oldOwnedReferencesAbsent)
        {
            poisoned_ = true;
            return LifetimeRefused;
        }
        recycled_ = false;
        if (used_ < Capacity)
            reserved_ = used_++;
        else
        {
            // All slots used: reuse the active one. Reached only with both routes stock, every old reference
            // absent (checked above).
            if (active_ == NoSlot)
            {
                poisoned_ = true;
                return LifetimeRefused;
            }
            reserved_ = active_;
            active_ = NoSlot;
            recycled_ = true;
            ++reuses_;
        }
        returned_ = false;
        return LifetimeReserve;
    }
    // Reservation is consumed before arena preparation. Failed/partial stores
    // poison the coordinator; neither the slot nor any published bytes are reset.
    bool Commit(unsigned slot, bool accepted)
    {
        if (poisoned_ || reserved_ == NoSlot || slot != reserved_)
        {
            poisoned_ = true;
            return false;
        }
        reserved_ = NoSlot;
        if (!accepted)
        {
            poisoned_ = true;
            return false;
        }
        active_ = slot;
        return true;
    }
    unsigned activeSlot() const
    {
        return active_;
    }
    unsigned reservedSlot() const
    {
        return reserved_;
    }
    unsigned usedSlots() const
    {
        return used_;
    }
    bool poisoned() const
    {
        return poisoned_;
    }
    // The last reservation reuses a slot that was published before (its page must be prepared afresh).
    bool reservedRecycled() const
    {
        return recycled_;
    }
    unsigned reuses() const
    {
        return reuses_;
    }
    // A fresh slot intentionally carries NO inferred map selection. Runtime must
    // require deliberate reselection; Keep preserves the SAME existing Picker.
};
} // namespace iw5_custom_map_menu
