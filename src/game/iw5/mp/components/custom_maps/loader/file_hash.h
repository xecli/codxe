#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Shared by the TU24 adapter and host controls. No engine memory, native read
// state, source handle, or file position is owned by this component. Native
// bindings/provider guards are a separate required acceptance gate.
namespace iw5_normal_file
{
// 64 KB: each request object carries one static chunk buffer, and the image lives in the small system pool.
static const std::uint32_t ChunkBytes = 0x10000u, PendingStatus = 0x103u;
static const std::uint32_t HeaderBytes = 37u, MaxFileBytes = 128u * 1024u * 1024u;
struct Manifest
{
    std::uint32_t bytes;
    unsigned char sha256[32];
    unsigned char header[HeaderBytes];
};
enum Phase
{
    Idle,
    Running,
    PendingQuarantine,
    CleanupQuarantine,
    Verified,
    Consumed,
    Rejected
};
enum Failure
{
    None,
    InvalidManifest,
    InvalidBinding,
    InvalidBuffer,
    SizeBefore,
    BeginHash,
    CreatePrivateEvent,
    SubmissionFailed,
    SubmissionUnknown,
    CompletionUnproven,
    ReadFailed,
    ByteCount,
    HeaderMismatch,
    UpdateHash,
    ClosePrivateEvent,
    EndHash,
    DigestMismatch,
    SizeAfter
};
enum SubmissionKind
{
    Immediate,
    Queued,
    NotQueuedFailure,
    UnknownSubmission
};
struct Observation
{
    std::uint32_t status, bytes;
    bool apiSucceeded;
    std::uint32_t error;
};
struct Submission
{
    SubmissionKind kind;
    Observation observation;
};
struct FinishResult
{
    bool digestValid, contextRetired;
};
// Callbacks must not throw. submit/observe operate only on a resident private
// OVERLAPPED, fresh unsignaled event and this buffer. A known NotQueuedFailure
// requires a qualified route, captured immediate error != ERROR_IO_PENDING,
// and proof that the request was not queued. Internal==103 alone cannot decide.
struct Ops
{
    void *user;
    bool (*routeReady)(void *, std::uint32_t);
    bool (*size)(void *, std::uint32_t, std::uint64_t &);
    bool (*beginHash)(void *);
    bool (*updateHash)(void *, const unsigned char *, std::uint32_t);
    // Non-null digest requests finalization; null requests discard/retirement.
    // A failure may retain the SDK context. The Reader must retain ownership
    // and block forwarding until contextRetired is explicitly confirmed.
    FinishResult (*finishHash)(void *, unsigned char *);
    bool (*createEvent)(void *, std::uint32_t &);
    bool (*closeEvent)(void *, std::uint32_t);
    Submission (*submit)(void *, std::uint32_t, std::uint32_t, unsigned char *, std::uint32_t, std::uint32_t);
    Observation (*observe)(void *, std::uint32_t, std::uint32_t);
};
inline std::uint32_t Be32(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
// Xenon variable envelope: 12B zone header, ignored1B, timestamp8B,
// language flags4B, image count4B, one12B descriptor per image/language,
// then8B footer. HeaderBytes remains the exact37B probe, NOT the envelope size.
// A bounded prefix must fit the first private read; larger tables are refused.
inline bool EnvelopePrefixBytes(const Manifest &m, std::uint32_t &prefixBytes)
{
    prefixBytes = 0u;
    if (m.bytes <= HeaderBytes || m.bytes > MaxFileBytes || std::memcmp(m.header, "IWffu100", 8) != 0 ||
        Be32(m.header + 8) != 112u || m.header[12] != 1u)
        return false;
    std::uint32_t languages = Be32(m.header + 21) & 0x7FFFu, languageCount = 0u;
    for (; languages; languages >>= 1u)
        languageCount += languages & 1u;
    const std::uint32_t imageCount = Be32(m.header + 25);
    if (imageCount && !languageCount)
        return false;
    const std::uint64_t extent = std::uint64_t(HeaderBytes) + std::uint64_t(12u) * imageCount * languageCount;
    if (extent >= m.bytes || extent > ChunkBytes)
        return false;
    prefixBytes = static_cast<std::uint32_t>(extent);
    return true;
}
inline bool ValidManifest(const Manifest &m)
{
    std::uint32_t prefix = 0u;
    if (!EnvelopePrefixBytes(m, prefix))
        return false;
    // Preserve the already qualified authored/no-image envelope exactly.
    // For streamed packages offsets29/33 are image data, NOT footer sizes.
    return Be32(m.header + 25) != 0u || (Be32(m.header + 29) == m.bytes && Be32(m.header + 33) == m.bytes);
}
inline bool ValidEnvelopePrefix(const Manifest &m, const unsigned char *bytes, std::size_t available)
{
    std::uint32_t prefix = 0u;
    if (!bytes || !ValidManifest(m) || !EnvelopePrefixBytes(m, prefix) || available < prefix ||
        std::memcmp(bytes, m.header, HeaderBytes) != 0)
        return false;
    // The selected unsigned writer/pipeline sets this footer word to file bytes.
    // The last word is opaque native metadata, not an inferred decompressed size;
    // both words, the image table and all payload bytes remain covered by SHA256.
    return Be32(bytes + prefix - 8u) == m.bytes;
}
class Reader
{
  public:
    Reader()
        : phase_(Idle), failure_(None), handle_(0), offset_(0), event_(0), buffer_(0), hashLive_(false),
          ownRequestPending_(false), ops_()
    {
        std::memset(&manifest_, 0, sizeof(manifest_));
    }
    Phase phase() const
    {
        return phase_;
    }
    Failure failure() const
    {
        return failure_;
    }
    std::uint32_t bytesHashed() const
    {
        return offset_;
    }
    bool ownsEvent() const
    {
        return event_ != 0;
    }
    bool ownsHash() const
    {
        return hashLive_;
    }
    bool pending() const
    {
        return ownRequestPending_;
    }
    // Each generation is one-use. Re-entry never resets a pending request or grants
    // a second verification. The caller must retain this Reader, buffer and the
    // adapter's OVERLAPPED through quarantine, including title shutdown guards.
    Phase Run(const Manifest &m, std::uint32_t handle, unsigned char *buffer, std::size_t capacity, const Ops &ops)
    {
        if (phase_ != Idle)
            return phase_ == Verified ? Rejected : phase_;
        phase_ = Running;
        manifest_ = m;
        handle_ = handle;
        buffer_ = buffer;
        ops_ = ops;
        if (!ValidManifest(m))
            return Refuse(InvalidManifest);
        if (!handle || handle == 0xffffffffu || !BindingsComplete() || !ops_.routeReady(ops_.user, handle))
            return Refuse(InvalidBinding);
        // Conservative private alignment; this does not claim a proved exact Xbox
        // kernel alignment requirement. Actual guest acceptance remains necessary.
        if (!buffer || capacity < ChunkBytes || (reinterpret_cast<std::uintptr_t>(buffer) & 4095u))
            return Refuse(InvalidBuffer);
        std::uint64_t size = 0;
        if (!ops_.size(ops_.user, handle_, size) || size != m.bytes)
            return Refuse(SizeBefore);
        if (!ops_.beginHash(ops_.user))
            return Refuse(BeginHash);
        hashLive_ = true;
        while (offset_ < manifest_.bytes)
        {
            std::uint32_t fresh = 0;
            const bool created = ops_.createEvent(ops_.user, fresh);
            if (fresh && fresh != 0xffffffffu)
                event_ = fresh;
            if (!created || !event_)
                return Refuse(CreatePrivateEvent);
            const Submission r = ops_.submit(ops_.user, handle_, offset_, buffer_, ChunkBytes, event_);
            // Submission classification is deliberately distinct from the status word:
            // SDK ReadFile prewrites 103 even for some known nonqueued failures.
            if (r.kind == NotQueuedFailure)
            {
                if (r.observation.apiSucceeded || r.observation.error == 997u)
                {
                    ownRequestPending_ = true;
                    return Quarantine(SubmissionUnknown);
                }
                return Refuse(SubmissionFailed);
            }
            if (r.kind == UnknownSubmission)
            {
                ownRequestPending_ = true;
                return Quarantine(SubmissionUnknown);
            }
            if (r.kind != Immediate && r.kind != Queued)
            {
                ownRequestPending_ = true;
                return Quarantine(SubmissionUnknown);
            }
            Observation o = r.observation;
            if (r.kind == Queued)
            {
                // FALSE/997 describes submission, even if Internal has already become
                // terminal before submit returns. Always obtain completion semantics.
                ownRequestPending_ = true;
                o = ops_.observe(ops_.user, handle_, event_);
                if (o.status == PendingStatus)
                    return Quarantine(CompletionUnproven);
            }
            else if (o.status == PendingStatus)
            {
                ownRequestPending_ = true;
                return Quarantine(CompletionUnproven);
            }
            ownRequestPending_ = false;
            if (!o.apiSucceeded || static_cast<std::int32_t>(o.status) < 0)
                return Refuse(ReadFailed);
            const std::uint32_t remaining = manifest_.bytes - offset_;
            const std::uint32_t expected = remaining < ChunkBytes ? remaining : ChunkBytes;
            if (o.bytes != expected)
                return Refuse(ByteCount);
            if (offset_ == 0 && !ValidEnvelopePrefix(manifest_, buffer_, o.bytes))
                return Refuse(HeaderMismatch);
            if (!ops_.updateHash(ops_.user, buffer_, o.bytes))
                return Refuse(UpdateHash);
            offset_ += o.bytes;
            if (!CloseOwnEvent())
                return phase_;
        }
        unsigned char digest[32] = {};
        const FinishResult finalHash = ops_.finishHash(ops_.user, digest);
        hashLive_ = !finalHash.contextRetired;
        if (hashLive_)
        {
            failure_ = EndHash;
            phase_ = CleanupQuarantine;
            return phase_;
        }
        if (!finalHash.digestValid)
            return Refuse(EndHash);
        if (std::memcmp(digest, manifest_.sha256, sizeof(digest)) != 0)
            return Refuse(DigestMismatch);
        std::uint64_t finalSize = 0;
        if (!ops_.size(ops_.user, handle_, finalSize) || finalSize != manifest_.bytes)
            return Refuse(SizeAfter);
        phase_ = Verified;
        return phase_;
    }
    // A quarantined attempt can only become a fully cleaned refusal. It can
    // never resume hashing or authorize initialization after a failed wait.
    Phase DrainRefusal()
    {
        if (phase_ != PendingQuarantine && phase_ != CleanupQuarantine)
            return phase_;
        if (ownRequestPending_)
        {
            const Observation o = ops_.observe(ops_.user, handle_, event_);
            if (o.status == PendingStatus)
                return phase_;
            ownRequestPending_ = false;
        }
        phase_ = Running;
        return Refuse(failure_);
    }
    // Neither unknown/pending private I/O nor a retained event may escape to the
    // engine's initialization/error/close path. No method closes its source handle.
    bool MayReturnToEngine() const
    {
        return phase_ == Verified || phase_ == Consumed || phase_ == Rejected;
    }
    // The native initializer must consume this grant exactly once, after all
    // live caller/context/entry/provider guards have been revalidated.
    bool ConsumeVerification()
    {
        if (phase_ != Verified)
            return false;
        phase_ = Consumed;
        return true;
    }
    // Explicit successful-generation retirement only; failed and live requests stay sealed.
    bool RetireConsumed()
    {
        if (phase_ != Consumed || event_ || hashLive_ || ownRequestPending_)
            return false;
        handle_ = 0;
        offset_ = 0;
        buffer_ = 0;
        ops_ = Ops();
        std::memset(&manifest_, 0, sizeof(manifest_));
        failure_ = None;
        phase_ = Idle;
        return true;
    }

  private:
    bool BindingsComplete() const
    {
        return ops_.routeReady && ops_.size && ops_.beginHash && ops_.updateHash && ops_.finishHash &&
               ops_.createEvent && ops_.closeEvent && ops_.submit && ops_.observe;
    }
    Phase Quarantine(Failure f)
    {
        if (failure_ == None)
            failure_ = f;
        phase_ = PendingQuarantine;
        return phase_;
    }
    bool CloseOwnEvent()
    {
        if (!event_)
            return true;
        if (!ops_.closeEvent(ops_.user, event_))
        {
            if (failure_ == None)
                failure_ = ClosePrivateEvent;
            phase_ = CleanupQuarantine;
            return false;
        }
        event_ = 0;
        return true;
    }
    Phase Refuse(Failure f)
    {
        if (failure_ == None)
            failure_ = f;
        if (ownRequestPending_)
            return Quarantine(failure_);
        if (!CloseOwnEvent())
            return phase_;
        if (hashLive_)
        {
            const FinishResult discarded = ops_.finishHash(ops_.user, 0);
            hashLive_ = !discarded.contextRetired;
            if (hashLive_)
            {
                phase_ = CleanupQuarantine;
                return phase_;
            }
        }
        phase_ = Rejected;
        return phase_;
    }
    Reader(const Reader &);
    Reader &operator=(const Reader &);
    Phase phase_;
    Failure failure_;
    std::uint32_t handle_, offset_, event_;
    unsigned char *buffer_;
    bool hashLive_, ownRequestPending_;
    Ops ops_;
    Manifest manifest_;
};
} // namespace iw5_normal_file
