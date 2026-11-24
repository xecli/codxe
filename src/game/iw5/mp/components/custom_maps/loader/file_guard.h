#pragma once
#include <cstddef>
#include <cstdint>
namespace iw5_native_guard
{
static const std::uint32_t Title = 0x415608CBu, Timestamp = 0x5B10A113u;
static const std::uint32_t HookGlobal = 0x825BEED4u, DefaultTable = 0x825BEEA4u;
struct Window
{
    std::uint32_t address;
    std::size_t bytes;
    const unsigned char *expected;
};
struct KernelSlot
{
    std::uint32_t offset, thunk, ordinal;
};
const Window *CodeWindows(std::size_t &count);
const KernelSlot *KernelSlots(std::size_t &count);
// Includes direct event/wait/error imports outside the file-hook table.
struct KernelImport
{
    std::uint32_t thunk, ordinal;
};
const KernelImport *RequiredKernelImports(std::size_t &count);
// All callbacks are read-only and must not throw. read must fail for any
// inaccessible byte. A matching table address is not proof of a kernel binding.
struct Callbacks
{
    void *user;
    bool (*identity)(void *, std::uint32_t &, std::uint32_t &);
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
    // Required independently qualified resolved-import check. Static effective
    // XEX pseudo-thunk bytes MUST NOT be accepted as live executable code.
    bool (*kernelBinding)(void *, std::uint32_t, std::uint32_t);
};
enum Result
{
    Ready,
    MissingCallbacks,
    IdentityUnavailable,
    WrongIdentity,
    CodeUnreadable,
    CodeMismatch,
    HookPointerUnreadable,
    HookPointerMismatch,
    HookTableUnreadable,
    HookTableMismatch,
    KernelBindingUnqualified,
    InstalledProfileMismatch
};
// Exact stateless checks run each invocation. Caller must call again before
// each private native I/O/request; never cache a successful result as readiness.
Result ValidateForIo(const Callbacks &callbacks);
// Explicit trusted post-link ownership, never substitutes returned read bytes.
struct InstalledHooks
{
    std::uint32_t moduleBegin, moduleBytes, headerHook, authHook, headerTrampoline, authTrampoline;
};
// Storage-only pre-title check: exact continuations and nonoverlapping module bounds.
// KernelBindingUnqualified is diagnostic success, never an I/O readiness grant.
Result CheckStaticOriginalStorage(const Callbacks &, const InstalledHooks &);
Result CheckInstalledCodeAndTable(const Callbacks &, const InstalledHooks &);
Result ValidateInstalledForIo(const Callbacks &, const InstalledHooks &);
// Diagnostic-only: success here never grants I/O; import binding is separate.
Result CheckCodeAndTable(const Callbacks &callbacks);
struct Probe
{
    Result codeAndTable;
    std::uint32_t title, timestamp, tablePointer;
    bool identityRead, tablePointerRead;
    struct Import
    {
        std::uint32_t thunk, ordinal, exportTarget;
        bool readable;
        unsigned char bytes[16];
    } imports[3];
};
// Same production sequencing, exposed for focused callback controls. Identity
// comes from the one code/table validation snapshot; never grants Ready.
void CaptureProbe(const Callbacks &, std::uint32_t (*resolveExport)(void *, std::uint32_t), Probe &);
#if defined(_XBOX)
// Bounded reads and GetProcAddress only. No thunk invocation, game file I/O,
// auth hook, provider, patch or installation. Never returns Ready as a grant.
void ProbeProduction(Probe &diagnostic);
void LogProductionProbe(const Probe &diagnostic);
#endif
} // namespace iw5_native_guard
