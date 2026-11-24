#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace iw5_normal_file
{
struct NativeTransportObservation
{
    bool valid;
    std::uint32_t targetHeaders;
    std::uint64_t ownedGenerations;
    std::uint64_t generation;
    bool idleEnabled, completedConsumed;
};
// Read-only classification of the SAME fixed native record envelope as
// NativePolicy::BeginHeader. It grants no IO/decoder/ownership authority.
inline bool IsFixedTargetHeader(std::uint32_t output, std::uint32_t record, std::uint32_t caller,
                                const unsigned char *bytes, std::size_t n, const char *name)
{
    const std::uint32_t base = 0x82C23E18u, stride = 0x8Cu;
    if (caller != 0x821F3B94u || record < base + stride || record >= base + 33u * stride || (record - base) % stride ||
        output != record + 0x54u || !bytes || n != stride || !name)
        return false;
    const std::uint32_t h =
        (std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16) | (std::uint32_t(bytes[2]) << 8) | bytes[3];
    if (!h || h == 0xffffffffu)
        return false;
    std::size_t len = 0;
    for (; len < 64u && name[len]; ++len)
    {
    }
    if (!len || len == 64u)
        return false;
    return std::memcmp(bytes + 12u, name, len + 1u) == 0;
}
} // namespace iw5_normal_file
