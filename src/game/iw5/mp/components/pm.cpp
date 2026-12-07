#include "pch.h"
#include "common/log.h"
#include "pm.h"

#include <cmath>
#include <cstdarg>

namespace iw5
{
namespace mp
{
namespace
{
dvar_t *bg_rocketJump = nullptr;
dvar_t *bg_rocketJumpScale = nullptr;

Detour Weapon_RocketLauncher_Fire_Detour;

gentity_s *Weapon_RocketLauncher_Fire_Hook(gentity_s *ent, const Weapon *weapon, double spread, weaponParms *wp,
                                           weaponParms *gunVel, missileFireParms *fireParms,
                                           missileFireParms *magicBullet, bool a8)
{
    auto *result = Weapon_RocketLauncher_Fire_Detour.GetOriginal<Weapon_RocketLauncher_Fire_t>()(
        ent, weapon, spread, wp, gunVel, fireParms, magicBullet, a8);

    // Reimplement COD4 logic for RPG knockback
    // Apply at the end which matches the original game behavior
    if (ent->client && bg_rocketJump && bg_rocketJumpScale && bg_rocketJump->current.enabled)
    {
        const auto scale = bg_rocketJumpScale->current.value;
        ent->client->ps.velocity[0] += (0.0f - wp->forward[0]) * scale;
        ent->client->ps.velocity[1] += (0.0f - wp->forward[1]) * scale;
        ent->client->ps.velocity[2] += (0.0f - wp->forward[2]) * scale;
    }

    return result;
}

// Bounces (sv_enableBounces) and all-angle bounces (sv_allAnglesBounces), the dvar names of the PC trickshot servers.
//
// TU24 PM_StepSlideMove (0x820EB128), after the step-down trace hit something that is not walkable:
//   820EB470  cmpwi cr6, r23, 0       the move had bumped into something
//   820EB474  bne   cr6, 0x820EB424   then give up: origin and velocity back to the pre-step values
//   820EB478  ...                     normal[2] < 0.3: give up as well
//   820EB50C  ...                     else PM_ProjectVelocity(ps->velocity, trace.normal, ps->velocity)
// The two words at 0x820EB470 are the patch that removed bounces; without them the velocity is projected along the
// slope again, the bounce of the original game (https://xoxor4d.github.io/research/mw2-bounce/). Both words are
// checked before they are written and written back when the dvar goes off. Writing them one at a time is safe: with
// the cmpwi gone and the bne still there, cr6 holds the walkable test just before, which made the code fall through.
//
// TU24 PM_ProjectVelocity (0x820E2420) leaves the velocity alone when it is falling onto a slope that would not slow
// it (lengthScale >= 1, newZ >= 0, velIn[2] <= 0: the blelr at 0x820E24A8). All-angle bounces project in that case
// too, as IW4x's bg_bouncesAllAngles does. The routine is also called by the walk and jump code, so the change is
// made for the bounce call only (return address 0x820EB51C) and only while bounces are on.
// Neither is ever on in a public Xbox LIVE match (PlayerMovementFrame).
struct CodeWord
{
    uint32_t address;
    uint32_t words[1];
};
const CodeWord BOUNCE_WORDS[] = {
    {0x820EB470, {0x2F170000}}, // cmpwi cr6, r23, 0
    {0x820EB474, {0x409AFFB0}}, // bne cr6, 0x820EB424
};
const uint32_t NOP = 0x60000000;

const uint32_t PROJECT_VELOCITY_ADDRESS = 0x820E2420;
// lfs f0, 8(r4); lis r11, 0x8200; lfs f13, 4(r3); fabs f11, f0 (the four words the detour replaces), and the
// bl PM_ProjectVelocity of the bounce at 0x820EB518 whose return address the hook looks for.
const uint32_t PROJECT_VELOCITY_PROLOGUE[] = {0xC0040008, 0x3D608200, 0xC1A30004, 0xFD600210};
const CodeWord PROJECT_VELOCITY_CALL[] = {
    {0x820EB518, {0x4BFF6F09}}, // bl 0x820E2420 (PM_StepSlideMove, the bounce)
};
const uint32_t BOUNCE_RETURN = 0x820EB51C;

typedef void (*PM_ProjectVelocity_t)(const float *velIn, const float *normal, float *velOut);

dvar_t *sv_enableBounces = nullptr;
dvar_t *sv_allAnglesBounces = nullptr;
const dvar_t *g_onlinegame = nullptr;
const dvar_t *g_privatematch = nullptr;

bool g_bouncesUsable = false;    // the two words are the TU24 ones (checked once at start)
bool g_allAnglesUsable = false;  // PM_ProjectVelocity and its bounce call are the TU24 ones, the detour is in
bool g_bouncesOn = false;        // the two words are NOPs now
volatile LONG g_allAnglesOn = 0; // read by the hook on any thread
bool g_stateLogged = false;
bool g_refusedLogged = false;
unsigned g_lines = 0;

Detour PM_ProjectVelocity_Detour;

void Log(const char *format, ...)
{
    if (g_lines >= 48)
        return;
    ++g_lines;
    char text[320];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][Bounces] %s\n", text);
}

bool WordsMatch(const CodeWord *rows, unsigned count, uint32_t alternative)
{
    for (unsigned i = 0; i < count; ++i)
    {
        const uint32_t *code = reinterpret_cast<const uint32_t *>(rows[i].address);
        if (!MmIsAddressValid(const_cast<uint32_t *>(code)))
            return false;
        if (*code != rows[i].words[0] && (alternative == 0 || *code != alternative))
        {
            Log("code check failed at %08X: %08X, expected %08X; left alone", rows[i].address, *code,
                rows[i].words[0]);
            return false;
        }
    }
    return true;
}

void WriteWord(uint32_t address, uint32_t word)
{
    *reinterpret_cast<volatile uint32_t *>(address) = word;
    KeFlushCacheRange(reinterpret_cast<void *>(address), sizeof(word));
}

void SetBounceWords(bool on)
{
    // Checked again before every write: another patch may have changed them since the start.
    if (!WordsMatch(BOUNCE_WORDS, ARRAYSIZE(BOUNCE_WORDS), NOP))
    {
        if (!g_refusedLogged)
            Log("bounce words changed by something else: bounces stay as they are");
        g_refusedLogged = true;
        g_bouncesUsable = false;
        return;
    }
    for (unsigned i = 0; i < ARRAYSIZE(BOUNCE_WORDS); ++i)
        WriteWord(BOUNCE_WORDS[i].address, on ? NOP : BOUNCE_WORDS[i].words[0]);
    g_bouncesOn = on;
}

// PM_ProjectVelocity without the "falling onto a slope that would not slow it" exception. velIn and velOut are the
// same vector at the bounce call: everything is read before anything is written.
void ProjectVelocityAllAngles(const float *velIn, const float *normal, float *velOut)
{
    const float x = velIn[0], y = velIn[1], z = velIn[2];
    const float lengthSquared2D = x * x + y * y;
    if (fabsf(normal[2]) < 0.001f || lengthSquared2D == 0.0f)
    {
        velOut[0] = x;
        velOut[1] = y;
        velOut[2] = z;
        return;
    }
    const float newZ = -(x * normal[0] + y * normal[1]) / normal[2];
    const float lengthScale = sqrtf((z * z + lengthSquared2D) / (newZ * newZ + lengthSquared2D));
    velOut[0] = x * lengthScale;
    velOut[1] = y * lengthScale;
    velOut[2] = newZ * lengthScale;
}

void PM_ProjectVelocity_Hook(const float *velIn, const float *normal, float *velOut)
{
    if (g_allAnglesOn && reinterpret_cast<uint32_t>(_ReturnAddress()) == BOUNCE_RETURN)
    {
        ProjectVelocityAllAngles(velIn, normal, velOut);
        return;
    }
    PM_ProjectVelocity_Detour.GetOriginal<PM_ProjectVelocity_t>()(velIn, normal, velOut);
}

bool DvarOn(const dvar_t *dvar)
{
    if (!dvar)
        return false;
    if (dvar->type == 0)
        return dvar->current.enabled;
    if (dvar->type == 5)
        return dvar->current.integer != 0;
    return false;
}

bool installed = false;
} // namespace

void PlayerMovementFrame()
{
    if (!installed || !sv_enableBounces || !g_bouncesUsable)
        return;
    g_onlinegame = g_onlinegame ? g_onlinegame : Dvar_FindMalleableVar("onlinegame");
    g_privatematch = g_privatematch ? g_privatematch : Dvar_FindMalleableVar("xblive_privatematch");
    // Public Xbox LIVE matchmaking: never. Private Match, System Link and split screen are allowed. The game's mode
    // dvars read as the custom map menu reads them (PickerClassifySession): onlinegame with xblive_privatematch is a
    // Private Match, onlinegame without it is public matchmaking.
    const bool publicMatch = DvarOn(g_onlinegame) && !DvarOn(g_privatematch);
    const bool wantBounces = !publicMatch && DvarOn(sv_enableBounces);
    const bool wantAllAngles = wantBounces && g_allAnglesUsable && DvarOn(sv_allAnglesBounces);

    if (g_stateLogged && wantBounces == g_bouncesOn && wantAllAngles == (g_allAnglesOn != 0))
        return;
    if (wantBounces != g_bouncesOn)
        SetBounceWords(wantBounces);
    InterlockedExchange(&g_allAnglesOn, wantAllAngles && g_bouncesOn ? 1 : 0);
    if (!g_bouncesUsable)
        return;
    if (g_bouncesOn)
        Log("bounces on%s", g_allAnglesOn ? ", all angles" : "");
    else if (publicMatch && (DvarOn(sv_enableBounces) || DvarOn(sv_allAnglesBounces)))
        Log("bounces off: public Xbox LIVE match (onlinegame without xblive_privatematch); the dvars are ignored there");
    else if (g_stateLogged)
        Log("bounces off, the game's own code is back");
    g_stateLogged = true;
}

void PlayerMovement::OnDvarInit()
{
    bg_rocketJump = Dvar_RegisterBool("bg_rocketJump", false, DVAR_FLAG_SERVERINFO, "Enable CoD4 rocket jumps");

    bg_rocketJumpScale = Dvar_RegisterFloat("bg_rocketJumpScale", 64.0f, 1.0f, FLT_MAX, DVAR_FLAG_SERVERINFO,
                                            "The scale applied to the pushback force of a rocket");

    // Sent to every client like the game's own jump_* dvars (flag 0x8), so each console's pmove prediction patches
    // its own code the same way the host's does. Bool dvars: "2" (double bounces on the PC servers) turns them on as
    // single bounces.
    sv_enableBounces = Dvar_RegisterBool("sv_enableBounces", false, DVAR_FLAG_REPLICATED,
                                         "Bounces off slopes (never in public Xbox LIVE matches)");
    sv_allAnglesBounces = Dvar_RegisterBool("sv_allAnglesBounces", false, DVAR_FLAG_REPLICATED,
                                            "Bounces at every angle while sv_enableBounces is on");
}

PlayerMovement::PlayerMovement()
{
    Weapon_RocketLauncher_Fire_Detour = Detour(Weapon_RocketLauncher_Fire, Weapon_RocketLauncher_Fire_Hook);
    Weapon_RocketLauncher_Fire_Detour.Install();

    g_bouncesUsable = WordsMatch(BOUNCE_WORDS, ARRAYSIZE(BOUNCE_WORDS), 0);
    const uint32_t *prologue = reinterpret_cast<const uint32_t *>(PROJECT_VELOCITY_ADDRESS);
    if (g_bouncesUsable && MmIsAddressValid(const_cast<uint32_t *>(prologue)) &&
        std::memcmp(prologue, PROJECT_VELOCITY_PROLOGUE, sizeof(PROJECT_VELOCITY_PROLOGUE)) == 0 &&
        WordsMatch(PROJECT_VELOCITY_CALL, ARRAYSIZE(PROJECT_VELOCITY_CALL), 0))
    {
        // Installed before any match runs pmove; it calls the game's routine unchanged unless all-angle bounces are
        // on outside a public Xbox LIVE match and the caller is the bounce.
        PM_ProjectVelocity_Detour =
            Detour(reinterpret_cast<void *>(PROJECT_VELOCITY_ADDRESS), PM_ProjectVelocity_Hook);
        PM_ProjectVelocity_Detour.Install();
        g_allAnglesUsable = true;
    }
    else if (g_bouncesUsable)
        Log("PM_ProjectVelocity is not the TU24 one: sv_allAnglesBounces does nothing");
    if (!g_bouncesUsable)
        Log("not the TU24 PM_StepSlideMove: sv_enableBounces and sv_allAnglesBounces do nothing");
    installed = true;
}

PlayerMovement::~PlayerMovement()
{
    installed = false;
    InterlockedExchange(&g_allAnglesOn, 0);
    if (g_bouncesOn)
        SetBounceWords(false);
    if (g_allAnglesUsable)
        PM_ProjectVelocity_Detour.Remove();
    g_allAnglesUsable = false;
    g_stateLogged = false;
    Weapon_RocketLauncher_Fire_Detour.Remove();
}
} // namespace mp
} // namespace iw5
