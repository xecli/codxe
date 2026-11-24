#pragma once
#if defined(_XBOX)
#include "file_guard.h"
namespace iw5_normal_file
{
// The resident module is the image this code runs in; it is found from a code address, not by name.
struct PhysicalAttestationConfig
{
    iw5_native_guard::InstalledHooks hooks;
    std::uint32_t residentNode; // loader entry of this image, from ResidentModuleNode at plugin construction
};
// Loader entry of the image that contains the given code address, or 0.
std::uint32_t ResidentModuleNode(const void *codeAddress);
// Call exactly once on a real title frame before arming the map profile. The
// deployment must pin the complete module file separately. Bounds come from
// its accepted post-link image. No checksum of this file is compiled into itself.
// This snapshots actual resident LDR stamp/checksum and checks them every call.
// Single title session only: the resident module is removed by a full reboot.
// Read-only identity check usable before initialization, with no I/O grant.
bool ReadPhysicalTitleIdentity(std::uint32_t &title, std::uint32_t &timestamp);
bool InitializePhysicalAttestation(const PhysicalAttestationConfig &);
} // namespace iw5_normal_file
#endif
