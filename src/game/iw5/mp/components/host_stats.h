#pragma once

namespace iw5
{
namespace mp
{
// Called after each game frame (server thread). Has the server send the killstreak part of each player's player data
// again, so the d-pad pictures of a console whose own copy fell behind (the host's, in a Private Match) follow it.
void PlayerDataResendFrame(int levelTime);
} // namespace mp
} // namespace iw5
