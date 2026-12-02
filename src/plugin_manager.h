#pragma once

#include "pch.h"

struct GameInfo;

enum TitleID : DWORD
{
    TITLE_ID_DASHBOARD = 0xFFFE07D1,
    TITLE_ID_IW2 = 0x415607D1,
    TITLE_ID_IW3 = 0x415607E6,
    TITLE_ID_IW4 = 0x41560817,
    TITLE_ID_IW5 = 0x415608CB,
    TITLE_ID_QOS = 0x415607FF,
    TITLE_ID_T4 = 0x4156081C,
    TITLE_ID_T5 = 0x41560855,
};

// Set by a game plugin: called after the plugin is destroyed (its modules too) at a title exit, and when the module
// is unloaded (DLL_PROCESS_DETACH, no title running), to give back what it keeps between titles.
extern void (*g_after_plugin_unload)();
extern void (*g_on_module_unload)();

class PluginManager
{
  public:
    PluginManager();
    ~PluginManager();

    void OnExecutableLoadStarted();
    // True when a game plugin was constructed for this executable.
    bool OnExecutableLoaded(DWORD title_id, DWORD timestamp);
    void OnTitleTerminate();
    void SetTrampolinePoolBaseline(SIZE_T size);

  private:
    std::unique_ptr<Plugin> m_current_plugin;
    SIZE_T m_trampoline_pool_baseline;

    bool LoadPlugin(const GameInfo *info);
    void ResetCurrentPlugin();
};
