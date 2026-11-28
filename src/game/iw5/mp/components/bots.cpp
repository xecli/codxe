#include "pch.h"
#include "bots.h"
#include "devtools.h"
#include "common/log.h"
#include <math.h>

namespace iw5
{
namespace mp
{
namespace
{
const int IW5_MAX_CLIENTS = 18;
// botnative(): 1 botcandidates and botlookat; 2 and botcansee.
const int BOT_NATIVE_VERSION = 2;
// The content masks sighttracepassed and bullettrace use when their third parameter (hit characters) is 0.
const int SIGHT_TRACE_MASK = 8394755;
const int BULLET_TRACE_MASK = 8415281;
const int MAX_GENTITIES = 2048;
const unsigned short ENTITYNUM_NONE = 2047;
// client_t state: 0 free, 1 zombie (dropped, waiting for sv_zombietime), 2 to 5 connecting to active.
const int CLIENT_ZOMBIE = 1;

#define IW5_ANGLE2SHORT(x) ((int)((x) * 65536.0f / 360.0f) & USHRT_MAX)

enum CmdButton
{
    CMD_BUTTON_ATTACK = 1 << 0,
    CMD_BUTTON_SPRINT = 1 << 1,
    CMD_BUTTON_MELEE = 1 << 2,
    CMD_BUTTON_ACTIVATE = 1 << 3,
    CMD_BUTTON_RELOAD = 1 << 4,
    CMD_BUTTON_USE_RELOAD = 1 << 5,
    CMD_BUTTON_LEAN_LEFT = 1 << 6,
    CMD_BUTTON_LEAN_RIGHT = 1 << 7,
    CMD_BUTTON_PRONE = 1 << 8,
    CMD_BUTTON_CROUCH = 1 << 9,
    CMD_BUTTON_UP = 1 << 10,
    CMD_BUTTON_ADS = 1 << 11,
    CMD_BUTTON_BREATH = 1 << 13,
    CMD_BUTTON_FRAG = 1 << 14,
    CMD_BUTTON_OFFHAND_SECONDARY = 1 << 15,
    CMD_BUTTON_THROW = 1 << 19,
    CMD_BUTTON_REMOTE = 1 << 20,
};

struct BotMovementInfo
{
    bool active;
    int buttons;
    Weapon weapon;
    bool hasMove;
    char forwardMove;
    char rightMove;
    bool hasAngles;
    float angles[3];
    bool hasRemoteAngles;
    char remoteAngles[2];
    unsigned short meleeChargeEnt;
    unsigned char meleeChargeDist;
    // botlookat: steps of the look left after the first, taken one per server frame after the bot's think.
    int lookLeft;
    float lookDelta[2];
};

struct BotAction
{
    const char *name;
    int button;
};

BotMovementInfo g_botai[IW5_MAX_CLIENTS];
dvar_t *sv_maxClients = nullptr;
unsigned int g_botPort = 0;

Detour G_SelectWeapon_Detour;

int *G_SelectWeapon_Hook(int clientNum, Weapon weapon)
{
    if (clientNum >= 0 && clientNum < IW5_MAX_CLIENTS)
        g_botai[clientNum].weapon = weapon;

    return G_SelectWeapon_Detour.GetOriginal<G_SelectWeapon_t>()(clientNum, weapon);
}

const BotAction BOT_ACTIONS[] = {
    {"gostand", CMD_BUTTON_UP},
    {"gocrouch", CMD_BUTTON_CROUCH},
    {"goprone", CMD_BUTTON_PRONE},
    {"fire", CMD_BUTTON_ATTACK},
    {"attack", CMD_BUTTON_ATTACK},
    {"melee", CMD_BUTTON_MELEE},
    {"frag", CMD_BUTTON_FRAG},
    {"smoke", CMD_BUTTON_OFFHAND_SECONDARY},
    {"reload", CMD_BUTTON_RELOAD},
    {"sprint", CMD_BUTTON_SPRINT},
    {"leanleft", CMD_BUTTON_LEAN_LEFT},
    {"leanright", CMD_BUTTON_LEAN_RIGHT},
    {"ads", CMD_BUTTON_ADS | CMD_BUTTON_THROW},
    {"speed_throw", CMD_BUTTON_ADS | CMD_BUTTON_THROW},
    {"holdbreath", CMD_BUTTON_BREATH},
    {"usereload", CMD_BUTTON_USE_RELOAD},
    {"activate", CMD_BUTTON_ACTIVATE},
    {"use", CMD_BUTTON_ACTIVATE},
    {"remote", CMD_BUTTON_REMOTE},
    {"crouch", CMD_BUTTON_CROUCH},
    {"prone", CMD_BUTTON_PRONE},
};

const float BOT_PI = 3.14159265358979323846f;

// The script functions angleclamp180, anglestoforward and vectortoangles.
float AngleClamp180(float angle)
{
    angle = fmodf(angle, 360.0f);
    if (angle > 180.0f)
        angle -= 360.0f;
    else if (angle <= -180.0f)
        angle += 360.0f;
    return angle;
}

void AnglesToForward(const float *angles, float *forward)
{
    const float pitch = angles[0] * (BOT_PI / 180.0f);
    const float yaw = angles[1] * (BOT_PI / 180.0f);
    const float cp = cosf(pitch);
    forward[0] = cp * cosf(yaw);
    forward[1] = cp * sinf(yaw);
    forward[2] = -sinf(pitch);
}

void VectorToAngles(const float *vec, float *angles)
{
    float yaw;
    float pitch;
    if (vec[0] == 0.0f && vec[1] == 0.0f)
    {
        yaw = 0.0f;
        pitch = vec[2] > 0.0f ? 90.0f : 270.0f;
    }
    else
    {
        yaw = atan2f(vec[1], vec[0]) * (180.0f / BOT_PI);
        if (yaw < 0.0f)
            yaw += 360.0f;
        const float forward = sqrtf(vec[0] * vec[0] + vec[1] * vec[1]);
        pitch = atan2f(vec[2], forward) * (180.0f / BOT_PI);
        if (pitch < 0.0f)
            pitch += 360.0f;
    }
    angles[0] = -pitch;
    angles[1] = yaw;
    angles[2] = 0.0f;
}

char ClampMove(int value)
{
    if (value < -SCHAR_MAX)
        return -SCHAR_MAX;
    if (value > SCHAR_MAX)
        return SCHAR_MAX;
    return static_cast<char>(value);
}

unsigned char ClampByte(int value)
{
    if (value < 0)
        return 0;
    if (value > UCHAR_MAX)
        return UCHAR_MAX;
    return static_cast<unsigned char>(value);
}

unsigned short ClampEntityNum(int value)
{
    if (value < 0 || value > ENTITYNUM_NONE)
        return ENTITYNUM_NONE;
    return static_cast<unsigned short>(value);
}

int GetMaxClients()
{
    if (!sv_maxClients)
        sv_maxClients = Dvar_FindMalleableVar("sv_maxclients");

    if (!sv_maxClients)
        return 0;

    const int maxClients = sv_maxClients->current.integer;
    return maxClients < IW5_MAX_CLIENTS ? maxClients : IW5_MAX_CLIENTS;
}

BotMovementInfo *GetBotInfo(scr_entref_t entref)
{
    if (entref.classnum != 0 || entref.entnum >= IW5_MAX_CLIENTS || !g_entities[entref.entnum].client)
    {
        Scr_ErrorInternal();
        return nullptr;
    }

    return &g_botai[entref.entnum];
}

// Clan tags for bots: the active mod's scriptdata/clantags.txt (a base mod's when the active mod has none), one tag a
// line, read once at the first addtestclient of the launch. Lines starting with # are notes; "# percent <n>" sets
// how many bots in a hundred get a tag (75 when the file does not say). The server keeps four characters of a tag
// (SV_UserinfoChanged, 0x822C0ED8: I_strncpyz of clanAbbrev, 5); the game's clan tag check (0x823004E0) refuses
// ^ { } @ ?, and a userinfo value cannot hold \ " ;.
const int MAX_CLAN_TAGS = 512;
const int CLAN_TAG_CHARS = 4;
char g_clanTags[MAX_CLAN_TAGS][CLAN_TAG_CHARS + 1];
int g_clanTagCount = 0;
int g_clanTagPercent = 75;
bool g_clanTagsRead = false;
char g_clanTagFile[16 * 1024];

// Copies the characters a userinfo value may hold (and, for a clan tag, the ones the game allows in a tag).
int CopyUserinfoValue(char *dest, int destSize, const char *src, bool clanTag)
{
    int length = 0;
    for (int i = 0; src[i] && length < destSize - 1; ++i)
    {
        const unsigned char character = static_cast<unsigned char>(src[i]);
        if (character < 0x20 || character == '\\' || character == '"' || character == ';')
            continue;
        if (clanTag && (character > 0x7E || character == '^' || character == '{' || character == '}' ||
                        character == '@' || character == '?'))
            continue;
        dest[length++] = src[i];
    }

    dest[length] = '\0';
    return length;
}

void ReadClanTags()
{
    g_clanTagsRead = true;
    const char *relative = "scriptdata/clantags.txt";
    const std::string path =
        Config::GetBaseModCount() ? Config::ResolveModFile(relative) : Config::ResolveModPath(relative);
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;

    DWORD size = 0;
    const BOOL read = ReadFile(file, g_clanTagFile, sizeof(g_clanTagFile) - 1, &size, nullptr);
    CloseHandle(file);
    if (!read)
        return;

    g_clanTagFile[size] = '\0';
    for (char *line = g_clanTagFile; *line && g_clanTagCount < MAX_CLAN_TAGS;)
    {
        char *end = line;
        while (*end && *end != '\n')
            ++end;
        const char next = *end;
        *end = '\0';
        if (end > line && end[-1] == '\r')
            end[-1] = '\0';

        char *tag = g_clanTags[g_clanTagCount];
        if (line[0] == '#')
        {
            if (!strncmp(line, "# percent ", 10))
            {
                const int percent = atoi(line + 10);
                g_clanTagPercent = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
            }
        }
        else if (CopyUserinfoValue(tag, CLAN_TAG_CHARS + 1, line, true) && strspn(tag, " ") != strlen(tag))
        {
            ++g_clanTagCount;
        }

        line = next ? end + 1 : end;
    }

    codxe_log::Print("[codxe][IW5][Bots] %d clan tag(s) from %s, %d in 100 bots get one\n", g_clanTagCount,
                     path.c_str(), g_clanTagPercent);
}

// The tag of a new bot: the one the script gave (may be empty), else one from clantags.txt for g_clanTagPercent
// bots in a hundred.
const char *PickClanTag(const char *requestedTag)
{
    if (requestedTag)
        return requestedTag;

    if (!g_clanTagsRead)
        ReadClanTags();

    if (!g_clanTagCount || G_IRand(0, 100) >= g_clanTagPercent)
        return "";

    return g_clanTags[G_IRand(0, g_clanTagCount)];
}

gentity_s *AddTestClient(const char *requestedName, const char *requestedTag)
{
    client_t *clients = *svs_clients;
    const int maxClients = GetMaxClients();
    if (!clients || maxClients <= 0)
        return nullptr;

    int clientNum = 0;
    for (; clientNum < maxClients; ++clientNum)
    {
        if (clients[clientNum].header.state == CON_DISCONNECTED)
            break;
    }

    if (clientNum == maxClients)
        return nullptr;

    char botName[32];
    if (requestedName)
    {
        if (!CopyUserinfoValue(botName, sizeof(botName), requestedName, false))
            return nullptr;
    }
    else
    {
        _snprintf_s(botName, sizeof(botName), _TRUNCATE, "Bot_%d", clientNum);
    }

    char clanTag[CLAN_TAG_CHARS + 1];
    CopyUserinfoValue(clanTag, sizeof(clanTag), PickClanTag(requestedTag), true);

    const unsigned int botPort = g_botPort++;
    const int xuidHigh = G_IRand(0, INT_MAX);
    const int xuidLow = G_IRand(0, INT_MAX);
    const char *connectString =
        va("connect bot%u "
           "\"snaps\\20\\rate\\5000\\name\\%s\\clanAbbrev\\%s\\natType\\1\\protocol\\%i\\checksum\\%i\\challenge\\0"
           "\\statver\\26 3648679816\\invited\\1\\xuid\\%08x%08x\\onlineStats\\0\\migrating\\0\\qport\\%u\"",
           botPort, botName, clanTag, GetProtocolVersion(), BG_NetDataChecksum(), xuidHigh, xuidLow, botPort);

    netadr_t botAddress = {};
    botAddress.type = NA_BOT;
    botAddress.port = static_cast<unsigned short>(botPort);
    // IW5 ignores the port when comparing non-IP addresses. Give each bot a
    // distinct localNetID so Party_FindFirstMemberAtAddr does not treat every
    // NA_BOT connection as the first bot reconnecting.
    botAddress.localNetID = static_cast<netsrc_t>(NS_INVALID_NETSRC + clientNum + 1);

    LARGE_INTEGER t0, t1, t2, t3;
    QueryPerformanceCounter(&t0);
    SV_Cmd_TokenizeString(connectString);
    SV_DirectConnect(botAddress);
    SV_Cmd_EndTokenizedString();
    QueryPerformanceCounter(&t1);

    client_t *client = &clients[clientNum];
    if (client->header.state == CON_DISCONNECTED || !client->gentity)
        return nullptr;

    client->scriptId = 1023;
    client->bIsTestClient = 1;
    client->gentity->s.number = clientNum;

    // The game state is built and sent as for a player, and the bot enters the world at once. Leaving the game state
    // out for a bot would need a copy of its other work (the state change, the game state message number, the
    // stats check, the netchan sequence, the per-frame archive), and the script that calls addtestclient uses the
    // entity at once, so entering a frame later would change what scripts see. The join's parts are measured
    // instead (the server's ten-second log line) to decide.
    usercmd_s cmd = {};
    SV_SendClientGameState(client);
    QueryPerformanceCounter(&t2);
    SV_ClientEnterWorld(client, &cmd);
    QueryPerformanceCounter(&t3);
    ServerStatsNoteBotJoin(t1.QuadPart - t0.QuadPart, t2.QuadPart - t1.QuadPart, t3.QuadPart - t2.QuadPart);

    ZeroMemory(&g_botai[clientNum], sizeof(g_botai[clientNum]));
    g_botai[clientNum].meleeChargeEnt = ENTITYNUM_NONE;
    return client->gentity;
}

Detour SV_ClientThink_Detour;
Detour SV_CalcPings_Detour;

void SV_ClientThink_Hook(client_t *client, usercmd_s *cmd)
{
    // IW5's normal SV_UpdateBots path builds its usercmd inline, so SV_BotUserMove is not a reliable control seam.
    client_t *clients = *svs_clients;
    if (!client || !cmd || !clients)
    {
        SV_ClientThink_Detour.GetOriginal<decltype(SV_ClientThink)>()(client, cmd);
        return;
    }

    const int clientNum = client - clients;
    if (clientNum < 0 || clientNum >= GetMaxClients() || client->header.netchan.remoteAddress.type != NA_BOT)
    {
        SV_ClientThink_Detour.GetOriginal<decltype(SV_ClientThink)>()(client, cmd);
        return;
    }

    // A kicked test client is a zombie (state 1) until SV_CheckTimeouts (0x822CE878) frees its slot, sv_zombietime
    // after its last packet time. SV_UpdateBots (0x822CF150) still runs a think for it (it only asks for a used slot
    // and an entity), so refreshing the packet time here kept the slot taken for good: kicked bots stayed counted and
    // new ones found no free slot. A zombie gets the stock think only.
    if (client->header.state == CLIENT_ZOMBIE && CodxeSwitchOn(SWITCH_BOT_FREE_SLOTS))
    {
        SV_ClientThink_Detour.GetOriginal<decltype(SV_ClientThink)>()(client, cmd);
        return;
    }

    // Test clients do not send network packets back to the server, so they
    // never acknowledge reliable server commands through the normal path.
    client->reliableAcknowledge = client->reliableSequence;
    client->lastPacketTime = cmd->serverTime;
    if (!g_botai[clientNum].active)
    {
        SV_ClientThink_Detour.GetOriginal<decltype(SV_ClientThink)>()(client, cmd);
        return;
    }

    const BotMovementInfo &bot = g_botai[clientNum];
    const playerState_s &ps = level->clients[clientNum].ps;

    usercmd_s botCmd = {};
    botCmd.serverTime = cmd->serverTime;
    botCmd.buttons = bot.buttons;
    // Preserve pending scripted selections; playerState lags behind G_SelectWeapon during weapon switches.
    botCmd.weapon = bot.weapon.data != 0 ? bot.weapon : ps.weapCommon.weapon;
    botCmd.offHand = ps.weapCommon.offHand;
    botCmd.forwardmove = bot.hasMove ? bot.forwardMove : 0;
    botCmd.rightmove = bot.hasMove ? bot.rightMove : 0;
    botCmd.meleeChargeEnt = bot.meleeChargeEnt;
    botCmd.meleeChargeDist = bot.meleeChargeDist;

    if (bot.hasAngles)
    {
        for (int i = 0; i < 3; ++i)
            botCmd.angles[i] = IW5_ANGLE2SHORT(bot.angles[i] - ps.delta_angles[i]);
    }

    if (bot.hasRemoteAngles)
    {
        botCmd.remoteControlAngles[0] = bot.remoteAngles[0];
        botCmd.remoteControlAngles[1] = bot.remoteAngles[1];
    }

    SV_ClientThink_Detour.GetOriginal<decltype(SV_ClientThink)>()(client, &botCmd);

    // botlookat: the next step of the look is set after this think, so it is used by the next frame's think, the
    // frame in which Bot Warfare's look thread set it from script. A dead bot drops the look (its thread ended on
    // death).
    BotMovementInfo &look = g_botai[clientNum];
    if (look.lookLeft > 0)
    {
        const gentity_s &ent = g_entities[clientNum];
        if (ent.health <= 0 || !ent.client || ent.client->sess.sessionState != SESS_STATE_PLAYING)
        {
            look.lookLeft = 0;
        }
        else
        {
            look.angles[0] = AngleClamp180(look.angles[0] + look.lookDelta[0]);
            look.angles[1] = AngleClamp180(look.angles[1] + look.lookDelta[1]);
            look.angles[2] = 0.0f;
            --look.lookLeft;
        }
    }
}

void SV_CalcPings_Hook()
{
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    SV_CalcPings_Detour.GetOriginal<decltype(SV_CalcPings)>()();
    QueryPerformanceCounter(&t1);
    ServerStatsNotePings(t1.QuadPart - t0.QuadPart);

    client_t *clients = *svs_clients;
    const int maxClients = GetMaxClients();
    if (!clients)
        return;

    for (int i = 0; i < maxClients; ++i)
    {
        if (clients[i].header.netchan.remoteAddress.type == NA_BOT)
            clients[i].ping = 0;
    }
}
} // namespace

void ResetBotState()
{
    ZeroMemory(g_botai, sizeof(g_botai));
    for (int i = 0; i < IW5_MAX_CLIENTS; ++i)
        g_botai[i].meleeChargeEnt = ENTITYNUM_NONE;
}

// addtestclient([name[, clantag]]): without a clan tag the bot may get one from the mod's scriptdata/clantags.txt.
void GScr_AddTestClient()
{
    if (Scr_GetNumParam() > 2)
    {
        Scr_ErrorInternal();
        return;
    }

    const char *name = Scr_GetNumParam() >= 1 ? Scr_GetString(0) : nullptr;
    const char *clanTag = Scr_GetNumParam() == 2 ? Scr_GetString(1) : nullptr;
    gentity_s *entity = AddTestClient(name, clanTag);
    if (entity)
        Scr_AddEntityNum(entity->s.number, 0);
}

void PlayerCmd_BotAction(scr_entref_t entref)
{
    // Parameter 0 is the selector consumed by the getviewmodel trampoline.
    BotMovementInfo *bot = GetBotInfo(entref);
    if (!bot || Scr_GetNumParam() != 2)
    {
        Scr_ErrorInternal();
        return;
    }

    const char *action = Scr_GetString(1);
    if (!action || (action[0] != '+' && action[0] != '-'))
    {
        Scr_ErrorInternal();
        return;
    }

    for (size_t i = 0; i < ARRAYSIZE(BOT_ACTIONS); ++i)
    {
        if (_stricmp(&action[1], BOT_ACTIONS[i].name) == 0)
        {
            if (action[0] == '+')
                bot->buttons |= BOT_ACTIONS[i].button;
            else
                bot->buttons &= ~BOT_ACTIONS[i].button;

            bot->active = true;
            return;
        }
    }

    Scr_ErrorInternal();
}

void PlayerCmd_BotStop(scr_entref_t entref)
{
    BotMovementInfo *bot = GetBotInfo(entref);
    if (!bot || Scr_GetNumParam() != 1)
    {
        Scr_ErrorInternal();
        return;
    }

    bot->buttons = 0;
    bot->active = true;
    bot->lookLeft = 0;
    bot->hasMove = false;
    bot->hasRemoteAngles = false;
    bot->meleeChargeEnt = ENTITYNUM_NONE;
    bot->meleeChargeDist = 0;

    const playerState_s &ps = level->clients[entref.entnum].ps;
    for (int i = 0; i < 3; ++i)
        bot->angles[i] = ps.viewangles[i];

    bot->weapon = ps.weapCommon.weapon;
}

void PlayerCmd_BotMovement(scr_entref_t entref)
{
    BotMovementInfo *bot = GetBotInfo(entref);
    if (!bot || Scr_GetNumParam() != 3)
    {
        Scr_ErrorInternal();
        return;
    }

    const int forwardMove = Scr_GetInt(1);
    const int rightMove = Scr_GetInt(2);

    bot->forwardMove = ClampMove(forwardMove);
    bot->rightMove = ClampMove(rightMove);
    bot->active = true;
    bot->hasMove = true;
}

void PlayerCmd_BotMeleeParams(scr_entref_t entref)
{
    BotMovementInfo *bot = GetBotInfo(entref);
    if (!bot || Scr_GetNumParam() != 3)
    {
        Scr_ErrorInternal();
        return;
    }

    bot->meleeChargeEnt = ClampEntityNum(Scr_GetInt(1));
    bot->meleeChargeDist = ClampByte(static_cast<int>(Scr_GetFloat(2)));
    bot->active = true;
}

void PlayerCmd_BotRemoteAngles(scr_entref_t entref)
{
    BotMovementInfo *bot = GetBotInfo(entref);
    if (!bot || Scr_GetNumParam() != 3)
    {
        Scr_ErrorInternal();
        return;
    }

    bot->remoteAngles[0] = ClampMove(static_cast<int>(Scr_GetFloat(1)));
    bot->remoteAngles[1] = ClampMove(static_cast<int>(Scr_GetFloat(2)));
    bot->active = true;
    bot->hasRemoteAngles = true;
}

void PlayerCmd_BotAngles(scr_entref_t entref)
{
    BotMovementInfo *bot = GetBotInfo(entref);
    if (!bot || Scr_GetNumParam() != 4)
    {
        Scr_ErrorInternal();
        return;
    }

    for (int i = 0; i < 3; ++i)
        bot->angles[i] = Scr_GetFloat(i + 1);

    // A new look ends the steps of the last botlookat, as a new look thread ended the last one in Bot Warfare.
    bot->lookLeft = 0;
    bot->active = true;
    bot->hasAngles = true;
}

// botnative(): the version of the native bot methods below (botcandidates, botlookat). On a CodXe without them the
// selector reaches the stock getviewmodel, which returns a string.
void PlayerCmd_BotNative(scr_entref_t entref)
{
    if (!GetBotInfo(entref))
        return;

    Scr_AddInt(BOT_NATIVE_VERSION);
}

// botcandidates(fov): the players a bot's target search has to look at besides the ones it already tracks: every
// other player in use, playing and alive whose origin is inside the bot's view cone, the test of Bot Warfare's
// target_loop: getconedot(player.origin, self.origin, self getplayerangles()) >= fov, that is the dot product of the
// direction from the bot's origin to the player's origin (normalized) and the forward vector of the bot's view
// angles. Returns an array of player entities in client number order. The team, smoke, distance and trace tests,
// and the targets the bot already tracks, stay in the script.
void PlayerCmd_BotCandidates(scr_entref_t entref)
{
    if (!GetBotInfo(entref) || Scr_GetNumParam() != 2)
    {
        Scr_ErrorInternal();
        return;
    }

    const float fov = Scr_GetFloat(1);
    const gentity_s &self = g_entities[entref.entnum];
    float forward[3];
    AnglesToForward(self.client->ps.viewangles, forward);

    Scr_MakeArray();
    const int maxClients = GetMaxClients();
    for (int i = 0; i < maxClients; ++i)
    {
        if (i == entref.entnum)
            continue;

        const gentity_s &other = g_entities[i];
        if (!other.r.isInUse || !other.client || other.health <= 0 ||
            other.client->sess.sessionState != SESS_STATE_PLAYING)
            continue;

        float dir[3];
        for (int k = 0; k < 3; ++k)
            dir[k] = other.r.currentOrigin[k] - self.r.currentOrigin[k];

        const float length = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        float dot = 0.0f;
        if (length > 0.0f)
            dot = (dir[0] * forward[0] + dir[1] * forward[1] + dir[2] * forward[2]) / length;

        if (dot < fov)
            continue;

        Scr_AddEntityNum(i, 0);
        Scr_AddArray();
    }
}

// botcansee(eye, entnum, tag, ...): 1 when any of the tags of the entity can be seen from eye, else 0. For each tag in
// order, what Bot Warfare's checkTraceForBone does with the script functions (sight trace first, as the port's
// port_checktraceforbone): the tag's world origin (gettagorigin: G_EntHasDObj, G_DObjGetWorldTagMatrix; a missing tag
// counts as not seen), sighttracepassed( eye, origin, 0, undefined ) and then bullettrace( eye, origin, 0, undefined ),
// seen when its fraction is 1 or its surface is glass. Stops at the first tag seen. One call per player instead of a
// script call, a tag lookup, two traces and a result array per tag.
void PlayerCmd_BotCanSee(scr_entref_t entref)
{
    const unsigned int params = Scr_GetNumParam();
    if (!GetBotInfo(entref) || params < 4)
    {
        Scr_ErrorInternal();
        return;
    }

    float eye[3];
    Scr_GetVector(1, eye);
    const int entnum = Scr_GetInt(2);
    if (entnum < 0 || entnum >= MAX_GENTITIES || !g_entities[entnum].r.isInUse)
    {
        Scr_AddInt(0);
        return;
    }

    gentity_s *ent = &g_entities[entnum];
    for (unsigned int i = 3; i < params; ++i)
    {
        const unsigned int tag = Scr_GetConstString(i);
        float matrix[12];
        if (!G_EntHasDObj(ent) || !G_DObjGetWorldTagMatrix(ent, tag, matrix))
            continue;

        const float *origin = &matrix[9];
        int hit = 0;
        G_SightTrace(&hit, eye, origin, ENTITYNUM_NONE, ENTITYNUM_NONE, SIGHT_TRACE_MASK);
        if (hit)
            continue;

        __declspec(align(16)) unsigned char trace[128] = {};
        G_LocationalTrace(trace, eye, origin, ENTITYNUM_NONE, BULLET_TRACE_MASK, nullptr);
        const float fraction = *reinterpret_cast<const float *>(&trace[0]);
        const int surfaceType = (*reinterpret_cast<const int *>(&trace[16]) >> 20) & 0x1F;
        if (fraction >= 1.0f || !strcmp(BG_GetSurfaceTypeName(surfaceType), "glass"))
        {
            Scr_AddInt(1);
            return;
        }
    }

    Scr_AddInt(0);
}

// botlookat(target, time, eye[, target_velocity]): Bot Warfare's bot_lookat without its thread. Turns the view
// toward target in int(time * 20) equal steps (at least one), one per server frame: the first now, the others after
// the bot's next thinks (SV_ClientThink_Hook). eye is where the bot looks from (Bot Warfare: geteye, or the tag of
// the remote UAV); with target_velocity the eye (by the bot's own velocity) and the target are moved ahead by the
// time of the steps after the first, as bot_lookat does when asked to predict. The maths of bot_lookat:
// angles = vectortoangles(target - eye - anglestoforward(view)), the pitch and yaw differences to the view angles
// (angleclamp180) divided by the steps. The third person camera offset is not added: the script calls bot_lookat
// in that case.
void PlayerCmd_BotLookAt(scr_entref_t entref)
{
    BotMovementInfo *bot = GetBotInfo(entref);
    const unsigned int params = Scr_GetNumParam();
    if (!bot || (params != 4 && params != 5))
    {
        Scr_ErrorInternal();
        return;
    }

    float target[3];
    float eye[3];
    Scr_GetVector(1, target);
    const float time = Scr_GetFloat(2);
    Scr_GetVector(3, eye);

    int steps = static_cast<int>(time * 20.0f);
    if (steps < 1)
        steps = 1;

    const playerState_s &ps = g_entities[entref.entnum].client->ps;
    if (params == 5)
    {
        float velocity[3];
        Scr_GetVector(4, velocity);
        const float ahead = 0.05f * static_cast<float>(steps - 1);
        for (int k = 0; k < 3; ++k)
        {
            eye[k] += ps.velocity[k] * ahead;
            target[k] += velocity[k] * ahead;
        }
    }

    const float view[3] = {ps.viewangles[0], ps.viewangles[1], ps.viewangles[2]};
    float forward[3];
    AnglesToForward(view, forward);

    float dir[3];
    for (int k = 0; k < 3; ++k)
        dir[k] = target[k] - eye[k] - forward[k];

    float wanted[3];
    VectorToAngles(dir, wanted);
    const float pitchStep = AngleClamp180(wanted[0] - view[0]) / static_cast<float>(steps);
    const float yawStep = AngleClamp180(wanted[1] - view[1]) / static_cast<float>(steps);

    bot->angles[0] = AngleClamp180(view[0] + pitchStep);
    bot->angles[1] = AngleClamp180(view[1] + yawStep);
    bot->angles[2] = 0.0f;
    bot->lookDelta[0] = pitchStep;
    bot->lookDelta[1] = yawStep;
    bot->lookLeft = steps - 1;
    bot->active = true;
    bot->hasAngles = true;
}

Bots::Bots()
{
    ResetBotState();
    G_SelectWeapon_Detour = Detour(G_SelectWeapon, G_SelectWeapon_Hook);
    G_SelectWeapon_Detour.Install();

    SV_ClientThink_Detour = Detour(SV_ClientThink, SV_ClientThink_Hook);
    SV_ClientThink_Detour.Install();

    // Test clients have no ping samples, so replace the stock 999 ping to show full connection bars.
    SV_CalcPings_Detour = Detour(SV_CalcPings, SV_CalcPings_Hook);
    SV_CalcPings_Detour.Install();
}

Bots::~Bots()
{
    G_SelectWeapon_Detour.Remove();
    SV_ClientThink_Detour.Remove();
    SV_CalcPings_Detour.Remove();
    ResetBotState();
}
} // namespace mp
} // namespace iw5
