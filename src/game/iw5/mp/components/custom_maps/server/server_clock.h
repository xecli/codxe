#pragma once
#include <cstdint>
#include <cstddef>
namespace iw5_normal_file
{
// Authenticated TU24 primary consumers use this exact word as milliseconds:
// elapsed/clamp1000, duration*1000+clock, and deadline+3000. No writer or
// named SV_Frame identity is asserted. Never substitute callback ordinals.
static const unsigned char ServerClockCode0[] = {0x3d, 0x20, 0x82, 0xfe, 0x1d, 0x4b, 0x03, 0xe8, 0x39, 0x09, 0xa0,
                                                 0x80, 0x38, 0xe0, 0x00, 0x00, 0x81, 0x68, 0x04, 0xa8, 0x90, 0xff,
                                                 0x36, 0x54, 0x7c, 0xca, 0x5a, 0x14, 0x90, 0xdf, 0x36, 0x50};
static const unsigned char ServerClockCode1[] = {
    0x3d, 0x40, 0x82, 0xfe, 0x54, 0x6b, 0x10, 0x3a, 0x39, 0x0a, 0xa0, 0x80, 0x7c, 0xe3, 0x5a, 0x14, 0x3c, 0xc0,
    0x82, 0xdd, 0x54, 0xe9, 0x38, 0x30, 0x39, 0x46, 0xcc, 0x80, 0x81, 0x68, 0x04, 0xa8, 0x7d, 0x49, 0x52, 0x14,
    0x7c, 0xa4, 0x58, 0x50, 0x2f, 0x05, 0x03, 0xe8, 0x40, 0x99, 0x00, 0x08, 0x38, 0x8b, 0xfc, 0x18};
static const unsigned char ServerClockCode2[] = {
    0x3d, 0x40, 0x82, 0xfe, 0x39, 0x2a, 0xa0, 0x80, 0x81, 0x0b, 0x00, 0xf8, 0x61, 0x07, 0x02, 0x00, 0x90, 0xeb,
    0x00, 0xf8, 0x80, 0xdf, 0x01, 0x58, 0x81, 0x69, 0x04, 0xa8, 0x38, 0xab, 0x0b, 0xb8, 0x90, 0xa6, 0x36, 0xe8};

struct ServerClockWindow
{
    std::uint32_t address;
    const unsigned char *bytes;
    unsigned size;
};
static const ServerClockWindow ServerClockWindows[] = {{0x8222C760u, ServerClockCode0, sizeof(ServerClockCode0)},
                                                       {0x8222CF38u, ServerClockCode1, sizeof(ServerClockCode1)},
                                                       {0x822370A0u, ServerClockCode2, sizeof(ServerClockCode2)}};
enum ServerClockCode
{
    ServerClockReady,
    ServerClockCallbacks,
    ServerClockCodeRead,
    ServerClockCodeMismatch,
    ServerClockValueRead
};
struct ServerClockResult
{
    ServerClockCode code;
    std::uint32_t value, address;
    unsigned offset, actual, expected;
};
struct ServerClockOps
{
    void *user;
    bool (*read)(void *, std::uint32_t, void *, std::size_t);
};
inline ServerClockResult ReadNativeServerClock(const ServerClockOps &ops)
{
    ServerClockResult r = {ServerClockCallbacks, 0u, 0u, 0u, 0u, 0u};
    if (!ops.read)
        return r;
    for (unsigned i = 0; i < 3u; ++i)
    {
        const ServerClockWindow &w = ServerClockWindows[i];
        unsigned char bytes[64];
        r.address = w.address;
        if (w.size > sizeof(bytes) || !ops.read(ops.user, w.address, bytes, w.size))
        {
            r.code = ServerClockCodeRead;
            return r;
        }
        for (unsigned j = 0; j < w.size; ++j)
            if (bytes[j] != w.bytes[j])
            {
                r.code = ServerClockCodeMismatch;
                r.address += j;
                r.offset = j;
                r.actual = bytes[j];
                r.expected = w.bytes[j];
                return r;
            }
    }
    unsigned char bytes[4];
    r.address = 0x82FDA528u;
    if (!ops.read(ops.user, r.address, bytes, 4u))
    {
        r.code = ServerClockValueRead;
        return r;
    }
    r.value =
        (std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16) | (std::uint32_t(bytes[2]) << 8) | bytes[3];
    r.code = ServerClockReady;
    return r;
}
enum ServerClockAdvance
{
    ServerClockSame,
    ServerClockForward,
    ServerClockInvalidAdvance
};
inline ServerClockAdvance ClassifyServerClockAdvance(std::uint32_t first, std::uint32_t later)
{
    // Modulo32 subtraction admits a genuine wrap; <=60000 is far below half
    // range, so ordinary regression/reset and unbounded jumps cannot pass.
    const std::uint32_t delta = later - first;
    return !delta ? ServerClockSame : (delta <= 60000u ? ServerClockForward : ServerClockInvalidAdvance);
}
} // namespace iw5_normal_file
