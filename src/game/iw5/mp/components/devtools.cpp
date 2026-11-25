#include "pch.h"
#include "common/log.h"
#include "devtools.h"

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

LONGLONG g_frequency = 0;
bool g_running = false;
LONGLONG g_last_tick = 0;
LONGLONG g_window_start = 0;
LONGLONG g_window_worst = 0;
unsigned int g_window_frames = 0;
unsigned int g_window_hitches = 0;
LONGLONG g_hitch_ticks = 0;
char g_overlay_line[96] = "FPS --";
// Longest periodic custom-maps pass in the window (DevToolsNotePass), in ms.
unsigned int g_window_pass_ms = 0;

bool DrawFpsEnabled()
{
    if (cx_drawfps == nullptr && !g_dvar_lookup_done)
    {
        // Com_InitDvars ran before the plugin: register on the first frame instead.
        g_dvar_lookup_done = true;
        cx_drawfps = Dvar_FindMalleableVar("cx_drawfps");
        if (cx_drawfps == nullptr)
            DevTools::OnDvarInit();
    }

    return cx_drawfps != nullptr && cx_drawfps->current.enabled;
}

void SampleFrame()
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
        }
        g_running = true;
        g_last_tick = now.QuadPart;
        g_window_start = now.QuadPart;
        g_window_worst = 0;
        g_window_frames = 0;
        g_window_hitches = 0;
        strcpy_s(g_overlay_line, sizeof(g_overlay_line), "FPS --");
        return;
    }

    const LONGLONG delta = now.QuadPart - g_last_tick;
    g_last_tick = now.QuadPart;
    ++g_window_frames;
    if (delta > g_window_worst)
        g_window_worst = delta;
    if (delta > g_hitch_ticks)
        ++g_window_hitches;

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

    g_window_pass_ms = 0;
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

    UI_DrawText(placement, g_overlay_line, sizeof(g_overlay_line), font, -(width + 4.0f), height + 2.0f,
                HORIZONTAL_ALIGN_RIGHT, VERTICAL_ALIGN_TOP, OVERLAY_SCALE, color, ITEM_TEXTSTYLE_SHADOWED);
}

Detour SCR_DrawScreenField_Detour;

void SCR_DrawScreenField_Hook(int localClientNum, int refreshedUI)
{
    PollMailbox();

    SCR_DrawScreenField_Detour.GetOriginal<SCR_DrawScreenField_t>()(localClientNum, refreshedUI);

    if (DrawFpsEnabled())
    {
        SampleFrame();
        DrawOverlay(localClientNum);
    }
    else
    {
        g_running = false;
    }
}
} // namespace

void DevToolsNotePass(unsigned int milliseconds)
{
    if (milliseconds > g_window_pass_ms)
        g_window_pass_ms = milliseconds;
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

void DevTools::OnDvarInit()
{
    // Off by default; the Advanced Settings menu (later) or the command mailbox turns it on.
    cx_drawfps = Dvar_RegisterBool("cx_drawfps", false, 0,
                                   "Draw FPS, minimum FPS, worst frame time and hitches (frames over 33 ms)");
}

DevTools::DevTools()
{
    codxe_log::Print("[codxe][IW5][DevTools] mailbox at %08X (%u bytes: magic, seq, ready, text[%u])\n",
             reinterpret_cast<unsigned int>(&g_mailbox), static_cast<unsigned int>(sizeof(g_mailbox)),
             MAILBOX_TEXT_SIZE);

    SCR_DrawScreenField_Detour = Detour(SCR_DrawScreenField, SCR_DrawScreenField_Hook);
    SCR_DrawScreenField_Detour.Install();
}

DevTools::~DevTools()
{
    SCR_DrawScreenField_Detour.Remove();
}
} // namespace mp
} // namespace iw5
