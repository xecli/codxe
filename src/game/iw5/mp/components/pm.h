#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
class PlayerMovement : public Module
{
  public:
    PlayerMovement();
    ~PlayerMovement();

    static void OnDvarInit();
};

// Once per drawn frame (first view, main thread): turns bounces on or off from sv_enableBounces and
// sv_allAnglesBounces, never in a public Xbox LIVE match.
void PlayerMovementFrame();
} // namespace mp
} // namespace iw5
