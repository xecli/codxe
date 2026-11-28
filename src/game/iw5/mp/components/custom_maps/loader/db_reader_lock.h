#pragma once
#include <cstdint>
namespace iw5_normal_file
{
enum DbTryReadResult
{
    DbReadInvalid,
    DbReadBusy,
    DbReadHeld,
    DbReadReleased,
    DbReadQuarantined
};
struct DbTryReadOps
{
    void *user;
    std::int32_t (*readersCAS)(void *, std::int32_t desired, std::int32_t expected);
    std::int32_t (*writersAtomic)(void *);
    void (*fullFence)(void *);
};
// One bounded attempt, owning at most its own +1 reader count. Atomic callbacks
// and fullFence must implement the fixed stock DB reader/writer contract.
// A held/quarantined object must never be discarded back to the engine.
class DbTryReadLease
{
    DbTryReadOps ops_;
    bool attempted_, held_, quarantined_;
    DbTryReadResult quarantine()
    {
        quarantined_ = true;
        return DbReadQuarantined;
    }

  public:
    DbTryReadLease() : ops_(), attempted_(false), held_(false), quarantined_(false)
    {
    }
    bool held() const
    {
        return held_;
    }
    bool quarantined() const
    {
        return quarantined_;
    }
    DbTryReadResult acquire(const DbTryReadOps &o)
    {
        if (attempted_)
            return held_ ? quarantine() : DbReadInvalid;
        attempted_ = true;
        if (!o.readersCAS || !o.writersAtomic || !o.fullFence)
            return DbReadInvalid;
        for (unsigned attempt = 0; attempt < 8u; ++attempt)
        {
            const std::int32_t readers = o.readersCAS(o.user, 0, 0);
            if (readers < 0 || readers == 0x7fffffff)
                return DbReadInvalid;
            if (o.readersCAS(o.user, readers + 1, readers) != readers)
                continue;
            ops_ = o;
            held_ = true;
            // Full Store->Load order: publish own reader before examining writer count.
            ops_.fullFence(ops_.user);
            const std::int32_t writers = ops_.writersAtomic(ops_.user);
            if (writers)
            {
                const DbTryReadResult released = release();
                if (released != DbReadReleased)
                    return released;
                return writers < 0 ? DbReadInvalid : DbReadBusy;
            }
            // Acquire order also keeps all subsequent entry/bucket reads after admission.
            ops_.fullFence(ops_.user);
            return DbReadHeld;
        }
        return DbReadBusy;
    }
    DbTryReadResult release()
    {
        if (quarantined_)
            return DbReadQuarantined;
        if (!held_)
            return DbReadInvalid;
        // Entry reads must finish before any writer can observe our decrement.
        ops_.fullFence(ops_.user);
        // The count this lease owns is always given back. A failed exchange only means another thread changed the
        // count in between (that thread made progress), so the decrement is tried again without a limit: giving up
        // would leave the count one too high and every later writer waiting. Only a count that is not positive is
        // refused; nothing is owed then.
        for (;;)
        {
            const std::int32_t readers = ops_.readersCAS(ops_.user, 0, 0);
            if (readers <= 0)
                return quarantine();
            if (ops_.readersCAS(ops_.user, readers - 1, readers) != readers)
                continue;
            held_ = false;
            ops_.fullFence(ops_.user);
            return DbReadReleased;
        }
    }

  private:
    DbTryReadLease(const DbTryReadLease &);
    DbTryReadLease &operator=(const DbTryReadLease &);
};
} // namespace iw5_normal_file
