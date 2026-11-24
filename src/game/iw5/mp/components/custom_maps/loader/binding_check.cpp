#include "binding_check.h"
#include "module_binding.h"
#include "console_binding.h"
#if defined(_XBOX)
#include "loader_abi.h"
#include <ppcintrinsics.h>
extern "C" NTSYSAPI DWORD NTAPI KeGetCurrentProcessType(VOID);
extern "C" NTSYSAPI PVOID NTAPI XexPcToFileHeader(IN PVOID address, OUT PVOID *loaderEntry);
#include "../hooks/resident_state.h"
namespace iw5_normal_file
{
namespace
{
struct AttestedModule
{
    std::uint32_t node, base, bytes, checksum, flags, stamp;
};
struct AttestationState
{
    iw5_native_guard::InstalledHooks hooks;
    AttestedModule resident;
};
// One line per refused gate, bounded: the checks below run on every native operation.
volatile LONG GateLines = 0;
void GateRefused(const char *gate, std::uint32_t a, std::uint32_t b, std::uint32_t c)
{
    if (InterlockedIncrement(&GateLines) <= 24)
        DbgPrint("[codxe][IW5][CustomMaps] gate=%s refused a=%08X b=%08X c=%08X\n", gate, a, b, c);
}
AttestationState State = {};
volatile LONG Initialization = 0, Busy = 0;
bool ReadAttestedMemory(void *, std::uint32_t address, unsigned char *out, std::size_t n)
{
    if (!out || !n || n > 0x10000u || address > 0xFFFFFFFFu - static_cast<std::uint32_t>(n - 1u))
        return false;
    // Validity is per page: one MmIsAddressValid per 4 KB page the range touches, not one per byte.
    const std::uint32_t lastPage = (address + static_cast<std::uint32_t>(n - 1u)) & 0xFFFFF000u;
    for (std::uint32_t page = address & 0xFFFFF000u;; page += 0x1000u)
    {
        if (!MmIsAddressValid(reinterpret_cast<void *>(page < address ? address : page)))
            return false;
        if (page >= lastPage)
            break;
    }
    const volatile unsigned char *p = reinterpret_cast<const volatile unsigned char *>(address);
    for (std::size_t i = 0; i < n; ++i)
        out[i] = p[i];
    return true;
}
bool ModuleReadNode(std::uint32_t node, AttestedModule &out);
bool ModuleRead(const char *name, AttestedModule &out)
{
    const HMODULE handle = GetModuleHandleA(name);
    if (!handle)
        return false;
    return ModuleReadNode(reinterpret_cast<std::uint32_t>(handle), out);
}
bool ModuleReadNode(std::uint32_t node, AttestedModule &out)
{
    unsigned char bytes[0x64];
    if (!node)
        return false;
    if (!ReadAttestedMemory(0, node, bytes, sizeof(bytes)))
        return false;
    out.node = node;
    out.base = PhysicalBe32(bytes + 0x1Cu);
    out.bytes = PhysicalBe32(bytes + 0x20u);
    out.checksum = PhysicalBe32(bytes + 0x48u);
    out.flags = PhysicalBe32(bytes + 0x4Cu);
    out.stamp = PhysicalBe32(bytes + 0x50u);
    return out.base && out.bytes && static_cast<std::uint64_t>(out.base) + out.bytes <= 0x100000000ULL;
}
bool SameAttestedModule(const AttestedModule &a, const AttestedModule &b)
{
    return a.node == b.node && a.base == b.base && a.bytes == b.bytes && a.checksum == b.checksum &&
           a.flags == b.flags && a.stamp == b.stamp;
}
bool InAttestedModule(const AttestedModule &m, std::uint32_t p, std::size_t n)
{
    return n && p >= m.base && n <= m.bytes && p - m.base <= m.bytes - n;
}
bool ReadAttestedIdentity(void *user, std::uint32_t &title, std::uint32_t &stamp)
{
    const AttestationState &state = *static_cast<const AttestationState *>(user);
    if (!ReadPhysicalTitleIdentity(title, stamp))
        return false;
    AttestedModule kernel = {}, resident = {};
    if (!ModuleRead("xboxkrnl.exe", kernel))
    {
        GateRefused("kernel-module-read", 0u, 0u, 0u);
        return false;
    }
    if (!ModuleReadNode(state.resident.node, resident))
    {
        GateRefused("resident-module-read", state.resident.node, 0u, 0u);
        return false;
    }
    if (!(kernel.base == 0x80040000u && kernel.bytes == 0x001B0000u && kernel.stamp == 0x5DAA916Bu &&
          kernel.checksum == 0x0016B651u))
    {
        GateRefused("kernel-identity", kernel.bytes, kernel.stamp, kernel.checksum);
        return false;
    }
    if (!(SameAttestedModule(resident, state.resident) && resident.base == state.hooks.moduleBegin &&
          resident.bytes == state.hooks.moduleBytes))
    {
        GateRefused("resident-identity", resident.base, resident.bytes, resident.stamp);
        return false;
    }
    return true;
}
std::uint32_t ResolveAttestedOrdinal(void *, std::uint32_t ordinal)
{
    const HMODULE kernel = GetModuleHandleA("xboxkrnl.exe");
    return kernel ? reinterpret_cast<std::uint32_t>(GetProcAddress(kernel, reinterpret_cast<LPCSTR>(ordinal))) : 0u;
}
bool CheckAttestedBinding(void *, std::uint32_t thunk, std::uint32_t ordinal)
{
    const PhysicalBindingOps ops = {0, ReadAttestedMemory, ResolveAttestedOrdinal};
    return PhysicalKernelBinding(ops, thunk, ordinal);
}
bool ValidateAttestation(AttestationState &state)
{
    const iw5_native_guard::Callbacks callbacks = {&state, ReadAttestedIdentity, ReadAttestedMemory,
                                                   CheckAttestedBinding};
    const iw5_native_guard::Result result = iw5_native_guard::ValidateInstalledForIo(callbacks, state.hooks);
    // Result: 2 identity, 3 wrong identity, 4/5 engine code, 6-9 file hook table, 10 kernel import, 11 own hooks.
    if (result != iw5_native_guard::Ready)
        GateRefused("validate-installed-for-io", static_cast<std::uint32_t>(result), state.hooks.moduleBegin,
                    state.hooks.moduleBytes);
    return result == iw5_native_guard::Ready;
}
class AttestationLock
{
  public:
    AttestationLock() : held_(InterlockedCompareExchange(&Busy, 1, 0) == 0)
    {
    }
    ~AttestationLock()
    {
        if (held_)
        {
            __sync();
            InterlockedExchange(&Busy, 0);
        }
    }
    bool held() const
    {
        return held_;
    }

  private:
    bool held_;
    AttestationLock(const AttestationLock &);
    AttestationLock &operator=(const AttestationLock &);
};
} // namespace
std::uint32_t ResidentModuleNode(const void *codeAddress)
{
    PVOID entry = 0;
    DiagPrint("[codxe][IW5][CustomMaps] step=module-lookup address=%08X\n",
             reinterpret_cast<std::uint32_t>(codeAddress));
    if (!codeAddress || !XexPcToFileHeader(const_cast<PVOID>(codeAddress), &entry))
        return 0u;
    DiagPrint("[codxe][IW5][CustomMaps] step=module-lookup-done node=%08X\n", reinterpret_cast<std::uint32_t>(entry));
    return reinterpret_cast<std::uint32_t>(entry);
}
bool ReadPhysicalTitleIdentity(std::uint32_t &title, std::uint32_t &stamp)
{
    title = XamGetCurrentTitleId();
    stamp = 0;
    AttestedModule game = {};
    static volatile LONG entered = 0;
    if (InterlockedCompareExchange(&entered, 1, 0) == 0)
        DiagPrint("[codxe][IW5][CustomMaps] step=title-identity-read\n");
    const std::uint32_t process = KeGetCurrentProcessType();
    if (process != 1u || title != iw5_native_guard::Title || !ModuleRead(0, game))
    {
        GateRefused("title-process", process, title, 0u);
        return false;
    }
    stamp = game.stamp;
    // The stock TU24 title reports the same image size and loader checksum as the 1678 title file
    // (observed on hardware), so both are required again; the values are still printed once.
    static volatile LONG reported = 0;
    if (InterlockedCompareExchange(&reported, 1, 0) == 0)
        DiagPrint("[codxe][IW5][CustomMaps] title-module base=%08X bytes=%08X checksum=%08X stamp=%08X (1678 title: "
                 "bytes=020A0000 checksum=00000000)\n",
                 game.base, game.bytes, game.checksum, game.stamp);
    if (!(game.base == 0x82000000u && game.bytes == 0x020A0000u && game.stamp == iw5_native_guard::Timestamp &&
          game.checksum == 0u))
    {
        GateRefused("title-identity", game.base, game.stamp, game.bytes);
        return false;
    }
    return true;
}
bool InitializePhysicalAttestation(const PhysicalAttestationConfig &config)
{
    // A failed initialization remains refused. No later attempt can replace the
    // pinned module/hooks after a partial or foreign title initialization.
    if (InterlockedCompareExchange(&Initialization, 1, 0) != 0)
        return false;
    if (!config.hooks.moduleBegin || !config.hooks.moduleBytes)
    {
        GateRefused("physical-init-hooks", config.hooks.moduleBegin, config.hooks.moduleBytes, 0u);
        return false;
    }
    AttestationState candidate = {};
    candidate.hooks = config.hooks;
    const std::uint32_t node = config.residentNode;
    DiagPrint("[codxe][IW5][CustomMaps] step=physical-init-read-module node=%08X\n", node);
    if (!ModuleReadNode(node, candidate.resident))
    {
        GateRefused("physical-init-module", node, 0u, 0u);
        return false;
    }
    DiagPrint("[codxe][IW5][CustomMaps] step=physical-init-module-read base=%08X bytes=%08X stamp=%08X\n",
             candidate.resident.base, candidate.resident.bytes, candidate.resident.stamp);
    if (candidate.resident.base != candidate.hooks.moduleBegin ||
        candidate.resident.bytes != candidate.hooks.moduleBytes)
    {
        GateRefused("physical-init-extent", candidate.resident.base, candidate.resident.bytes,
                    candidate.hooks.moduleBegin);
        return false;
    }
    if (!InAttestedModule(candidate.resident, reinterpret_cast<std::uint32_t>(&AttestNativeSnapshot), 4u) ||
        !InAttestedModule(candidate.resident, reinterpret_cast<std::uint32_t>(&InitializePhysicalAttestation), 4u))
    {
        GateRefused("physical-init-code-inside", candidate.resident.base, candidate.resident.bytes,
                    reinterpret_cast<std::uint32_t>(&AttestNativeSnapshot));
        return false;
    }
    DiagPrint("[codxe][IW5][CustomMaps] step=physical-init-validate\n");
    if (!ValidateAttestation(candidate))
        return false;
    State = candidate;
    __sync();
    InterlockedExchange(&Initialization, 2);
    DiagPrint("[codxe][Loader] physical-binding-ready module=%08X bytes=%08X title=%08X\n", State.resident.base,
             State.resident.bytes, iw5_native_guard::Title);
    return true;
}
bool AttestNativeSnapshot(NativeOperation operation)
{
    const unsigned op = static_cast<unsigned>(operation);
    if (!((op >= 1u && op <= 5u) || op == 7u) || InterlockedCompareExchange(&Initialization, 0, 0) != 2)
        return false;
    AttestationLock lock;
    if (!lock.held())
        return false;
    __sync();
    // This executes all current identity, engine code/table, installed hook,
    // resolved import and exact kernel target checks anew for each operation.
    // Caller/record/handle/generation ownership remains the existing Gate's job.
    return ValidateAttestation(State);
}
} // namespace iw5_normal_file
#endif
