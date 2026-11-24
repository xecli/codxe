#pragma once
#if defined(_XBOX)
#include <xtl.h>
#include "file_hash.h"
namespace iw5_normal_file
{
enum NativeOperation
{
    NativeCreateEvent = 1,
    NativeQuerySize = 2,
    NativeSubmitRead = 3,
    NativeWaitCompletion = 4,
    NativeCloseEvent = 5,
    NativeInspect = 7
};
// Must validate the original caller/record/handle plus all finite bindings on
// every invocation. No default callback or pattern-only HLE readiness exists.
struct NativeGate
{
    void *user;
    bool (*check)(void *, NativeOperation, std::uint32_t);
};
// Caller keeps this object, its module and storage resident until the Reader
// permits return. Pending/cleanup quarantine forbids engine error/close/unload.
// This adapter never installs a hook or closes/reopens the engine file handle.
class NativeHashRequest
{
  public:
    explicit NativeHashRequest(const NativeGate &gate);
    Phase Run(const Manifest &, std::uint32_t handle);
    Phase DrainRefusal();
    Phase phase() const
    {
        return reader_.phase();
    }
    Failure failure() const
    {
        return reader_.failure();
    }
    bool MayReturnToEngine() const
    {
        return reader_.MayReturnToEngine();
    }
    bool ConsumeVerification();
    // Caller must serialize native entry and prove engine unload before rearming.
    // This retires only the already consumed private request; no source handle closes.
    bool RetireConsumed();

  private:
    bool Check(NativeOperation, std::uint32_t) const;
    Ops Callbacks();
    static NativeHashRequest &Self(void *);
    static bool Ready(void *, std::uint32_t);
    static bool Size(void *, std::uint32_t, std::uint64_t &);
    static bool Begin(void *);
    static bool Update(void *, const unsigned char *, std::uint32_t);
    static FinishResult Finish(void *, unsigned char *);
    static bool Event(void *, std::uint32_t &);
    static bool Close(void *, std::uint32_t);
    static Submission Submit(void *, std::uint32_t, std::uint32_t, unsigned char *, std::uint32_t, std::uint32_t);
    static Observation Observe(void *, std::uint32_t, std::uint32_t);
    Reader reader_;
    NativeGate gate_;
    std::uint32_t handle_;
    XHASH_CONTEXT hash_;
    OVERLAPPED overlapped_;
    unsigned char storage_[ChunkBytes + 4095u];
    unsigned char *buffer_;
    NativeHashRequest(const NativeHashRequest &);
    NativeHashRequest &operator=(const NativeHashRequest &);
};
} // namespace iw5_normal_file
#endif
