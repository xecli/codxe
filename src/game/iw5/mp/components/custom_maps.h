#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Custom map support for IW5 TU24 multiplayer: the native-file loader, the CUSTOM MAPS menu
// category/catalog and the Private Match / System Link start path. The subsystem itself lives in
// custom_maps/ and verifies the engine byte-exactly before every action; this module binds it to
// the running title at plugin start by writing the sixteen fixed entry stubs the subsystem expects.
class CustomMaps : public Module
{
  public:
    CustomMaps();
    ~CustomMaps();

    static bool Installed();
    // Called from the plugin destructor before any other module is destroyed.
    static void Teardown();

  private:
    static bool InstallEntryStubs();
};
// The module is unloaded: the page arena and the state copy kept between titles go back (g_on_module_unload).
void CustomMapsReleaseResident();
} // namespace mp
} // namespace iw5
