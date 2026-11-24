#pragma once
namespace iw5_normal_file
{
// Both activation autostart and the registered probe command use this exact
// predicate. File admission and its physical owner are activated separately.
class VerifierModeSetting
{
  public:
    explicit VerifierModeSetting(bool explicitOptIn = false) : explicitOptIn_(explicitOptIn)
    {
    }
    bool mayExecute(bool admissionActive, bool sameOwner) const
    {
        return explicitOptIn_ && admissionActive && sameOwner;
    }

  private:
    bool explicitOptIn_;
};
} // namespace iw5_normal_file
