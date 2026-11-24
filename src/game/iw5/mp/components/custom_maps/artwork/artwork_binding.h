#pragma once
#include "artwork_manifest.h"
#include <cstring>
namespace iw5_normal_file
{
// Accepted six-root production readback1182; native opened-file validation remains separate.
inline bool MatchesFrontendArtworkBinding(const ManifestEntry &e)
{
    static const unsigned char hash[] = {0xb0, 0xed, 0x71, 0x68, 0x33, 0xf2, 0x76, 0x51, 0xea, 0x69, 0x8b,
                                         0xbd, 0x90, 0x12, 0x0b, 0x16, 0x25, 0x8e, 0x8c, 0x87, 0x1e, 0x55,
                                         0x3e, 0x21, 0x53, 0x29, 0xdc, 0x5c, 0x1f, 0x77, 0x19, 0xdf};
    static const unsigned char header[] = {0x49, 0x57, 0x66, 0x66, 0x75, 0x31, 0x30, 0x30, 0x00, 0x00, 0x00, 0x70, 0x01,
                                           0x01, 0xcc, 0x76, 0xc2, 0x5d, 0x66, 0x4c, 0x20, 0x00, 0x00, 0x00, 0x01, 0x00,
                                           0x00, 0x00, 0x00, 0x00, 0x07, 0xbe, 0xd6, 0x00, 0x07, 0xbe, 0xd6};
    static_assert(sizeof(header) == sizeof(e.file.header), "complete exact native manifest header extent");
    return ValidManifest(e.file) && !std::strcmp(e.name, "iw5_custom_maps_ui") && e.file.bytes == 507606u &&
           !std::memcmp(e.file.sha256, hash, sizeof(hash)) && !std::memcmp(e.file.header, header, sizeof(header));
}
inline bool FrontendArtworkBinding()
{
    return MatchesFrontendArtworkBinding(FrontendArtworkManifest());
}
} // namespace iw5_normal_file
