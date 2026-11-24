#include "file_adapter.h"
#if defined(_XBOX)
#include <cstring>
#include <cstddef>
#include "../hooks/resident_state.h"
namespace iw5_normal_file
{
namespace
{
static_assert(sizeof(void *) == 4, "Xenon pointer width");
static_assert(sizeof(OVERLAPPED) == 20, "qualified SDK OVERLAPPED width");
static_assert(offsetof(OVERLAPPED, Internal) == 0 && offsetof(OVERLAPPED, InternalHigh) == 4 &&
                  offsetof(OVERLAPPED, Offset) == 8 && offsetof(OVERLAPPED, OffsetHigh) == 12 &&
                  offsetof(OVERLAPPED, hEvent) == 16,
              "qualified SDK OVERLAPPED fields");
typedef BOOL(WINAPI *SizeFn)(HANDLE, PLARGE_INTEGER);
typedef HANDLE(WINAPI *EventFn)(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR);
typedef BOOL(WINAPI *CloseFn)(HANDLE);
typedef BOOL(WINAPI *ReadFn)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
typedef BOOL(WINAPI *ResultFn)(HANDLE, LPOVERLAPPED, LPDWORD, BOOL);
HANDLE Handle(std::uint32_t h)
{
    return reinterpret_cast<HANDLE>(h);
}
Observation Snapshot(OVERLAPPED &ov, bool ok, std::uint32_t error, std::uint32_t bytes)
{
    // Kernel owns these fields while queued; volatile loads occur only after the
    // qualified ReadFile/GetOverlappedResult call. TRUE alone never proves drain.
    const volatile OVERLAPPED &shared = ov;
    Observation r = {static_cast<std::uint32_t>(shared.Internal), bytes, ok, error};
    return r;
}
} // namespace
NativeHashRequest::NativeHashRequest(const NativeGate &gate) : gate_(gate), handle_(0), hash_(0), buffer_(0)
{
    std::memset(&overlapped_, 0, sizeof(overlapped_));
    const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(storage_);
    buffer_ = reinterpret_cast<unsigned char *>((start + 4095u) & ~std::uintptr_t(4095u));
}
bool NativeHashRequest::Check(NativeOperation op, std::uint32_t handle) const
{
    return handle && handle != 0xffffffffu && handle == handle_ && gate_.check && gate_.check(gate_.user, op, handle);
}
NativeHashRequest &NativeHashRequest::Self(void *p)
{
    return *static_cast<NativeHashRequest *>(p);
}
Ops NativeHashRequest::Callbacks()
{
    Ops o = {this, Ready, Size, Begin, Update, Finish, Event, Close, Submit, Observe};
    return o;
}
Phase NativeHashRequest::Run(const Manifest &manifest, std::uint32_t handle)
{
    if (reader_.phase() != Idle)
        return reader_.phase() == Verified ? Rejected : reader_.phase();
    handle_ = handle;
    return reader_.Run(manifest, handle, buffer_, ChunkBytes, Callbacks());
}
Phase NativeHashRequest::DrainRefusal()
{
    return reader_.DrainRefusal();
}
bool NativeHashRequest::ConsumeVerification()
{
    return reader_.phase() == Verified && Check(NativeInspect, handle_) && reader_.ConsumeVerification();
}
bool NativeHashRequest::RetireConsumed()
{
    // Consumed proves every private event/request and hash context was retired.
    // Keep the aligned buffer, NativeGate, module and backing storage resident.
    if (hash_ || reader_.phase() != Consumed || !reader_.RetireConsumed())
        return false;
    handle_ = 0;
    std::memset(&overlapped_, 0, sizeof(overlapped_));
    return true;
}
bool NativeHashRequest::Ready(void *p, std::uint32_t handle)
{
    return Self(p).Check(NativeInspect, handle);
}
bool NativeHashRequest::Size(void *p, std::uint32_t handle, std::uint64_t &bytes)
{
    NativeHashRequest &s = Self(p);
    if (!s.Check(NativeQuerySize, handle))
        return false;
    LARGE_INTEGER size;
    size.QuadPart = 0;
    if (!reinterpret_cast<SizeFn>(0x824F87C0u)(Handle(handle), &size) || size.QuadPart < 0)
        return false;
    bytes = static_cast<std::uint64_t>(size.QuadPart);
    return s.Check(NativeQuerySize, handle);
}
bool NativeHashRequest::Begin(void *p)
{
    NativeHashRequest &s = Self(p);
    if (s.hash_ || !s.Check(NativeInspect, s.handle_))
        return false;
    // Pinned SDK Begin leaves the initialized NULL slot untouched on failure.
    return XHashMemoryBegin(eXHashSHA256, &s.hash_) == S_OK && s.hash_ != 0;
}
bool NativeHashRequest::Update(void *p, const unsigned char *bytes, std::uint32_t count)
{
    NativeHashRequest &s = Self(p);
    return s.hash_ && s.Check(NativeInspect, s.handle_) && XHashMemoryUpdate(s.hash_, bytes, count) == S_OK;
}
FinishResult NativeHashRequest::Finish(void *p, unsigned char *digest)
{
    NativeHashRequest &s = Self(p);
    FinishResult r = {false, false};
    if (!s.hash_)
        return r;
    // Same plugin SDK instance for Begin/Update/End. Retirement remains allowed
    // after route refusal; it touches no engine handle or native stream globals.
    if (digest && XHashMemoryEnd(s.hash_, digest, 32u) == S_OK)
    {
        s.hash_ = 0;
        r.digestValid = true;
        r.contextRetired = true;
        return r;
    }
    if (XHashMemoryEnd(s.hash_, 0, 0) == S_OK)
    {
        s.hash_ = 0;
        r.contextRetired = true;
    }
    return r;
}
bool NativeHashRequest::Event(void *p, std::uint32_t &event)
{
    NativeHashRequest &s = Self(p);
    event = 0;
    if (!s.Check(NativeCreateEvent, s.handle_))
        return false;
    const HANDLE h = reinterpret_cast<EventFn>(0x824EEC00u)(0, FALSE, FALSE, 0);
    if (!h || h == INVALID_HANDLE_VALUE)
        return false;
    event = reinterpret_cast<std::uint32_t>(h);
    return s.Check(NativeCreateEvent, s.handle_);
}
bool NativeHashRequest::Close(void *p, std::uint32_t event)
{
    NativeHashRequest &s = Self(p);
    if (!event || event == 0xffffffffu || !s.Check(NativeCloseEvent, s.handle_))
        return false;
    // Report actual retirement: a later gate refusal must not turn successful
    // CloseHandle into failure and cause a retry/double-close of a retired event.
    return reinterpret_cast<CloseFn>(0x824ED038u)(Handle(event)) != FALSE;
}
Submission NativeHashRequest::Submit(void *p, std::uint32_t handle, std::uint32_t offset, unsigned char *bytes,
                                     std::uint32_t count, std::uint32_t event)
{
    NativeHashRequest &s = Self(p);
    Submission r = {NotQueuedFailure, {0u, 0u, false, 5u}};
    if (!s.Check(NativeSubmitRead, handle) || bytes != s.buffer_ || count != ChunkBytes ||
        (offset & (ChunkBytes - 1u)) || !event || event == 0xffffffffu)
        return r;
    std::memset(&s.overlapped_, 0, sizeof(s.overlapped_));
    s.overlapped_.Offset = offset;
    s.overlapped_.hEvent = Handle(event);
    DWORD completed = 0;
    const BOOL ok = reinterpret_cast<ReadFn>(0x824ED278u)(Handle(handle), bytes, count, &completed, &s.overlapped_);
    const DWORD error = ok ? 0u : GetLastError(); // Immediate TLS capture before any other API.
    r.kind = ok ? Immediate : (error == ERROR_IO_PENDING ? Queued : NotQueuedFailure);
    r.observation = Snapshot(s.overlapped_, ok != FALSE, error, completed);
    return r;
}
Observation NativeHashRequest::Observe(void *p, std::uint32_t handle, std::uint32_t event)
{
    NativeHashRequest &s = Self(p);
    Observation unavailable = {PendingStatus, 0u, false, 5u};
    if (!s.Check(NativeWaitCompletion, handle) || !event || Handle(event) != s.overlapped_.hEvent)
        return unavailable;
    DWORD completed = 0;
    const BOOL ok = reinterpret_cast<ResultFn>(0x824F0810u)(Handle(handle), &s.overlapped_, &completed, TRUE);
    const DWORD error = ok ? 0u : GetLastError();
    return Snapshot(s.overlapped_, ok != FALSE, error, completed);
}
} // namespace iw5_normal_file
#endif
