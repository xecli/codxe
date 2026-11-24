#pragma once
namespace iw5_normal_file
{
enum AdmissionState
{
    AdmissionReady,
    AdmissionBusy,
    AdmissionRefused
};
enum AdmissionReason
{
    AdmissionNone = 0,
    AdmissionLifetime,
    AdmissionBinding,
    AdmissionHooks,
    AdmissionGuard,
    AdmissionStateInvalid,
    AdmissionLockBusy,
    AdmissionCallsBusy,
    AdmissionManifest,
    AdmissionPrepare,
    AdmissionProbeState,
    AdmissionFrontend = 32,
    AdmissionDb,
    AdmissionFrame,
    AdmissionPhysicalInit,
    AdmissionPhysicalInspect,
    AdmissionCommand,
    AdmissionIdentity,
    AdmissionCallbacks = 64,
    AdmissionDeadline,
    AdmissionFrameLimit,
    AdmissionInvalidResult
};
struct AdmissionResult
{
    AdmissionState state;
    unsigned reason, detail;
    AdmissionResult(AdmissionState s = AdmissionReady, unsigned r = AdmissionNone, unsigned d = 0u)
        : state(s), reason(r), detail(d)
    {
    }
};
inline const char *AdmissionReasonName(unsigned reason)
{
    switch (reason)
    {
    case AdmissionNone:
        return "ready";
    case AdmissionLifetime:
        return "lifetime";
    case AdmissionBinding:
        return "static-binding";
    case AdmissionHooks:
        return "hooks";
    case AdmissionGuard:
        return "code-table";
    case AdmissionStateInvalid:
        return "native-state";
    case AdmissionLockBusy:
        return "admission-lock";
    case AdmissionCallsBusy:
        return "native-calls";
    case AdmissionManifest:
        return "manifest";
    case AdmissionPrepare:
        return "policy-prepare";
    case AdmissionProbeState:
        return "probe-state";
    case AdmissionFrontend:
        return "frontend";
    case AdmissionDb:
        return "db-ready";
    case AdmissionFrame:
        return "frame-owned";
    case AdmissionPhysicalInit:
        return "physical-init";
    case AdmissionPhysicalInspect:
        return "physical-inspect";
    case AdmissionCommand:
        return "command-register";
    case AdmissionIdentity:
        return "title-identity";
    case AdmissionCallbacks:
        return "callbacks";
    case AdmissionDeadline:
        return "deadline";
    case AdmissionFrameLimit:
        return "frame-limit";
    default:
        return "invalid-result";
    }
}
} // namespace iw5_normal_file
