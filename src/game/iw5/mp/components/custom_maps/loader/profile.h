#pragma once
namespace iw5_normal_file
{
#if defined(_XBOX)
// Only the fresh controlled emulator pre-title boundary is supported.
bool ActivateNativeFileProfile();
void WaitForNativeActivationRelease();
#endif
} // namespace iw5_normal_file
