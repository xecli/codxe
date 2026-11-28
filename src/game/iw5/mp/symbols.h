#pragma once
#include "structs.h"

namespace iw5
{
namespace mp
{
// Global variables

static auto cm = reinterpret_cast<clipMap_t *>(0x82FFBE00);

static auto g_assetNames = reinterpret_cast<const char **>(0x825A36A8);
static auto g_zones_0 = reinterpret_cast<XZone *>(0x82C23E24);

// The file the fastfile reader is working on, its stream state, and the word the game sets to 1
// before every decoder setup.
static auto g_load_file = reinterpret_cast<DBFile **>(0x8288F780);
static auto g_load_stream = reinterpret_cast<void *>(0x8288F7B0);
static auto g_fastfile_decoder_mode = reinterpret_cast<int *>(0x825A3968);

static auto g_clients = reinterpret_cast<gclient_s *>(0x82F99580);
static auto g_entities = reinterpret_cast<gentity_s *>(0x82DCCC80);

static auto level = reinterpret_cast<level_locals_t *>(0x82FDA080);

static auto sharedUiInfo = reinterpret_cast<sharedUiInfo_t *>(0x836EE5B0);

static auto svs_numclients = reinterpret_cast<int *>(0x836C630C);
static auto svs_clients = reinterpret_cast<client_t **>(0x836C6310);

// Function pointers

static auto CG_GameMessage = reinterpret_cast<CG_GameMessage_t>(0x82127BF8);

// Appends text to the local client's command buffer (critical section 26, "pN " prefix selects the client).
static auto Cbuf_AddText = reinterpret_cast<Cbuf_AddText_t>(0x82287F68);

static auto CL_ConsolePrint = reinterpret_cast<CL_ConsolePrint_t>(0x82168BB8);
static auto CL_RegisterFont = reinterpret_cast<CL_RegisterFont_t>(0x82174F88);

static auto Com_InitDvars = reinterpret_cast<Com_InitDvars_t>(0x8229FD90);

static auto DB_BeginFastfileRead = reinterpret_cast<DB_BeginFastfileRead_t>(0x821AD040);
static auto DB_InitFastfileDecoder = reinterpret_cast<DB_InitFastfileDecoder_t>(0x821ABEC0);
static auto DB_FindXAssetEntry = reinterpret_cast<DB_FindXAssetEntry_t>(0x821EE920);
static auto DB_FindXAssetHeader = reinterpret_cast<DB_FindXAssetHeader_t>(0x821EEBF0);
static auto DB_GetXAssetName = reinterpret_cast<DB_GetXAssetName_t>(0x821AB560);
static auto DB_LinkXAssetEntry = reinterpret_cast<DB_LinkXAssetEntry_t>(0x821EF3F0);
static auto DB_IsXAssetDefault = reinterpret_cast<DB_IsXAssetDefault_t>(0x821EEEB0);

static auto GameCreateFileA = reinterpret_cast<GameCreateFileA_t>(0x824ED080);

static auto Dvar_FindMalleableVar = reinterpret_cast<Dvar_FindMalleableVar_t>(0x8232E100);
static auto Dvar_RegisterBool = reinterpret_cast<Dvar_RegisterBool_t>(0x8232F4B8);
static auto Dvar_RegisterFloat = reinterpret_cast<Dvar_RegisterFloat_t>(0x8232F540);

static auto G_ShutdownGame = reinterpret_cast<G_ShutdownGame_t>(0x82244378);

static auto Jump_Start = reinterpret_cast<Jump_Start_t>(0x820DAF00);

static auto PMem_AllocFromSource_NoDebug = reinterpret_cast<PMem_AllocFromSource_NoDebug_t>(0x823335F0);

static auto Scr_AddInt = reinterpret_cast<Scr_AddInt_t>(0x822BFAB8);
static auto Scr_AddUndefined = reinterpret_cast<Scr_AddUndefined_t>(0x822BFB60);
static auto GetEntity = reinterpret_cast<GetEntity_t>(0x82251470);
static auto Scr_ErrorInternal = reinterpret_cast<Scr_ErrorInternal_t>(0x822BD368);
static auto Scr_GetInt = reinterpret_cast<Scr_GetInt_t>(0x822BEB30);
static auto Scr_GetFloat = reinterpret_cast<float (*)(unsigned int index)>(0x822BEDD8);
static auto Scr_AddEntityNum = reinterpret_cast<void (*)(int entnum, unsigned int classnum)>(0x822BFBD0);
static auto Scr_RegisterFunction = reinterpret_cast<void (*)(int func, int type, unsigned int name)>(0x822B13E8);
static auto Scr_GetFunction = reinterpret_cast<unsigned int (*)(const char **pName, int *type)>(0x822660E8);
static auto Scr_GetMethod = reinterpret_cast<Scr_GetMethod_t>(0x822661A0);
static auto Scr_GetString = reinterpret_cast<Scr_GetString_t>(0x822BF108);
static auto SL_GetString = reinterpret_cast<Sl_GetString_t>(0x822B5CC8);
static auto Scr_GetNumParam = reinterpret_cast<Scr_GetNumParam_t>(0x822BFA70);
static auto Scr_AddString = reinterpret_cast<void (*)(char *value)>(0x822BFC68);
// Vector parameter (type 4) into three floats; any other type is a script error.
static auto Scr_GetVector = reinterpret_cast<void (*)(unsigned int index, float *value)>(0x822BF2F0);
// A new empty array as the return value; Scr_AddArray moves the value pushed last into it (Scr_MakeArray, then for
// each element a Scr_Add... and Scr_AddArray).
static auto Scr_MakeArray = reinterpret_cast<void (*)()>(0x822BFE10);
static auto Scr_AddArray = reinterpret_cast<void (*)()>(0x822BFE50);
// String parameter as its canonical string number (no copy).
static auto Scr_GetConstString = reinterpret_cast<unsigned int (*)(unsigned int index)>(0x822BEED8);
// What the script functions sighttracepassed (0x82257DB8), bullettrace (0x82257AB8) and gettagorigin (0x8225D3F8) call.
// G_SightTrace: *hitNum 0 when the line is clear. G_LocationalTrace: fraction at results + 0, the surface type in bits
// 20 to 24 of the word at results + 16. G_DObjGetWorldTagMatrix: 1 and the tag's world matrix (origin at + 36), or 0;
// gettagorigin asks G_EntHasDObj first. BG_GetSurfaceTypeName: the surface type's name ("default" out of range).
static auto G_SightTrace = reinterpret_cast<void (*)(int *hitNum, const float *start, const float *end, int passEntityNum,
                                                     int passEntityNum2, int contentmask)>(0x822457E0);
static auto G_LocationalTrace = reinterpret_cast<void (*)(void *results, const float *start, const float *end,
                                                          int passEntityNum, int contentmask, unsigned char *priorityMap)>(
    0x822456D0);
static auto G_EntHasDObj = reinterpret_cast<int (*)(gentity_s *ent)>(0x822C9EE8);
static auto G_DObjGetWorldTagMatrix =
    reinterpret_cast<int (*)(gentity_s *ent, unsigned int tagName, float *matrix)>(0x8226ED50);
static auto BG_GetSurfaceTypeName = reinterpret_cast<const char *(*)(int surfaceType)>(0x8233AB38);
static auto Scr_NotifyNum =
    reinterpret_cast<void (*)(int entnum, unsigned int classnum, unsigned int stringValue, unsigned int paramcount)>(
        0x822BE548);

static auto ScrPlace_GetActivePlacement = reinterpret_cast<ScrPlace_GetActivePlacement_t>(0x821A69E8);

// Per-frame screen draw on the main thread, in menus, loading screens and matches. Its only caller is
// 0x8217D390; it raises "SCR_DrawScreenField: bad clcState" (0x82016A68) for an unknown connection state.
static auto SCR_DrawScreenField = reinterpret_cast<SCR_DrawScreenField_t>(0x8217CF90);

// GetTickCount (KeTimeStampBundle->TickCount, 0x824F0458) minus the base taken on the first call.
static auto Sys_Milliseconds = reinterpret_cast<Sys_Milliseconds_t>(0x82363F90);

static auto PlayerCmd_GetViewmodel = reinterpret_cast<PlayerCmd_GetViewmodel_t>(0x82233538);
static auto PlayerCmd_UFO = reinterpret_cast<PlayerCmd_UFO_t>(0x82236588);

static auto va = reinterpret_cast<char *(*)(const char *format, ...)>(0x823365F0);

static auto UI_DrawBuildNumber = reinterpret_cast<UI_DrawBuildNumber_t>(0x822ECA88);
static auto UI_DrawText = reinterpret_cast<UI_DrawText_t>(0x822EC490);

// sub_821A6428: converts a virtual 640x480 rectangle in place to real pixels for the placement and alignment
// (x, y, w, h are in/out; the game's UI_DrawText calls it first, with horzAlign/vertAlign).
static auto ScrPlace_ApplyRect = reinterpret_cast<void (*)(const ScreenPlacement *scrPlace, float *x, float *y, float *w,
                                                           float *h, int horzAlign, int vertAlign)>(0x821A6428);
// sub_8241F100: queues a textured quad in real pixels (x, y, w, h, then s0, t0, s1, t1); a null color means white.
static auto R_AddCmdDrawStretchPic =
    reinterpret_cast<void (*)(float x, float y, float w, float h, float s0, float t0, float s1, float t1,
                              const float *color, Material *material)>(0x8241F100);

static auto Weapon_RocketLauncher_Fire = reinterpret_cast<Weapon_RocketLauncher_Fire_t>(0x82271710);

static auto G_IRand = reinterpret_cast<int (*)(int min, int max)>(0x8226FC80);
static auto GetProtocolVersion = reinterpret_cast<int (*)()>(0x8232A320);
static auto BG_NetDataChecksum = reinterpret_cast<int (*)()>(0x820E0B50);
static auto SV_Cmd_TokenizeString = reinterpret_cast<void (*)(const char *text)>(0x822889F0);
static auto SV_DirectConnect = reinterpret_cast<void (*)(netadr_t from)>(0x822C8AB0);
static auto SV_Cmd_EndTokenizedString = reinterpret_cast<void (*)()>(0x82288A10);
static auto SV_SendClientGameState = reinterpret_cast<void (*)(client_t *cl)>(0x822C6DD0);
static auto SV_ClientEnterWorld = reinterpret_cast<void (*)(client_t *cl, usercmd_s *cmd)>(0x822C6F50);
static auto SV_ClientThink = reinterpret_cast<void (*)(client_t *cl, usercmd_s *cmd)>(0x822C7D60);
static auto SV_CalcPings = reinterpret_cast<void (*)()>(0x822CE380);
static auto G_SelectWeapon = reinterpret_cast<G_SelectWeapon_t>(0x82272800);

static auto SV_DropClient = reinterpret_cast<SV_DropClient_t>(0x822C66A8);

} // namespace mp
} // namespace iw5
