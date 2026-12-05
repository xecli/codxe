#include "pch.h"
#include "common/log.h"
#include "gsc.h"
#include "devtools.h"
#include "bots.h"
#include "script_replace.h"
#include "common/gsc_registry.h"
#include "common/script_files.h"
#include "overrides.h"

namespace iw5
{
namespace mp
{

namespace
{
static const unsigned int GSC_TOKEN_OPENFILE = 0x99;
static const unsigned int GSC_TOKEN_CLOSEFILE = 0x9A;
static const unsigned int GSC_TOKEN_FPRINTLN = 0x9B;
static const unsigned int GSC_TOKEN_FREADLN = 0x9D;
// cmdexec and replacefunc take the numbers of two more file functions the retail game leaves empty; gsc-tool
// knows them as fprintfields and fgetarg.
static const unsigned int GSC_TOKEN_CMDEXEC = 0x9C;
static const unsigned int GSC_TOKEN_REPLACEFUNC = 0x9E;

// The game's table of script functions, by number less one (0x1C7 entries; Scr_RegisterFunction writes it).
static int *const SCRIPT_FUNCTIONS = reinterpret_cast<int *>(0x831027F8);
static const uint32_t CODE_RETURN = 0x4E800020; // blr: an empty function
static const unsigned int MAX_COMMAND = 1022;   // cmdexec text, without the newline

// A number taken from the game: what the game had there, to put back at teardown.
struct TakenFunction
{
    unsigned int token;
    void (*function)();
    const char *name;
    int original;
    bool taken;
};

void CloseAllScriptFiles()
{
    script_files::CloseAll();
}

// Log lines of this launch for files openfile took from a base mod.
const unsigned MAX_BASE_FILE_LINES = 64;
unsigned g_baseFileLines = 0;

// The code position of the script whose call is running the builtin now. The TU24 script machine (0x822C0950, r27 =
// 0x83452C00 from 0x822C09BC and 0x822C09F8) stores its read position as the first word of the current function
// frame (the frame at 0x83452C0C) right before it calls a builtin function (0x822C2208: stw r29, 0(r10)) or a
// builtin method (0x822C2548: stw r29, 0(r11)). Null when that code is not the TU24 code.
struct CallerCodeCheck
{
    uint32_t address;
    uint32_t words[8];
    unsigned count;
};
const CallerCodeCheck CALLER_CODE[] = {
    {0x822C09BC, {0x3D408345}, 1}, // lis r10, 0x8345
    {0x822C09F8, {0x3B6A2C00}, 1}, // addi r27, r10, 0x2C00
    // lwz r10, 0xC(r27); slwi r11, r11, 2; lwz r9, 0x8C(r1); add r8, r11, r9; stw r29, 0(r10)
    {0x822C21F8, {0x815B000C, 0x556B103A, 0x8121008C, 0x7D0B4A14, 0x93AA0000}, 5},
    // lwz r11, 0xC(r27); addi r10, r28, -0x8000; lwz r9, 0x88(r1); mr r3, r30; slwi r8, r10, 2; stw r29, 0(r11)
    {0x822C2534, {0x817B000C, 0x395C8000, 0x81210088, 0x7FC3F378, 0x5548103A, 0x93AB0000}, 6},
};
const uint32_t *const SCRIPT_FUNCTION_FRAME = reinterpret_cast<const uint32_t *>(0x83452C0C);
int g_callerCode = -1; // -1 not checked yet this launch, 0 unexpected code, 1 the TU24 code

const void *CallerCodePos()
{
    if (g_callerCode < 0)
    {
        g_callerCode = 1;
        for (unsigned i = 0; i < ARRAYSIZE(CALLER_CODE) && g_callerCode; ++i)
        {
            const uint32_t *const code = reinterpret_cast<const uint32_t *>(CALLER_CODE[i].address);
            for (unsigned k = 0; k < CALLER_CODE[i].count; ++k)
                if (code[k] != CALLER_CODE[i].words[k])
                {
                    codxe_log::Print("[codxe][IW5][GSC] unexpected code at %08X; openfile does not know the calling "
                                     "script\n",
                                     static_cast<unsigned>(CALLER_CODE[i].address));
                    g_callerCode = 0;
                    break;
                }
        }
    }
    if (!g_callerCode)
        return nullptr;
    const uint32_t frame = *SCRIPT_FUNCTION_FRAME;
    if (!frame || !MmIsAddressValid(reinterpret_cast<void *>(frame)))
        return nullptr;
    return *reinterpret_cast<const void *const *>(frame);
}

// The mod whose script called the builtin running now (a .gscbin or a mod.ff script of that mod), or null; script
// receives the script's name.
const char *CallerMod(const char *&script)
{
    script = "";
    unsigned mod = 0;
    const void *const pos = CallerCodePos();
    if (!pos || !OverridesScriptOwner(pos, mod, script))
        return nullptr;
    const char *const name = OverridesModNameAt(mod);
    return name && name[0] ? name : nullptr;
}

void GScr_OpenFile()
{
    if (Scr_GetNumParam() != 2)
    {
        codxe_log::Print("[codxe][IW5][GSC] openfile expects 2 parameters\n");
        Scr_ErrorInternal();
        return;
    }

    const char *mode = Scr_GetString(1);
    const char *file_mode = nullptr;
    if (!_stricmp(mode, "read"))
        file_mode = "rt";
    else if (!_stricmp(mode, "write"))
        file_mode = "wt";
    else if (!_stricmp(mode, "append"))
        file_mode = "at";
    else
    {
        codxe_log::Print("[codxe][IW5][GSC] openfile received invalid mode '%s'\n", mode);
        Scr_AddInt(0);
        return;
    }

    // The active mod's file when it has one, else the first base mod's that has it. A file no mod has is opened
    // (and, for writing, made) in the folder of the mod whose script called openfile; when that mod is not known,
    // in the active mod's (the first base mod's when no mod is active). Without base mods this is the active mod's
    // folder, as before.
    const char *filename = Scr_GetString(0);
    const char *supplier = "";
    const bool creating = file_mode[0] == 'w' || file_mode[0] == 'a';
    const char *script = "";
    const char *const caller = Config::GetBaseModCount() ? CallerMod(script) : nullptr;
    bool found = true;
    const std::string path = Config::GetBaseModCount() ? Config::ResolveModFile(filename, &supplier, caller, &found)
                                                       : Config::ResolveModPath(filename);
    if (found && supplier[0] && _stricmp(supplier, Config::GetActiveMod()) != 0 &&
        g_baseFileLines < MAX_BASE_FILE_LINES)
    {
        ++g_baseFileLines;
        codxe_log::Print("[codxe][IW5][GSC] openfile %s (%s): the file of base mod %s\n", filename, mode, supplier);
    }
    else if (!found && creating && supplier[0] && g_baseFileLines < MAX_BASE_FILE_LINES)
    {
        ++g_baseFileLines;
        if (caller && _stricmp(caller, supplier) == 0)
            codxe_log::Print("[codxe][IW5][GSC] openfile %s (%s): a new file in mod %s, the mod of script %s\n",
                             filename, mode, supplier, script);
        else
            codxe_log::Print("[codxe][IW5][GSC] openfile %s (%s): a new file in mod %s; the mod of the calling script "
                             "is not known\n",
                             filename, mode, supplier);
    }
    if (creating)
        filesystem::CreateParentDirectories(path.c_str());

    int handle = script_files::Open(path.c_str(), file_mode);
    if (handle == script_files::NO_FREE_HANDLES)
    {
        codxe_log::Print("[codxe][IW5][GSC] openfile exhausted its file handles\n");
        handle = script_files::OPEN_FAILED;
    }

    Scr_AddInt(handle);
}

// cmdexec(string <command>): the text goes to the end of the console command buffer, as if typed at the console,
// and runs when the game next executes the buffer. The buffer has its own lock, so any script thread may call it.
void GScr_CmdExec()
{
    if (Scr_GetNumParam() != 1)
    {
        codxe_log::Print("[codxe][IW5][GSC] cmdexec expects 1 parameter\n");
        Scr_ErrorInternal();
        return;
    }

    const char *text = Scr_GetString(0);
    char command[MAX_COMMAND + 2];
    unsigned int length = 0;
    while (text && text[length] != '\0' && length < MAX_COMMAND)
    {
        command[length] = text[length];
        ++length;
    }
    if (text && text[length] != '\0')
    {
        codxe_log::Print("[codxe][IW5][GSC] cmdexec refused: the command is longer than %u characters\n", MAX_COMMAND);
        Scr_AddInt(0);
        return;
    }
    if (length == 0)
    {
        Scr_AddInt(0);
        return;
    }

    // One call with the newline appended, so the text is one whole command under the buffer's lock.
    if (command[length - 1] != '\n')
        command[length++] = '\n';
    command[length] = '\0';
    Cbuf_AddText(0, command);
    Scr_AddInt(1);
}

void GScr_CloseFile()
{
    if (Scr_GetNumParam() != 1)
    {
        codxe_log::Print("[codxe][IW5][GSC] closefile expects 1 parameter\n");
        Scr_ErrorInternal();
        return;
    }

    const int handle = Scr_GetInt(0);
    if (!script_files::IsValidHandle(handle))
    {
        codxe_log::Print("[codxe][IW5][GSC] closefile received invalid handle %d\n", handle);
        Scr_AddInt(0);
        return;
    }

    if (!script_files::Get(handle))
    {
        Scr_AddInt(0);
        return;
    }

    const int result = script_files::Close(handle);
    Scr_AddInt(result == 0);
}

void GScr_ReadLine()
{
    if (Scr_GetNumParam() != 1)
    {
        codxe_log::Print("[codxe][IW5][GSC] freadln expects 1 parameter\n");
        Scr_ErrorInternal();
        return;
    }

    const int handle = Scr_GetInt(0);
    FILE *file = script_files::Get(handle);
    if (!file)
    {
        codxe_log::Print("[codxe][IW5][GSC] freadln received invalid handle %d\n", handle);
        Scr_AddUndefined();
        return;
    }

    char line[4096];
    if (!fgets(line, sizeof(line), file))
    {
        Scr_AddUndefined();
        return;
    }

    size_t length = strlen(line);
    while (length && (line[length - 1] == '\n' || line[length - 1] == '\r'))
        line[--length] = '\0';

    Scr_AddString(line);
}

void GScr_WriteLine()
{
    if (Scr_GetNumParam() != 2)
    {
        codxe_log::Print("[codxe][IW5][GSC] fprintln expects 2 parameters\n");
        Scr_ErrorInternal();
        return;
    }

    const int handle = Scr_GetInt(0);
    FILE *file = script_files::Get(handle);
    if (!file)
    {
        codxe_log::Print("[codxe][IW5][GSC] fprintln received invalid handle %d\n", handle);
        Scr_AddInt(0);
        return;
    }

    const char *contents = Scr_GetString(1);
    Scr_AddInt(fprintf(file, "%s\n", contents) >= 0);
}
} // namespace

void PlayerCmd_SetClientFlags(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ErrorInternal();

    ent->client->flags = Scr_GetInt(1);
}

void PlayerCmd_GetClientFlags(scr_entref_t entref)
{
    const gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ErrorInternal();

    Scr_AddInt(ent->client->flags);
}

void PlayerCmd_SetEntityFlags(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    ent->flags = Scr_GetInt(1);
}

void PlayerCmd_GetEntityFlags(scr_entref_t entref)
{
    const gentity_s *ent = GetEntity(entref);
    Scr_AddInt(ent->flags);
}

void DisableBrushCollisionAtOrigin(scr_entref_t entref)
{
    if (!cm->isInUse)
    {
        DbgPrint("ERROR cm not in use\n");
        return;
    }

    const gentity_s *ent = GetEntity(entref);

    // Make a local copy of the origin
    float origin[3];
    origin[0] = ent->r.currentOrigin[0];
    origin[1] = ent->r.currentOrigin[1];
    origin[2] = ent->r.currentOrigin[2] - 1.0f; // Slightly lower to ensure we're within the brush

    std::vector<unsigned short> brush_indices;

    for (unsigned short i = 0; i < cm->info.numBrushes; i++)
    {
        const Bounds &bounds = cm->info.brushBounds[i];
        // Check if the point is inside the AABB
        if (
            // Check if the brush is a playerclip
            cm->info.brushContents[i] & CONTENTS_PLAYERCLIP &&
            // Check if the origin is within the bounds
            (origin[0] >= bounds.midPoint[0] - bounds.halfSize[0] &&
             origin[0] <= bounds.midPoint[0] + bounds.halfSize[0]) &&
            (origin[1] >= bounds.midPoint[1] - bounds.halfSize[1] &&
             origin[1] <= bounds.midPoint[1] + bounds.halfSize[1]) &&
            (origin[2] >= bounds.midPoint[2] - bounds.halfSize[2] &&
             origin[2] <= bounds.midPoint[2] + bounds.halfSize[2]))
        {
            brush_indices.push_back(i);
        }
    }

    if (brush_indices.empty())
    {
        CG_GameMessage(LOCAL_CLIENT_0, "^1No Brushes found at origin!");
        return;
    }

    std::string brush_indices_str = "^2Disabled playerclip on brushes ";
    for (unsigned short i = 0; i < brush_indices.size(); i++) // Fixed: initialize i to 0
    {
        cm->info.brushContents[brush_indices[i]] &= ~CONTENTS_PLAYERCLIP; // Fixed: use brush_indices[i] as index
        brush_indices_str += std::to_string(static_cast<unsigned long long>(brush_indices[i])) +
                             (i < brush_indices.size() - 1 ? ", " : "");
    }
    CG_GameMessage(LOCAL_CLIENT_0, brush_indices_str.c_str());
}

namespace
{
TakenFunction g_taken[] = {
    {GSC_TOKEN_CMDEXEC, GScr_CmdExec, "cmdexec", 0, false},
    {GSC_TOKEN_REPLACEFUNC, GScr_ReplaceFunc, "replacefunc", 0, false},
};
unsigned int g_takenRefusals = 0;

// Registers the functions of g_taken, each only over an empty retail function.
void RegisterTakenFunctions()
{
    for (unsigned int i = 0; i < ARRAYSIZE(g_taken); ++i)
    {
        TakenFunction &f = g_taken[i];
        const int ours = reinterpret_cast<int>(f.function);
        const int current = SCRIPT_FUNCTIONS[f.token - 1];
        if (current != ours)
        {
            uint32_t *const code = reinterpret_cast<uint32_t *>(current);
            if (!code || !MmIsAddressValid(code) || *code != CODE_RETURN)
            {
                if (g_takenRefusals++ < ARRAYSIZE(g_taken))
                    codxe_log::Print("[codxe][IW5][GSC] %s refused: script function %X is not an empty function in "
                                     "this game code\n",
                                     f.name, f.token);
                continue;
            }
            f.original = current;
            f.taken = true;
        }
        Scr_RegisterFunction(ours, 0, f.token);
    }
}

void ReleaseTakenFunctions()
{
    for (unsigned int i = 0; i < ARRAYSIZE(g_taken); ++i)
    {
        TakenFunction &f = g_taken[i];
        if (f.taken && MmIsAddressValid(&SCRIPT_FUNCTIONS[f.token - 1]) &&
            SCRIPT_FUNCTIONS[f.token - 1] == reinterpret_cast<int>(f.function))
            SCRIPT_FUNCTIONS[f.token - 1] = f.original;
        f.taken = false;
    }
}
} // namespace

Detour PlayerCmd_GetViewmodel_Detour;
Detour Scr_GetFunction_Detour;

unsigned int Scr_GetFunction_Hook(const char **pName, int *type)
{
    const unsigned int result = Scr_GetFunction_Detour.GetOriginal<decltype(Scr_GetFunction)>()(pName, type);

    if (!pName)
    {
        CloseAllScriptFiles();
        ResetBotState();
        // The scripts are about to be loaded again: positions noted for the last map mean nothing now.
        ReplaceFuncReset("the script load");
        ScriptEntryWatchLoad();
        ScriptProfileScriptsReloading();
        // Retail registers addtestclient (0xEE), but its implementation is empty.
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_AddTestClient), 0, 0xEE);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_OpenFile), 0, GSC_TOKEN_OPENFILE);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_CloseFile), 0, GSC_TOKEN_CLOSEFILE);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_WriteLine), 0, GSC_TOKEN_FPRINTLN);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_ReadLine), 0, GSC_TOKEN_FREADLN);
        RegisterTakenFunctions();
    }

    return result;
}

namespace
{
static const gsc::Entry<BuiltinMethod> methods[] = {
    {"setclientflags", PlayerCmd_SetClientFlags, BUILTIN_ANY},
    {"getclientflags", PlayerCmd_GetClientFlags, BUILTIN_ANY},
    {"setentityflags", PlayerCmd_SetEntityFlags, BUILTIN_ANY},
    {"getentityflags", PlayerCmd_GetEntityFlags, BUILTIN_ANY},
    {"disablebrushcollisionatorigin", DisableBrushCollisionAtOrigin, BUILTIN_ANY},
    {"botaction", PlayerCmd_BotAction, BUILTIN_ANY},
    {"botstop", PlayerCmd_BotStop, BUILTIN_ANY},
    {"botmovement", PlayerCmd_BotMovement, BUILTIN_ANY},
    {"botmeleeparams", PlayerCmd_BotMeleeParams, BUILTIN_ANY},
    {"botremoteangles", PlayerCmd_BotRemoteAngles, BUILTIN_ANY},
    {"botangles", PlayerCmd_BotAngles, BUILTIN_ANY},
    {"botnative", PlayerCmd_BotNative, BUILTIN_ANY},
    {"botcandidates", PlayerCmd_BotCandidates, BUILTIN_ANY},
    {"botlookat", PlayerCmd_BotLookAt, BUILTIN_ANY},
    {"botcansee", PlayerCmd_BotCanSee, BUILTIN_ANY},
};
} // namespace

void PlayerCmd_GetViewmodel_Hook(scr_entref_t entref)
{
    if (Scr_GetNumParam() > 0)
    {
        const char *selector = Scr_GetString(0);
        const gsc::Entry<BuiltinMethod> *method = gsc::Find(selector, methods);
        if (method)
        {
            method->actionFunc(entref);
            return;
        }
    }

    PlayerCmd_GetViewmodel_Detour.GetOriginal<PlayerCmd_GetViewmodel_t>()(entref);
}

GSC::GSC()
{
    g_baseFileLines = 0;
    g_callerCode = -1;
    Scr_GetFunction_Detour = Detour(Scr_GetFunction, Scr_GetFunction_Hook);
    Scr_GetFunction_Detour.Install();

    PlayerCmd_GetViewmodel_Detour = Detour(PlayerCmd_GetViewmodel, PlayerCmd_GetViewmodel_Hook);
    PlayerCmd_GetViewmodel_Detour.Install();
}

void GSC::OnVMShutdown(bool)
{
    ReplaceFuncReset("the script shutdown");
    ScriptProfileScriptsReloading();
}

GSC::~GSC()
{
    CloseAllScriptFiles();
    ReplaceFuncReset("teardown");
    ScriptEntryWatchClear();
    ReleaseTakenFunctions();
    PlayerCmd_GetViewmodel_Detour.Remove();
    Scr_GetFunction_Detour.Remove();
}
} // namespace mp
} // namespace iw5
