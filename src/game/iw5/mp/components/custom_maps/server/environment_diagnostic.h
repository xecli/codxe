#pragma once
namespace iw5_normal_file
{
enum EnvironmentRefusalReason
{
    EnvironmentNoRefusal,
    EnvironmentIdentity,
    EnvironmentContext,
    EnvironmentNativeReadiness,
    EnvironmentOwner,
    EnvironmentFrontend,
    EnvironmentQueue,
    EnvironmentDb
};
// Diagnostic-only, synchronous and owner-frame-local. Claim before calling
// the writer so even a reentrant writer cannot publish a second refusal.
// Deliberately independent of whether the UI StartServer request was issued.
class FirstEnvironmentRefusal
{
    bool recorded_;

  public:
    FirstEnvironmentRefusal() : recorded_(false)
    {
    }
    bool emit(EnvironmentRefusalReason reason, void *user, void (*write)(void *, EnvironmentRefusalReason))
    {
        if (recorded_ || reason == EnvironmentNoRefusal || !write)
            return false;
        recorded_ = true;
        write(user, reason);
        return true;
    }
};
} // namespace iw5_normal_file
