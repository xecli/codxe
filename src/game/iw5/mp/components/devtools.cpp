#include "pch.h"
#include "common/log.h"
#include "devtools.h"
#include "offline_unlock.h"
#include "pm.h"
#include "killfeed.h"

namespace iw5
{
namespace mp
{
namespace
{
// ---------------------------------------------------------------------------------------------------------------
// Command mailbox
//
// The PC finds the block by its first word (bytes 43 58 4D 42) inside codxe.xex's image, or by the address logged at
// start, writes the command text, then sets 'ready' to 1 last. The per-frame hook (main thread) queues the text with
// Cbuf_AddText, then bumps 'seq' and clears 'ready'. Nothing else touches the block.
// ---------------------------------------------------------------------------------------------------------------
const uint32_t MAILBOX_MAGIC = 0x43584D42;
const unsigned int MAILBOX_TEXT_SIZE = 1012;

struct CommandMailbox
{
    uint32_t magic;
    volatile uint32_t seq;
    volatile uint32_t ready;
    char text[MAILBOX_TEXT_SIZE];
};

static_assert(sizeof(CommandMailbox) == 1024, "CommandMailbox size mismatch");
static_assert(offsetof(CommandMailbox, seq) == 4 && offsetof(CommandMailbox, ready) == 8 &&
                  offsetof(CommandMailbox, text) == 12,
              "CommandMailbox layout mismatch");

__declspec(align(128)) CommandMailbox g_mailbox = {MAILBOX_MAGIC, 0, 0, {0}};

// Text plus the terminating newline and NUL.
char g_mailbox_command[MAILBOX_TEXT_SIZE + 2];

void PollMailbox()
{
    if (g_mailbox.ready != 1)
        return;

    // The text was written before 'ready'; do not read it ahead of the flag.
    __lwsync();

    unsigned int length = 0;
    while (length < MAILBOX_TEXT_SIZE - 1 && g_mailbox.text[length] != '\0')
    {
        g_mailbox_command[length] = g_mailbox.text[length];
        ++length;
    }

    if (length > 0)
    {
        if (g_mailbox_command[length - 1] != '\n')
            g_mailbox_command[length++] = '\n';
        g_mailbox_command[length] = '\0';

        // One call with the newline appended: the same as adding the text and then "\n", under one lock.
        Cbuf_AddText(0, g_mailbox_command);
        codxe_log::Print("[codxe][IW5][DevTools] mailbox command %u queued (%u bytes)\n", g_mailbox.seq + 1, length);
    }

    g_mailbox.seq = g_mailbox.seq + 1;
    __lwsync();
    g_mailbox.ready = 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Frame-time overlay (cx_drawfps)
// ---------------------------------------------------------------------------------------------------------------
dvar_t *cx_drawfps = nullptr;
dvar_t *cx_drawfps_scripts = nullptr;
dvar_t *cx_asset_pools_scale = nullptr;
const float ASSET_POOL_SCALE = 1.5f;
bool g_dvar_lookup_done = false;

// SCR_DrawScreenField draws nothing but a cleared screen while this word is 0 (UI not started).
const volatile int *const cls_uiStarted = reinterpret_cast<const volatile int *>(0x82676D14);

// TU24 layouts (same as IW4): Font_s and Glyph. Printable ASCII glyphs are stored in order from ' '.
struct GlyphView
{
    unsigned short letter;
    char x0;
    char y0;
    unsigned char dx;
    unsigned char pixelWidth;
    unsigned char pixelHeight;
    float s0;
    float t0;
    float s1;
    float t1;
};

struct FontView
{
    const char *fontName;
    int pixelHeight;
    int glyphCount;
    void *material;
    void *glowMaterial;
    GlyphView *glyphs;
};

static_assert(sizeof(GlyphView) == 24, "GlyphView size mismatch");
static_assert(sizeof(FontView) == 24, "FontView size mismatch");

// UI_DrawText's arguments.
const int HORIZONTAL_ALIGN_RIGHT = 3;
const int VERTICAL_ALIGN_TOP = 1;
const int ITEM_TEXTSTYLE_SHADOWED = 3;
const float OVERLAY_SCALE = 0.25f;
// R_NormalizedTextScale: scale * 48 / font->pixelHeight.
const float NORMALIZED_TEXT_HEIGHT = 48.0f;
const float HITCH_MS = 33.0f;
// Frame-time histogram: frames longer than these (a 60 Hz frame is 16.7 ms).
const unsigned BUCKETS = 3;
const float BUCKET_MS[BUCKETS] = {17.5f, 20.0f, 25.0f};
const unsigned TEN_SECONDS = 10;

LONGLONG g_frequency = 0;
bool g_running = false;
LONGLONG g_last_tick = 0;
LONGLONG g_window_start = 0;
LONGLONG g_window_worst = 0;
unsigned int g_window_frames = 0;
unsigned int g_window_hitches = 0;
LONGLONG g_hitch_ticks = 0;
LONGLONG g_bucket_ticks[BUCKETS] = {};
unsigned g_window_over[BUCKETS] = {};
// Ten one-second windows: frames, frames over each bucket, worst frame.
unsigned g_ten_windows = 0;
unsigned g_ten_frames = 0;
unsigned g_ten_over[BUCKETS] = {};
LONGLONG g_ten_worst = 0;
char g_overlay_line[96] = "FPS --";
// Frame times and the main thread's waits for the server, under the first line.
char g_client_line[112] = "";
// Swaps, main thread work and wait (ClientSplitSecond), under that.
char g_split_line[128] = "";
// Server lines (ServerStatsFrame), drawn under those while a server runs here.
const unsigned SERVER_LINES = 4;
char g_server_line[SERVER_LINES][SERVER_LINE_SIZE] = {"", "", "", ""};
unsigned g_server_lines = 0;
// Longest periodic custom-maps pass in the window (DevToolsNotePass), in ms.
unsigned int g_window_pass_ms = 0;

// CodXe's switches (CodxeSwitchOn): on by default, off only for diagnosis.
struct SwitchInfo
{
    const char *name;
    bool value;
    const char *description;
};
const SwitchInfo SWITCHES[SWITCH_COUNT] = {
    {"cx_bot_free_slots", true,
     "Free a kicked test client's slot after sv_zombietime, as for a player (0: keep refreshing its packet time)"},
    {"cx_bot_nosnap", true,
     "Build and send no snapshots for test clients (bots): nothing reads them (0: build and send them as stock)"},
    {"cx_host_smooth", true,
     "While this console hosts: sv_local_client_snapshot_msec 50, cl_timeBufferSize 8, cl_minErrorTime 1000, "
     "cl_penaltyTimeBookend 0, each only while it has its default value (0: put back the defaults)"},
    {"cx_hook_waitserver", true,
     "Hook SV_WaitServer for the overlay's main thread wait numbers (applied when no match runs here)"},
    {"cx_hook_botthinks", true,
     "Hook SV_UpdateBots for the overlay's bot think numbers (applied when no match runs here)"},
    {"cx_hook_send", true,
     "Hook the server's send phase for the overlay's send numbers and cx_bot_nosnap (applied when no match runs "
     "here)"},
    {"cx_hook_clientframe", true,
     "Hook the frame wait and Com_EventLoop for the overlay's client frame split: swaps, main thread work and wait "
     "(0: no hooks; the swap numbers still show)"},
    {"cx_server_core", true,
     "While this console hosts: r_smp_worker_thread2 0, so the server thread (hardware thread 5) has core 2 to "
     "itself; only while it has its default value (0: put it back)"},
    {"cx_frame_nodelay", true,
     "Let the main thread start a frame as soon as the render thread has room for it, without the game's delay that "
     "times it to the render thread's last wait for the swap (0: the game's delay)"},
    {"cx_quiet_debuglink", true,
     "Write the periodic numbers (ten-second lines, long frames, script profile) to codxe.log only: printing them on "
     "the debug link held the render thread 60-90 ms while a debugger listened (0: debug link too)"},
    {"cx_asset_pools", true,
     "Larger asset pools (scriptfile, rawfile, stringtable, localize, fx, techset) by cx_asset_pools_scale, taken "
     "from the title's memory at the first menu frame of a launch; material, image, xmodel and pixelshader keep their "
     "size (0: every pool keeps its stock size; read once per launch)"},
    {"cx_preview_unload", true,
     "Load the custom-map preview zones with the frontend zones (class 2, like ui_mp): every map load frees them and "
     "they are loaded again in the frontend, so a match never carries their materials and memory (0: kept for the "
     "whole launch; read at the first frontend load of a launch)"},
    {"cx_material_planner", true,
     "Record each map's material use when it has loaded (codxe:\\state\\materials.txt) and refuse a start whose map and "
     "CodXe zones would need more than the material pool (4704) or the sorted materials (4095), with a message, "
     "instead of the game's error; a map not seen yet starts (0: no record, no refusal)"},
};
dvar_t *volatile g_switches[SWITCH_COUNT] = {};

bool DrawFpsEnabled()
{
    if (cx_drawfps == nullptr && !g_dvar_lookup_done)
    {
        // Com_InitDvars ran before the plugin: register on the first frame instead.
        g_dvar_lookup_done = true;
        cx_drawfps = Dvar_FindMalleableVar("cx_drawfps");
        cx_drawfps_scripts = Dvar_FindMalleableVar("cx_drawfps_scripts");
        cx_asset_pools_scale = Dvar_FindMalleableVar("cx_asset_pools_scale");
        bool missing = cx_drawfps == nullptr || cx_drawfps_scripts == nullptr || cx_asset_pools_scale == nullptr;
        for (unsigned i = 0; i < SWITCH_COUNT; ++i)
        {
            g_switches[i] = Dvar_FindMalleableVar(SWITCHES[i].name);
            missing = missing || g_switches[i] == nullptr;
        }
        if (missing)
            DevTools::OnDvarInit();
    }

    return cx_drawfps != nullptr && cx_drawfps->current.enabled;
}

bool DrawFpsScriptsEnabled()
{
    return cx_drawfps_scripts != nullptr && cx_drawfps_scripts->current.enabled;
}

void SampleFrame(LONGLONG drawTicks)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);

    if (!g_running)
    {
        if (g_frequency == 0)
        {
            LARGE_INTEGER frequency;
            QueryPerformanceFrequency(&frequency);
            g_frequency = frequency.QuadPart;
            g_hitch_ticks = static_cast<LONGLONG>(g_frequency * (HITCH_MS / 1000.0f));
            for (unsigned i = 0; i < BUCKETS; ++i)
                g_bucket_ticks[i] = static_cast<LONGLONG>(g_frequency * (BUCKET_MS[i] / 1000.0f));
        }
        g_running = true;
        g_last_tick = now.QuadPart;
        g_window_start = now.QuadPart;
        g_window_worst = 0;
        g_window_frames = 0;
        g_window_hitches = 0;
        ZeroMemory(g_window_over, sizeof(g_window_over));
        g_ten_windows = 0;
        g_ten_frames = 0;
        ZeroMemory(g_ten_over, sizeof(g_ten_over));
        g_ten_worst = 0;
        strcpy_s(g_overlay_line, sizeof(g_overlay_line), "FPS --");
        g_client_line[0] = 0;
        g_split_line[0] = 0;
        MainWaitSummary discard, discardTen;
        MainWaitRead(true, discard, &discardTen); // starts the wait counting afresh
        return;
    }

    const LONGLONG delta = now.QuadPart - g_last_tick;
    g_last_tick = now.QuadPart;
    ClientSplitNoteDraw(delta, drawTicks);
    ++g_window_frames;
    if (delta > g_window_worst)
        g_window_worst = delta;
    if (delta > g_hitch_ticks)
        ++g_window_hitches;
    for (unsigned i = 0; i < BUCKETS; ++i)
        if (delta > g_bucket_ticks[i])
            ++g_window_over[i];

    const LONGLONG elapsed = now.QuadPart - g_window_start;
    if (g_frequency <= 0 || elapsed < g_frequency)
        return;

    const unsigned int average = static_cast<unsigned int>((g_window_frames * g_frequency + elapsed / 2) / elapsed);
    const unsigned int worstMs = static_cast<unsigned int>((g_window_worst * 1000 + g_frequency / 2) / g_frequency);
    const unsigned int minimum =
        g_window_worst > 0 ? static_cast<unsigned int>((g_frequency + g_window_worst / 2) / g_window_worst) : 0;

    _snprintf_s(g_overlay_line, sizeof(g_overlay_line), _TRUNCATE,
                "FPS %u | min %u | worst %ums | hitches %u | pass %ums", average, minimum, worstMs, g_window_hitches,
                g_window_pass_ms);

    // Ten seconds of frame times and the main thread's waits for the server.
    g_ten_frames += g_window_frames;
    for (unsigned i = 0; i < BUCKETS; ++i)
        g_ten_over[i] += g_window_over[i];
    if (g_window_worst > g_ten_worst)
        g_ten_worst = g_window_worst;
    const bool tenDone = ++g_ten_windows >= TEN_SECONDS;
    MainWaitSummary wait = {}, waitTen = {};
    const bool waitHooked = MainWaitRead(true, wait, tenDone ? &waitTen : nullptr);
    char waitText[64] = "wait n/a";
    if (waitHooked)
    {
        if (wait.waits != 0)
            _snprintf_s(waitText, sizeof(waitText), _TRUNCATE, "wait %u.%ums/s n%u max %u top %08X", wait.totalUs / 1000,
                        wait.totalUs % 1000 / 100, wait.waits, (wait.worstUs + 500) / 1000, wait.topLr);
        else
            strcpy_s(waitText, sizeof(waitText), "wait 0");
    }
    _snprintf_s(g_client_line, sizeof(g_client_line), _TRUNCATE, "over 17.5/20/25ms %u/%u/%u | 10s %u/%u/%u | %s",
                g_window_over[0], g_window_over[1], g_window_over[2], g_ten_over[0], g_ten_over[1], g_ten_over[2],
                waitText);
    ClientSplitSecond(g_split_line, sizeof(g_split_line), tenDone);
    if (tenDone)
    {
        const unsigned tenWorstMs = static_cast<unsigned>((g_ten_worst * 1000 + g_frequency / 2) / g_frequency);
        DevToolsLog("[codxe][IW5][DevTools] client 10s: %u frames, over 17.5 ms %u, over 20 ms %u, over 25 ms %u, "
                         "worst %u ms; main thread waited for the server %u.%u ms in %u waits (%u calls), longest "
                         "%u.%u ms, most from %08X (%u.%u ms in %u waits)%s\n",
                         g_ten_frames, g_ten_over[0], g_ten_over[1], g_ten_over[2], tenWorstMs, waitTen.totalUs / 1000,
                         waitTen.totalUs % 1000 / 100, waitTen.waits, waitTen.calls, waitTen.worstUs / 1000,
                         waitTen.worstUs % 1000 / 100, waitTen.topLr, waitTen.topUs / 1000, waitTen.topUs % 1000 / 100,
                         waitTen.topWaits, waitHooked ? "" : " (wait not hooked)");
        g_ten_windows = 0;
        g_ten_frames = 0;
        ZeroMemory(g_ten_over, sizeof(g_ten_over));
        g_ten_worst = 0;
    }

    g_window_pass_ms = 0;
    ZeroMemory(g_window_over, sizeof(g_window_over));
    g_window_start = now.QuadPart;
    g_window_worst = 0;
    g_window_frames = 0;
    g_window_hitches = 0;
}

float TextWidth(const FontView *font, const char *text)
{
    float width = 0.0f;
    for (const char *p = text; *p != '\0'; ++p)
    {
        const unsigned char letter = static_cast<unsigned char>(*p);
        const int index = letter - ' ';
        if (font->glyphs != nullptr && letter >= ' ' && letter <= '~' && index < font->glyphCount &&
            font->glyphs[index].letter == letter)
            width += font->glyphs[index].dx;
        else
            width += font->pixelHeight * 0.5f;
    }
    return width;
}

void DrawOverlay(int localClientNum)
{
    if (*cls_uiStarted == 0)
        return;

    Font_s *font = sharedUiInfo->assets.consoleFont;
    const FontView *fontView = reinterpret_cast<const FontView *>(font);
    if (font == nullptr || fontView->pixelHeight <= 0)
        return;

    const ScreenPlacement *placement = ScrPlace_GetActivePlacement(static_cast<LocalClientNum_t>(localClientNum));
    if (placement == nullptr)
        return;

    const float normalized = OVERLAY_SCALE * NORMALIZED_TEXT_HEIGHT / fontView->pixelHeight;
    const float width = TextWidth(fontView, g_overlay_line) * normalized;
    const float height = NORMALIZED_TEXT_HEIGHT * OVERLAY_SCALE;
    const float color[4] = {1.0f, 1.0f, 1.0f, 0.9f};

    // One semi-transparent black rectangle behind all the lines, right-aligned like the text, drawn first.
    float widest = width;
    unsigned rows = 1;
    if (g_client_line[0] != 0)
    {
        const float clientWidth = TextWidth(fontView, g_client_line) * normalized;
        if (clientWidth > widest)
            widest = clientWidth;
        ++rows;
    }
    if (g_split_line[0] != 0)
    {
        const float splitWidth = TextWidth(fontView, g_split_line) * normalized;
        if (splitWidth > widest)
            widest = splitWidth;
        ++rows;
    }
    for (unsigned i = 0; i < g_server_lines && i < SERVER_LINES; ++i, ++rows)
    {
        const float serverWidth = TextWidth(fontView, g_server_line[i]) * normalized;
        if (serverWidth > widest)
            widest = serverWidth;
    }
    Material *whiteMaterial = sharedUiInfo->assets.whiteMaterial;
    if (whiteMaterial != nullptr)
    {
        const float backColor[4] = {0.0f, 0.0f, 0.0f, 0.55f};
        const float padding = 3.0f;
        float rectX = -(widest + 4.0f + padding);
        float rectY = 2.0f;
        float rectW = widest + 2.0f * padding;
        float rectH = height * rows + 3.0f;
        ScrPlace_ApplyRect(placement, &rectX, &rectY, &rectW, &rectH, HORIZONTAL_ALIGN_RIGHT, VERTICAL_ALIGN_TOP);
        R_AddCmdDrawStretchPic(rectX, rectY, rectW, rectH, 0.0f, 0.0f, 1.0f, 1.0f, backColor, whiteMaterial);
    }

    UI_DrawText(placement, g_overlay_line, sizeof(g_overlay_line), font, -(width + 4.0f), height + 2.0f,
                HORIZONTAL_ALIGN_RIGHT, VERTICAL_ALIGN_TOP, OVERLAY_SCALE, color, ITEM_TEXTSTYLE_SHADOWED);

    unsigned row = 2;
    if (g_client_line[0] != 0)
    {
        const float lineWidth = TextWidth(fontView, g_client_line) * normalized;
        UI_DrawText(placement, g_client_line, sizeof(g_client_line), font, -(lineWidth + 4.0f), height * row + 2.0f,
                    HORIZONTAL_ALIGN_RIGHT, VERTICAL_ALIGN_TOP, OVERLAY_SCALE, color, ITEM_TEXTSTYLE_SHADOWED);
        ++row;
    }
    if (g_split_line[0] != 0)
    {
        const float lineWidth = TextWidth(fontView, g_split_line) * normalized;
        UI_DrawText(placement, g_split_line, sizeof(g_split_line), font, -(lineWidth + 4.0f), height * row + 2.0f,
                    HORIZONTAL_ALIGN_RIGHT, VERTICAL_ALIGN_TOP, OVERLAY_SCALE, color, ITEM_TEXTSTYLE_SHADOWED);
        ++row;
    }
    for (unsigned i = 0; i < g_server_lines && i < SERVER_LINES; ++i, ++row)
    {
        const float lineWidth = TextWidth(fontView, g_server_line[i]) * normalized;
        UI_DrawText(placement, g_server_line[i], sizeof(g_server_line[i]), font, -(lineWidth + 4.0f),
                    height * row + 2.0f, HORIZONTAL_ALIGN_RIGHT, VERTICAL_ALIGN_TOP, OVERLAY_SCALE, color,
                    ITEM_TEXTSTYLE_SHADOWED);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Host smoothness dvars (cx_host_smooth)
//
// On the console that hosts, the host's own client gets a snapshot every sv_local_client_snapshot_msec (100: half
// the server's 20 frames a second; SV_SendMessageToClient 0x822D5978 sets the next time from it for a loopback
// client only), and its clock is set back by the cl_ dvars when snapshots come late. At each map start or restart
// of a server here, each dvar still at its default gets CodXe's value; one the user changed is left alone. When no
// server runs here any more (joining another host) or the switch goes off, the dvars that still hold CodXe's value
// get their defaults back.
//
// The values are written into the dvars directly (current and latched value), never through the game's setter or
// the "set" command: setting a server dvar from the main thread makes the setter (0x8232DD88) stop the server thread
// first (SV_WaitServer 0x822D0260, then 0x822A1A28). At a map start the server thread is still spawning the map, and
// the client froze at "Awaiting challenge" with the main thread waiting for the server. A direct write takes effect
// at the next read: SV_SendMessageToClient and the client's clock code read the integer each time.
// ---------------------------------------------------------------------------------------------------------------
struct SmoothDvar
{
    dvar_t *const *pointer; // where the game keeps the dvar
    const char *name;
    int value;
};
const SmoothDvar SMOOTH_DVARS[] = {
    {reinterpret_cast<dvar_t *const *>(0x836D2FA8), "sv_local_client_snapshot_msec", 50},
    {reinterpret_cast<dvar_t *const *>(0x827135F0), "cl_timeBufferSize", 8},
    {reinterpret_cast<dvar_t *const *>(0x827135E0), "cl_minErrorTime", 1000},
    {reinterpret_cast<dvar_t *const *>(0x827135D0), "cl_penaltyTimeBookend", 0},
};
const unsigned SMOOTH_COUNT = ARRAYSIZE(SMOOTH_DVARS);
bool g_smoothSet[SMOOTH_COUNT] = {};
unsigned g_smoothSerial = 0;

dvar_t *SmoothDvarAt(unsigned i)
{
    dvar_t *const dvar = *SMOOTH_DVARS[i].pointer;
    if (dvar == nullptr || !MmIsAddressValid(dvar) || dvar->name == nullptr ||
        !MmIsAddressValid(const_cast<char *>(dvar->name)) || _stricmp(dvar->name, SMOOTH_DVARS[i].name) != 0)
        return nullptr;
    return dvar;
}

void SmoothWrite(dvar_t *dvar, int value)
{
    *reinterpret_cast<volatile int *>(&dvar->latched.integer) = value;
    *reinterpret_cast<volatile int *>(&dvar->current.integer) = value;
}

void HostSmoothFrame()
{
    const bool wanted = CodxeSwitchOn(SWITCH_HOST_SMOOTH) && ServerRunningHere();
    const unsigned serial = ServerMapSerial();
    if (wanted && serial != g_smoothSerial)
    {
        g_smoothSerial = serial;
        unsigned set = 0, left = 0;
        for (unsigned i = 0; i < SMOOTH_COUNT; ++i)
        {
            dvar_t *const dvar = SmoothDvarAt(i);
            if (dvar == nullptr)
                continue;
            if (dvar->current.integer == SMOOTH_DVARS[i].value)
                continue; // already ours (or the user's same choice)
            if (dvar->current.integer != dvar->reset.integer || SMOOTH_DVARS[i].value < dvar->domain.integer.min ||
                SMOOTH_DVARS[i].value > dvar->domain.integer.max)
            {
                ++left;
                g_smoothSet[i] = false;
                continue;
            }
            SmoothWrite(dvar, SMOOTH_DVARS[i].value);
            g_smoothSet[i] = true;
            ++set;
        }
        if (set != 0 || left != 0)
            codxe_log::Print("[codxe][IW5][DevTools] host smoothness (cx_host_smooth): %u dvar(s) set, %u changed by "
                             "the user left alone\n",
                             set, left);
        return;
    }
    if (wanted)
        return;
    g_smoothSerial = 0;
    for (unsigned i = 0; i < SMOOTH_COUNT; ++i)
    {
        if (!g_smoothSet[i])
            continue;
        g_smoothSet[i] = false;
        dvar_t *const dvar = SmoothDvarAt(i);
        if (dvar != nullptr && dvar->current.integer == SMOOTH_DVARS[i].value)
            SmoothWrite(dvar, dvar->reset.integer);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Server core (cx_server_core)
//
// TU24 runs the server thread on hardware thread 5 and the renderer's third worker on hardware thread 4, the other
// half of core 2. While this console hosts, r_smp_worker_thread2 (0x83CB2D1C, registered at 0x82405720 with flags 0)
// is turned off at each map start or restart when it still has its default (1); one the user changed is left alone.
// The renderer applies it on its next frame: 0x82437E00 (called once a frame from 0x8241E818+0x68) looks at the
// modified flag of the three r_smp_worker_thread dvars, lets the worker commands finish (0x822A1360), clears the
// flag and suspends (0x822AE968) or resumes (0x822AE980) that worker. So the value is written directly with the
// modified flag set, as the setter would leave it, without the setter or "set" (see cx_host_smooth). When this console
// stops hosting or the switch goes off, the dvar gets its default back the same way, if it still holds 0.
// ---------------------------------------------------------------------------------------------------------------
dvar_t *const *const WORKER2_DVAR = reinterpret_cast<dvar_t *const *>(0x83CB2D1C);
bool g_coreSet = false;
unsigned g_coreSerial = 0;

dvar_t *Worker2Dvar()
{
    dvar_t *const dvar = *WORKER2_DVAR;
    if (dvar == nullptr || !MmIsAddressValid(dvar) || dvar->name == nullptr ||
        !MmIsAddressValid(const_cast<char *>(dvar->name)) || _stricmp(dvar->name, "r_smp_worker_thread2") != 0)
        return nullptr;
    return dvar;
}

void Worker2Write(dvar_t *dvar, bool value)
{
    *reinterpret_cast<volatile bool *>(&dvar->latched.enabled) = value;
    *reinterpret_cast<volatile bool *>(&dvar->current.enabled) = value;
    __lwsync();
    *reinterpret_cast<volatile bool *>(&dvar->modified) = true;
}

void ServerCoreFrame()
{
    const bool wanted = CodxeSwitchOn(SWITCH_SERVER_CORE) && ServerRunningHere();
    const unsigned serial = ServerMapSerial();
    if (wanted && serial != g_coreSerial)
    {
        g_coreSerial = serial;
        dvar_t *const dvar = Worker2Dvar();
        if (dvar == nullptr || !dvar->current.enabled)
            return; // already off (CodXe's or the user's choice)
        if (dvar->current.enabled != dvar->reset.enabled)
        {
            codxe_log::Print("[codxe][IW5][DevTools] server core (cx_server_core): r_smp_worker_thread2 changed by "
                             "the user, left alone\n");
            return;
        }
        Worker2Write(dvar, false);
        g_coreSet = true;
        codxe_log::Print("[codxe][IW5][DevTools] server core (cx_server_core): r_smp_worker_thread2 0 while this "
                         "console hosts\n");
        return;
    }
    if (wanted || !g_coreSet)
        return;
    g_coreSerial = 0;
    g_coreSet = false;
    dvar_t *const dvar = Worker2Dvar();
    if (dvar != nullptr && !dvar->current.enabled && dvar->reset.enabled)
    {
        Worker2Write(dvar, true);
        codxe_log::Print("[codxe][IW5][DevTools] server core (cx_server_core): r_smp_worker_thread2 back to 1\n");
    }
}

Detour SCR_DrawScreenField_Detour;

void SCR_DrawScreenField_Hook(int localClientNum, int refreshedUI)
{
    LARGE_INTEGER h0, d0, d1, h1;
    QueryPerformanceCounter(&h0);
    PollMailbox();

    QueryPerformanceCounter(&d0);
    SCR_DrawScreenField_Detour.GetOriginal<SCR_DrawScreenField_t>()(localClientNum, refreshedUI);
    QueryPerformanceCounter(&d1);
    ClientSplitNoteCodxe(d0.QuadPart - h0.QuadPart);

    const bool overlayOn = DrawFpsEnabled();
    // Split screen draws twice a frame: the server numbers are taken with the first view only.
    if (localClientNum == 0)
    {
        ScriptProfileWanted(overlayOn && DrawFpsScriptsEnabled());
        HostSmoothFrame();
        ServerCoreFrame();
        FramePacingFrame();
        ServerHooksFrame();
        OfflineUnlockFrame();
        PlayerMovementFrame();
        KillfeedFrame();
        ClientSplitFrame(overlayOn);
        g_server_lines = ServerStatsFrame(overlayOn, g_server_line, SERVER_LINES);
    }
    if (overlayOn)
    {
        SampleFrame(d1.QuadPart - d0.QuadPart);
        DrawOverlay(localClientNum);
    }
    else
    {
        if (g_running && localClientNum == 0)
        {
            MainWaitSummary discard;
            MainWaitRead(false, discard, nullptr); // stops the wait counting
        }
        g_running = false;
    }
    QueryPerformanceCounter(&h1);
    ClientSplitNoteCodxe(h1.QuadPart - d1.QuadPart);
}
} // namespace

void DevToolsNotePass(unsigned int milliseconds)
{
    if (milliseconds > g_window_pass_ms)
        g_window_pass_ms = milliseconds;
}

void DevToolsLog(const char *format, ...)
{
    char text[440];
    va_list args;
    va_start(args, format);
    const int written = _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    if (written < 0)
        text[sizeof(text) - 2] = '\n';
    if (!CodxeSwitchOn(SWITCH_QUIET_LINK))
        codxe_log::DebugLine(text);
    codxe_log::Line('I', text);
}

bool DevToolsDiagnostics()
{
    // Checked once: the file's presence at plugin start turns the investigation reports on for this launch.
    static int state = -1;
    if (state < 0)
    {
        state = GetFileAttributesA("codxe:\\diagnostics.txt") != 0xFFFFFFFFu ? 1 : 0; // -1: not found
        codxe_log::Print("[codxe][IW5] diagnostics %s (codxe:\\diagnostics.txt)\n", state ? "on" : "off");
    }
    return state == 1;
}

float CodxeAssetPoolScale()
{
    const dvar_t *const dvar = cx_asset_pools_scale;
    return dvar != nullptr ? dvar->current.value : ASSET_POOL_SCALE;
}

bool CodxeSwitchOn(CodxeSwitch which)
{
    if (which >= SWITCH_COUNT)
        return false;
    const dvar_t *const dvar = g_switches[which];
    return dvar != nullptr ? dvar->current.enabled : SWITCHES[which].value;
}

void DevTools::OnDvarInit()
{
    for (unsigned i = 0; i < SWITCH_COUNT; ++i)
        g_switches[i] = Dvar_RegisterBool(SWITCHES[i].name, SWITCHES[i].value, 0, SWITCHES[i].description);

    // Off by default; the Advanced Settings menu (later) or the command mailbox turns it on.
    cx_drawfps = Dvar_RegisterBool("cx_drawfps", false, 0,
                                   "Draw FPS, minimum FPS, worst frame time and hitches (frames over 33 ms); with a "
                                   "server on this console also server frame, script and trace times");
    cx_drawfps_scripts = Dvar_RegisterBool("cx_drawfps_scripts", false, 0,
                                           "With cx_drawfps on and a server on this console: log every ten seconds "
                                           "which script functions take the script time and which are called most");
    cx_asset_pools_scale = Dvar_RegisterFloat("cx_asset_pools_scale", ASSET_POOL_SCALE, 1.0, 4.0, 0,
                                              "With cx_asset_pools on: the size of each pool that can grow, as a "
                                              "multiple of its stock size (read once, at the first menu frame of a "
                                              "launch)");
}

DevTools::DevTools()
{
    codxe_log::Print("[codxe][IW5][DevTools] mailbox at %08X (%u bytes: magic, seq, ready, text[%u])\n",
             reinterpret_cast<unsigned int>(&g_mailbox), static_cast<unsigned int>(sizeof(g_mailbox)),
             MAILBOX_TEXT_SIZE);

    SCR_DrawScreenField_Detour = Detour(SCR_DrawScreenField, SCR_DrawScreenField_Hook);
    SCR_DrawScreenField_Detour.Install();

    ServerStatsInstall();
}

DevTools::~DevTools()
{
    ServerStatsRemove();
    SCR_DrawScreenField_Detour.Remove();
}
} // namespace mp
} // namespace iw5
