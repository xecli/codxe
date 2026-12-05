#pragma once

namespace xbox
{

enum Environment
{
    ENVIRONMENT_XENIA,
    ENVIRONMENT_XBOX_RETAIL,
    ENVIRONMENT_XBOX_DEVKIT,
};

Environment GetEnvironment();
const char *GetEnvironmentName(Environment environment);
void Notify(const char *message);

// A notice about a user mistake (a broken codxe.json, a custom map or mod that cannot load), at most one per kind
// (NoticeKind) per launch: written to codxe.log at once and shown when NoticesShow has run (the frontend is up), at once
// after that. NoticesReset starts a launch.
enum NoticeKind
{
    NOTICE_CONFIG,     // codxe.json
    NOTICE_MAP,        // a custom map folder
    NOTICE_MOD_FILE,   // a mod's mod.ff
    NOTICE_MOD_FOLDER, // a mod folder codxe.json names
    NOTICE_MOD_SCRIPT, // a mod's loose script (.gscbin) that could not be loaded
};
void NoticeOnce(unsigned kind, const char *message);
void NoticesShow();
void NoticesReset();

} // namespace xbox
