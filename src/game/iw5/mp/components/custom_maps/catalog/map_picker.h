#pragma once
#include "../loader/loader_gate.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace iw5_custom_map_menu
{
using iw5_normal_file::ManifestEntry;
// Preserve the deployed policy ABI; SplitScreen is appended, not inserted.
enum Session
{
    PrivateMatch = 0,
    SystemLink = 1,
    UnsupportedSession = 2,
    SplitScreen = 3
};
inline bool SupportedSession(Session session)
{
    return session == PrivateMatch || session == SystemLink || session == SplitScreen;
}
enum ArtworkRole
{
    Thumbnail,
    Loadscreen
};
enum ArtworkKind
{
    MapArtwork,
    StockImagePlaceholder,
    GeneratedImagePlaceholder
};
// A retry is permitted only when the native adapter proves no store was attempted.
enum BindingOutcome
{
    BindingReady,
    BindingBusy,
    BindingInvalid
};
enum PublishOutcome
{
    PublishBusyBeforeMutation,
    PublishComplete,
    PublishAttemptFailed
};
enum Input
{
    GamepadAccept,
    MouseClick,
    Back,
    UnsupportedInput
};
enum Result
{
    Ready,
    UnsupportedProfile,
    InvalidCatalog,
    MissingThumbnail,
    MissingLoadscreen,
    MissingBoldFontBinding,
    MissingNativeMenuBinding,
    UnsupportedGametype,
    NoSelection,
    NativeBusy,
    PublicationFailed,
    PublicationAttemptConsumed
};
struct Artwork
{
    const char *material;
    const char *image;
    unsigned width, height, pixelBytes;
    ArtworkKind kind;
};
struct Entry
{
    const char *displayName;
    const ManifestEntry *prelude;
    const ManifestEntry *main;
    const char *const *gametypes;
    std::size_t gametypeCount;
    Artwork thumbnail, loadscreen;
};
// This value must come from an independently qualified native font lookup.
// No numeric font enum or text-shadow style is assumed to mean bold.
struct BoldFont
{
    unsigned fontEnum;
    const char *assetName;
    bool nativeMappingQualified;
};
struct TopButton
{
    const char *name;
    const char *text;
    const char *menuName;
    float color[4];
    BoldFont font;
    bool aboveStockFeeder, preserveStockIndices, gamepadFocusable, acceptsGamepad, acceptsMouse, backReturnsToStock;
};
// Trusted, nonthrowing callbacks. Platform bindings must recheck actual title,
// UI owner/registry and DB state; this portable policy grants no native lease.
struct Ops
{
    void *user;
    bool (*qualified)(void *);
    BindingOutcome (*artworkAvailable)(void *, const Entry &, ArtworkRole);
    BindingOutcome (*boldFont)(void *, BoldFont &);
    PublishOutcome (*publish)(void *, const TopButton &, const Entry &);
    bool (*open)(void *, const char *);
    bool (*closeToStock)(void *, const char *);
    bool (*fixedPairMatches)(void *, const ManifestEntry &, const ManifestEntry &);
    bool (*setSelectionAndUpdateParty)(void *, const char *, const char *);
};
inline bool Bounded(const char *p, std::size_t max)
{
    if (!p)
        return false;
    std::size_t n = 0;
    for (; n <= max && p[n]; ++n)
    {
    }
    return n && n <= max;
}
inline bool Zone(const char *s)
{
    if (!Bounded(s, 31))
        return false;
    for (; *s; ++s)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_'))
            return false;
    return true;
}
inline bool Art(const Artwork &a)
{
    return Bounded(a.material, 127) && Bounded(a.image, 127) && a.width && a.height && a.width <= 4096 &&
           a.height <= 4096 && a.pixelBytes && a.pixelBytes <= 64u * 1024u * 1024u && a.kind >= MapArtwork &&
           a.kind <= GeneratedImagePlaceholder;
}
inline bool Valid(const Entry &e)
{
    if (!Bounded(e.displayName, 63) || !e.main || !e.prelude || !Zone(e.main->name) || !Zone(e.prelude->name) ||
        !std::strcmp(e.main->name, e.prelude->name) || !iw5_normal_file::ValidManifest(e.main->file) ||
        !iw5_normal_file::ValidManifest(e.prelude->file) || !e.gametypes || !e.gametypeCount || e.gametypeCount > 16)
        return false;
    const std::size_t n = std::strlen(e.main->name);
    if (n + 5u > 31u || std::strncmp(e.prelude->name, e.main->name, n) || std::strcmp(e.prelude->name + n, "_load"))
        return false;
    for (std::size_t i = 0; i < e.gametypeCount; ++i)
    {
        if (!Zone(e.gametypes[i]) || std::strlen(e.gametypes[i]) > 15u)
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if (!std::strcmp(e.gametypes[i], e.gametypes[j]))
                return false;
    }
    return true;
}
inline bool Supports(const Entry &e, const char *gametype)
{
    if (!Bounded(gametype, 15))
        return false;
    for (std::size_t i = 0; i < e.gametypeCount; ++i)
        if (!std::strcmp(e.gametypes[i], gametype))
            return true;
    return false;
}
class Picker
{
    Picker(const Picker &);
    Picker &operator=(const Picker &);
    const Entry &e_;
    const Ops &o_;
    bool installed_, selected_, publicationAttempted_, publicationInProgress_;
    Session selectedSession_;
    char selectedGametype_[16];
    Result CheckCatalog()
    {
        if (!o_.qualified || !o_.qualified(o_.user))
            return NativeBusy;
        if (!Valid(e_))
            return InvalidCatalog;
        if (!Art(e_.thumbnail) || !o_.artworkAvailable)
            return MissingThumbnail;
        const BindingOutcome thumbnail = o_.artworkAvailable(o_.user, e_, Thumbnail);
        if (thumbnail == BindingBusy)
            return NativeBusy;
        if (thumbnail != BindingReady)
            return MissingThumbnail;
        if (!Art(e_.loadscreen))
            return MissingLoadscreen;
        const BindingOutcome loadscreen = o_.artworkAvailable(o_.user, e_, Loadscreen);
        if (loadscreen == BindingBusy)
            return NativeBusy;
        if (loadscreen != BindingReady)
            return MissingLoadscreen;
        return o_.qualified(o_.user) ? Ready : NativeBusy;
    }
    // A lobby-mode change must not resurrect a selection made in a previous mode.
    bool CheckSession(Session session)
    {
        if (!SupportedSession(session))
        {
            selected_ = false;
            return false;
        }
        if (selected_ && selectedSession_ != session)
            selected_ = false;
        return true;
    }
    Result Check(Session session)
    {
        if (!CheckSession(session))
            return UnsupportedProfile;
        return CheckCatalog();
    }

  public:
    bool Selected() const
    {
        return selected_;
    }
    bool Installed() const
    {
        return installed_;
    }
    // Keep exactly one resident instance for the controlled title lifetime.
    Picker(const Entry &e, const Ops &o)
        : e_(e), o_(o), installed_(false), selected_(false), publicationAttempted_(false),
          publicationInProgress_(false), selectedSession_(UnsupportedSession)
    {
        std::memset(selectedGametype_, 0, sizeof(selectedGametype_));
    }
    // First supported release is exactly ONE compiled, trusted PRELUDE/MAIN pair.
    // The UI cannot admit arbitrary paths, hashes, zones or extra entries.
    Result Install(Session session, std::size_t compiledEntryCount)
    {
        if (publicationAttempted_ || publicationInProgress_)
            return PublicationAttemptConsumed;
        if (compiledEntryCount != 1u)
            return InvalidCatalog;
        if (!CheckSession(session))
            return UnsupportedProfile;
        return InstallFrontend(compiledEntryCount);
    }
    // Publish from a real qualified frontend before any party/session exists.
    // This creates no map choice and performs no party or session mutation.
    Result InstallFrontend(std::size_t compiledEntryCount)
    {
        if (publicationAttempted_ || publicationInProgress_)
            return PublicationAttemptConsumed;
        if (compiledEntryCount != 1u)
            return InvalidCatalog;
        const Result check = CheckCatalog();
        if (check != Ready)
            return check;
        BoldFont font = {};
        if (!o_.boldFont)
            return MissingBoldFontBinding;
        const BindingOutcome binding = o_.boldFont(o_.user, font);
        if (binding == BindingBusy)
            return NativeBusy;
        if (binding != BindingReady || !font.nativeMappingQualified || !Bounded(font.assetName, 127) ||
            font.fontEnum != 4u || std::strcmp(font.assetName, "fonts/boldFont"))
            return MissingBoldFontBinding;
        if (!o_.publish || !o_.open || !o_.closeToStock || !o_.fixedPairMatches || !o_.setSelectionAndUpdateParty)
            return MissingNativeMenuBinding;
        const TopButton button = {"iw5_custom_maps_button",
                                  "Custom Maps",
                                  "iw5_custom_maps",
                                  {0.0f, 1.0f, 1.0f, 1.0f},
                                  font,
                                  true,
                                  true,
                                  true,
                                  true,
                                  true,
                                  true};
        if (!o_.qualified(o_.user))
            return NativeBusy;
        // Reentrant entry is refused while the trusted adapter is deciding. A busy
        // result certifies no native write was attempted; every other result consumes
        // this instance, including unknown values and post-publication identity loss.
        publicationInProgress_ = true;
        const PublishOutcome outcome = o_.publish(o_.user, button, e_);
        publicationInProgress_ = false;
        if (outcome == PublishBusyBeforeMutation)
            return NativeBusy;
        publicationAttempted_ = true;
        if (outcome != PublishComplete || !o_.qualified(o_.user))
            return PublicationFailed;
        installed_ = true;
        return Ready;
    }
    Result Open(Session session, Input input)
    {
        if (!installed_)
            return MissingNativeMenuBinding;
        if (input != GamepadAccept && input != MouseClick)
            return MissingNativeMenuBinding;
        const Result check = Check(session);
        if (check != Ready)
            return check;
        return o_.open(o_.user, "iw5_custom_maps") && o_.qualified(o_.user) ? Ready : NativeBusy;
    }
    Result Select(Session session, std::size_t index, const char *gametype)
    {
        selected_ = false;
        if (!installed_)
            return MissingNativeMenuBinding;
        if (index != 0u)
            return InvalidCatalog;
        const Result check = Check(session);
        if (check != Ready)
            return check;
        if (!Supports(e_, gametype))
            return UnsupportedGametype;
        if (!o_.fixedPairMatches(o_.user, *e_.prelude, *e_.main) || !o_.qualified(o_.user))
            return NativeBusy;
        // Selection updates lobby state only. No StartServer, map, exec map, store,
        // manual preload, marker setter, or automatic verifier is called here.
        if (!o_.setSelectionAndUpdateParty(o_.user, e_.main->name, gametype) || !o_.qualified(o_.user))
            return NativeBusy;
        std::memcpy(selectedGametype_, gametype, std::strlen(gametype) + 1u);
        selectedSession_ = session;
        selected_ = true;
        return Ready;
    }
    Result BeforeStart(Session session, const char *selectedZone, const char *currentGametype)
    {
        // 1476/1484: the accepted selection is intent keyed to the ZONE. Everything else the stock UI owns can
        // move under it, and refusing on those differences made Start silently do nothing until the map was
        // re-selected. Measured on 1474 while Start was dead: native map text still mp_codex_room01, recorded
        // gametype dm, current ui_gametype war, StartDiag lastResult 5 (rejected). The session identity also
        // reclassifies (Split Screen 2 to 3 after a match). So refresh the recorded session before Check() can
        // treat it as a mode change, accept the gametype the stock UI currently shows as long as the entry
        // supports it, and keep the zone comparison and the qualified pair as the real gates.
        if (selectedSession_ != session)
            selectedSession_ = session;
        const Result check = Check(session);
        if (check != Ready)
            return check;
        if (!selected_ || !Bounded(selectedZone, 31) || std::strcmp(selectedZone, e_.main->name))
            return NoSelection;
        // 1516: the map is mode-agnostic. Confirmed on retail: domination and Team Deathmatch both load and
        // play this zone, and the only reason Start ever refused was that backing out repaints ui_gametype
        // to the real lobby mode (dm to war to domination), which a fixed list cannot anticipate. Accept any
        // bounded gametype the stock UI presents; the guard still verifies ui and server agree before Start.
        if (!Supports(e_, currentGametype))
            return UnsupportedGametype;
        std::memcpy(selectedGametype_, currentGametype, 15u);
        selectedGametype_[15] = 0;
        return o_.fixedPairMatches(o_.user, *e_.prelude, *e_.main) && o_.qualified(o_.user) ? Ready : NativeBusy;
    }
    Result ReturnToStock(Session session)
    {
        if (!installed_)
            return MissingNativeMenuBinding;
        if (!CheckSession(session))
            return UnsupportedProfile;
        if (!o_.qualified(o_.user))
            return NativeBusy;
        return o_.closeToStock(o_.user, "iw5_custom_maps") && o_.qualified(o_.user) ? Ready : NativeBusy;
    }
};
} // namespace iw5_custom_map_menu
