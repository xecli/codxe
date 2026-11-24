#pragma once
#include <cstddef>
#include <cstdint>
#include "file_reader.h"
namespace iw5_normal_file
{
// Exact TU24, controlled sole-title-main-producer profile only. Observing this
// state does not acquire a DB lock or authorize concurrent plugin producers.
struct NativeDbCodeWindow
{
    std::uint32_t address;
    const unsigned char *bytes;
    std::uint32_t size;
};
static const unsigned char kNativeDbCode0[] = {
    0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8, 0x94, 0x21, 0xff, 0xa0, 0x3d, 0x60, 0x83, 0x10, 0x38, 0x80,
    0x00, 0x00, 0x80, 0x6b, 0x20, 0xdc, 0x48, 0x23, 0xfe, 0x79, 0x7c, 0x6a, 0x00, 0x34, 0x55, 0x43, 0xdf, 0xfe,
    0x38, 0x21, 0x00, 0x60, 0x81, 0x81, 0xff, 0xf8, 0x7d, 0x88, 0x03, 0xa6, 0x4e, 0x80, 0x00, 0x20};
static const unsigned char kNativeDbCode1[] = {0x38, 0xa0, 0x00, 0x00, 0x48, 0x00, 0x9b, 0xe4};
static const unsigned char kNativeDbCode2[] = {
    0x7d, 0x88, 0x02, 0xa6, 0x48, 0x05, 0xfa, 0x4d, 0x94, 0x21, 0xff, 0x80, 0x7c, 0x7f, 0x1b, 0x78, 0x38,
    0x61, 0x00, 0x50, 0x7c, 0xbc, 0x2b, 0x78, 0x48, 0x00, 0x12, 0xc1, 0x7c, 0x7e, 0x1b, 0x78, 0x57, 0x9d,
    0x06, 0x3e, 0x7f, 0xc6, 0xf3, 0x78, 0x7f, 0xa5, 0xeb, 0x78, 0x38, 0x80, 0x00, 0x01, 0x7f, 0xe3, 0xfb,
    0x78, 0x48, 0x08, 0x7b, 0xb1, 0x2c, 0x03, 0x00, 0x00, 0x41, 0x80, 0x00, 0x18, 0x2f, 0x1c, 0x00, 0x00,
    0x41, 0x9a, 0x00, 0x18, 0x2f, 0x03, 0x01, 0x01, 0x41, 0x9a, 0xff, 0xd8, 0x48, 0x00, 0x00, 0x0c, 0x4b,
    0xff, 0x8b, 0x25, 0x38, 0x60, 0xff, 0xff, 0x38, 0x21, 0x00, 0x80, 0x48, 0x05, 0xfa, 0x40};
static const unsigned char kNativeDbCode3[] = {0x2f, 0x04, 0xff, 0xff, 0x40, 0x9a, 0x00, 0x0c, 0x38, 0x60, 0x00,
                                               0x00, 0x4e, 0x80, 0x00, 0x20, 0x78, 0x8b, 0x00, 0x20, 0x1d, 0x6b,
                                               0xd8, 0xf0, 0xf9, 0x63, 0x00, 0x00, 0x4e, 0x80, 0x00, 0x20};
static const unsigned char kNativeDbCode4[] = {
    0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8, 0xfb, 0xc1, 0xff, 0xe8, 0xfb, 0xe1, 0xff, 0xf0, 0x94, 0x21,
    0xff, 0x90, 0x7c, 0x7e, 0x1b, 0x78, 0x38, 0xc0, 0x00, 0x00, 0x38, 0xa0, 0x00, 0x00, 0x38, 0x80, 0x00, 0x01,
    0x38, 0x60, 0x00, 0x00, 0x48, 0x23, 0xf0, 0x29, 0x3d, 0x40, 0x83, 0x10, 0x7c, 0x6b, 0x1b, 0x78, 0x3b, 0xea,
    0x21, 0x18, 0x38, 0xc0, 0x00, 0x00, 0x38, 0xa0, 0x00, 0x01, 0x38, 0x80, 0x00, 0x01, 0x38, 0x60, 0x00, 0x00,
    0x91, 0x7f, 0xfe, 0x9c, 0x48, 0x23, 0xf0, 0x05, 0x90, 0x7f, 0xff, 0xc4, 0x38, 0xc0, 0x00, 0x00, 0x38, 0xa0,
    0x00, 0x01, 0x38, 0x80, 0x00, 0x01, 0x38, 0x60, 0x00, 0x00, 0x48, 0x23, 0xef, 0xed, 0x90, 0x7f, 0xfe, 0xa8,
    0x38, 0x80, 0x00, 0x07, 0x7f, 0xc3, 0xf3, 0x78, 0x4b, 0xff, 0xeb, 0x8d, 0x80, 0x7f, 0x00, 0x1c, 0x2b, 0x03,
    0x00, 0x00, 0x41, 0x9a, 0x00, 0x18, 0x38, 0x80, 0x00, 0x01, 0x48, 0x23, 0xf2, 0x21, 0x80, 0x7f, 0x00, 0x1c,
    0x48, 0x23, 0xf3, 0x61, 0x38, 0x60, 0x00, 0x01, 0x38, 0x21, 0x00, 0x70, 0x81, 0x81, 0xff, 0xf8, 0x7d, 0x88,
    0x03, 0xa6, 0xeb, 0xc1, 0xff, 0xe8, 0xeb, 0xe1, 0xff, 0xf0, 0x4e, 0x80, 0x00, 0x20};
static const unsigned char kNativeDbCode5[] = {
    0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8, 0xfb, 0xc1, 0xff, 0xe8, 0xfb, 0xe1, 0xff, 0xf0, 0x94, 0x21,
    0xff, 0x70, 0x7c, 0x9f, 0x23, 0x78, 0x7c, 0xbe, 0x2b, 0x78, 0x2b, 0x06, 0x00, 0x00, 0x41, 0x9a, 0x00, 0x1c,
    0x7c, 0xc5, 0x33, 0x78, 0x38, 0x81, 0x00, 0x58, 0x38, 0x61, 0x00, 0x60, 0x48, 0x00, 0x9c, 0x01, 0x7c, 0x64,
    0x1b, 0x78, 0x48, 0x00, 0x00, 0x08, 0x38, 0x80, 0x00, 0x00, 0x7f, 0xeb, 0x00, 0x34, 0x57, 0xc6, 0x06, 0x3e,
    0x55, 0x65, 0xdf, 0xfe, 0x38, 0x61, 0x00, 0x50, 0x48, 0x09, 0x19, 0x5d, 0x2c, 0x03, 0x00, 0x00, 0x41, 0x80,
    0x00, 0x24, 0x3d, 0x60, 0x40, 0x00, 0x7f, 0x03, 0x58, 0x00, 0x38, 0x60, 0x00, 0xb7, 0x41, 0x9a, 0x00, 0x08,
    0x38, 0x60, 0x00, 0x00, 0x48, 0x00, 0x27, 0x79, 0x80, 0x61, 0x00, 0x50, 0x48, 0x00, 0x00, 0x0c, 0x48, 0x00,
    0x27, 0x85, 0x38, 0x60, 0x00, 0x00, 0x38, 0x21, 0x00, 0x90, 0x81, 0x81, 0xff, 0xf8, 0x7d, 0x88, 0x03, 0xa6,
    0xeb, 0xc1, 0xff, 0xe8, 0xeb, 0xe1, 0xff, 0xf0, 0x4e, 0x80, 0x00, 0x20};
static const NativeDbCodeWindow kNativeDbCodeWindows[] = {
    {0x822aee10u, kNativeDbCode0, sizeof(kNativeDbCode0)}, {0x824eeca0u, kNativeDbCode1, sizeof(kNativeDbCode1)},
    {0x824f8888u, kNativeDbCode2, sizeof(kNativeDbCode2)}, {0x824f9b60u, kNativeDbCode3, sizeof(kNativeDbCode3)},
    {0x822afbb0u, kNativeDbCode4, sizeof(kNativeDbCode4)}, {0x824eec00u, kNativeDbCode5, sizeof(kNativeDbCode5)},
};

enum DbReadyCode
{
    DbReady = 0,
    DbCodeRead,
    DbCodeMismatch,
    DbStateRead,
    DbStateBusy,
    DbPollFailed,
    DbNotSignaled,
    DbEventChanged,
    DbReaderPhaseChanged
};
struct DbReadyResult
{
    DbReadyCode code;
    unsigned phase, field;
    std::uint32_t address, actual, expected, event, readerPhase;
};
struct DbReadyOps
{
    void *user;
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
    bool (*poll)(void *, std::uint32_t &);
};
static const std::uint32_t DbReadyAddresses[6] = {0x831020DCu, 0x825ACFD8u, 0x82BC68BCu,
                                                  0x82CD35A0u, 0x82CD3500u, 0x8280F694u};
inline const char *DbReadyField(unsigned i)
{
    static const char *const fields[] = {"event", "finalized", "queued", "requests", "lock", "pending-read"};
    return i < 6u ? fields[i] : (i == 6u ? "reader-wake" : "code");
}
inline const char *DbReadyReason(DbReadyCode c)
{
    static const char *const names[] = {"ready",           "db-code-read",     "db-code-mismatch",
                                        "db-state-read",   "db-state-busy",    "db-poll-failed",
                                        "db-not-signaled", "db-event-changed", "db-reader-phase-changed"};
    return static_cast<unsigned>(c) < 9u ? names[static_cast<unsigned>(c)] : "db-invalid-result";
}
inline bool DbReadyState(const DbReadyOps &o, std::uint32_t *s, unsigned phase, DbReadyResult &r,
                         bool headerEntry = false)
{
    for (unsigned i = 0; i < 6u; ++i)
    {
        unsigned char b[4];
        r.phase = phase;
        r.field = i;
        r.address = DbReadyAddresses[i];
        r.actual = 0;
        r.expected = i == 1u ? 1u : 0u;
        if (!o.read || !o.read(o.user, r.address, b, 4u))
        {
            r.code = DbStateRead;
            return false;
        }
        s[i] = (std::uint32_t(b[0]) << 24) | (std::uint32_t(b[1]) << 16) | (std::uint32_t(b[2]) << 8) | b[3];
        r.actual = s[i];
        if ((i == 0u && !s[i]) ||
            (i != 0u && !(headerEntry && i == 5u && NativeReaderPhaseRecognized(s[i])) && s[i] != r.expected))
        {
            r.code = DbStateBusy;
            return false;
        }
    }
    return true;
}
inline DbReadyResult CheckNativeDbReadyMode(const DbReadyOps &o, bool headerEntry)
{
    DbReadyResult r = {DbReady, 0u, 6u, 0u, 0u, 0u, 0u, 0u};
    // Every fixed body is covered, including bytes beyond the old 64-byte Exact
    // helper limit. The reader checks address validity for each requested chunk.
    for (unsigned i = 0; i < sizeof(kNativeDbCodeWindows) / sizeof(kNativeDbCodeWindows[0]); ++i)
    {
        const NativeDbCodeWindow &w = kNativeDbCodeWindows[i];
        for (std::uint32_t off = 0; off < w.size;)
        {
            unsigned char b[64];
            const std::uint32_t left = w.size - off, n = left < 64u ? left : 64u;
            r.address = w.address + off;
            if (!o.read || !o.read(o.user, r.address, b, n))
            {
                r.code = DbCodeRead;
                return r;
            }
            for (std::uint32_t j = 0; j < n; ++j)
                if (b[j] != w.bytes[off + j])
                {
                    r.code = DbCodeMismatch;
                    r.address += j;
                    r.actual = b[j];
                    r.expected = w.bytes[off + j];
                    return r;
                }
            off += n;
        }
    }
    if (headerEntry)
    {
        for (unsigned i = 0; i < sizeof(kNativeReaderCodeWindows) / sizeof(kNativeReaderCodeWindows[0]); ++i)
        {
            const NativeReaderCodeWindow &w = kNativeReaderCodeWindows[i];
            for (std::uint32_t off = 0; off < w.size;)
            {
                unsigned char b[64];
                const std::uint32_t n = w.size - off < 64u ? w.size - off : 64u;
                r.address = w.address + off;
                if (!o.read || !o.read(o.user, r.address, b, n))
                {
                    r.code = DbCodeRead;
                    return r;
                }
                for (std::uint32_t j = 0; j < n; ++j)
                    if (b[j] != w.bytes[off + j])
                    {
                        r.code = DbCodeMismatch;
                        r.address += j;
                        r.actual = b[j];
                        r.expected = w.bytes[off + j];
                        return r;
                    }
                off += n;
            }
        }
    }
    std::uint32_t before[6] = {0}, after[6] = {0};
    if (!DbReadyState(o, before, 1u, r, headerEntry))
        return r;
    r.event = before[0];
    if (headerEntry)
    {
        unsigned char b[4];
        r.phase = 1u;
        r.field = 6u;
        r.address = 0x8280F688u;
        r.expected = 0u;
        if (!o.read || !o.read(o.user, r.address, b, 4u))
        {
            r.code = DbStateRead;
            return r;
        }
        r.actual = (std::uint32_t(b[0]) << 24) | (std::uint32_t(b[1]) << 16) | (std::uint32_t(b[2]) << 8) | b[3];
        if (r.actual)
        {
            r.code = DbStateBusy;
            return r;
        }
    }
    r.phase = 2u;
    r.field = 0u;
    r.address = 0x822AEE10u;
    r.actual = 0;
    r.expected = 1u;
    std::uint32_t complete = 0;
    if (!o.poll || !o.poll(o.user, complete))
    {
        r.code = DbPollFailed;
        return r;
    }
    if (complete != 1u)
    {
        r.code = DbNotSignaled;
        r.actual = complete;
        return r;
    }
    if (!DbReadyState(o, after, 3u, r, headerEntry))
        return r;
    if (before[0] != after[0])
    {
        r.code = DbEventChanged;
        r.field = 0u;
        r.address = DbReadyAddresses[0];
        r.actual = after[0];
        r.expected = before[0];
        return r;
    }
    if (headerEntry)
    {
        unsigned char b[4];
        r.phase = 3u;
        r.field = 6u;
        r.address = 0x8280F688u;
        r.expected = 0u;
        if (!o.read || !o.read(o.user, r.address, b, 4u))
        {
            r.code = DbStateRead;
            return r;
        }
        r.actual = (std::uint32_t(b[0]) << 24) | (std::uint32_t(b[1]) << 16) | (std::uint32_t(b[2]) << 8) | b[3];
        if (r.actual)
        {
            r.code = DbStateBusy;
            return r;
        }
        if (before[5] != after[5])
        {
            r.code = DbReaderPhaseChanged;
            r.field = 5u;
            r.address = DbReadyAddresses[5];
            r.actual = after[5];
            r.expected = before[5];
            return r;
        }
    }
    r.readerPhase = after[5];
    r.code = DbReady;
    r.phase = 3u;
    r.field = 0u;
    r.address = DbReadyAddresses[0];
    r.actual = after[0];
    r.expected = after[0];
    return r;
}
inline DbReadyResult CheckNativeDbReady(const DbReadyOps &o)
{
    return CheckNativeDbReadyMode(o, false);
}
// Requires successful v2 attestation and owned-header/trampoline verification.
inline DbReadyResult CheckNativeHeaderEntryReady(const DbReadyOps &o)
{
    return CheckNativeDbReadyMode(o, true);
}
} // namespace iw5_normal_file
