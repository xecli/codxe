#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
class GSC : public Module
{
  public:
    GSC();
    ~GSC();

    // The game has shut its scripts down (map end, fast restart): what scripts changed for the map is undone.
    static void OnVMShutdown(bool freeScripts);
};
} // namespace mp
} // namespace iw5
