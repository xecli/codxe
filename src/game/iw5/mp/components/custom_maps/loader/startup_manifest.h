#pragma once
#include "load_permission.h"
#include "zone_pair.h"

namespace iw5_normal_file
{
// The manifest step of the startup activation. The fixed pair only arms the run-time admission hooks: it carries
// pinned manifest bytes under names no zone uses, so it never claims a load. Activation needs both entries to be
// well-formed manifests and nothing else; maps (Test Room among them) come from the usermaps scan and the
// frontend package, never from the pair's names.
inline AdmissionResult FixedPairActivationManifest(const ManifestEntry (&pair)[2])
{
    if (!ValidManifest(pair[ManifestPrelude].file) || !ValidManifest(pair[ManifestMain].file))
        return AdmissionResult(AdmissionRefused, AdmissionManifest);
    return AdmissionResult();
}
} // namespace iw5_normal_file
