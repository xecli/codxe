#pragma once
#if defined(_XBOX)
#include "file_adapter.h"
namespace iw5_normal_file
{
// Physical backend: a fresh finite binding check for the selected console,
// title and statically linked hooks. InitializePhysicalAttestation must first
// bind the resident module. The Gate independently checks caller/record/handle,
// operation lifetime and generation; success is not a cached readiness lease.
bool AttestNativeSnapshot(NativeOperation operation);
} // namespace iw5_normal_file
#endif
