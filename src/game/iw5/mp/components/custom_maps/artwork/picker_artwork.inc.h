// Included after concrete category1118 glue, before actual ServerFrameHook.
native_picker::ArtworkOps PickerArtworkOps = {};
native_picker::FrontendLoadOps PickerFrontendOps = {};
native_picker::NativeCategoryArtwork *PickerNativeArtwork = 0;
native_picker::NativeFrontendLoad *PickerFrontendLoad = 0;
__declspec(align(16)) unsigned char PickerArtworkStorage[(sizeof(native_picker::NativeCategoryArtwork) + 15u) & ~15u];
__declspec(align(16)) unsigned char PickerFrontendStorage[(sizeof(native_picker::NativeFrontendLoad) + 15u) & ~15u];
bool PickerArtworkConstructed = false, PickerArtworkBound = false, PickerArtworkCompleted = false,
     PickerArtworkFailed = false, PickerArtworkResolving = false, PickerArtworkRunning = false;
native_picker::UiReadState PickerArtworkCompletion(void *, native_picker::ArtworkCompletion &out)
{
    out = native_picker::ArtworkCompletion();
    FrontendObservation observed = {};
    if (!NativeFrontendArtworkObservation(observed))
        return native_picker::UiPending;
    out.authenticated = PickerArtworkBound && FrontendArtworkBinding();
    out.bound = observed.bound;
    out.attempted = observed.attempted;
    out.active = observed.active;
    out.completed = observed.completed;
    out.failed = observed.failed;
    out.consumed = observed.requestPhase == Consumed;
    out.generation = observed.generation;
    out.observedHeaders = observed.observedHeaders;
    out.ownedHeaders = observed.ownedHeaders;
    out.initializedAuth = observed.initializedAuth;
    out.completedHeaders = observed.completedHeaders;
    return native_picker::UiReady;
}
native_picker::UiReadState PickerArtworkProviderGuard(void *, unsigned client)
{
    if (client != 0u)
        return native_picker::UiRefused;
    if (!PickerCategoryBaseReady())
        return native_picker::UiPending;
    const EngineCheck queues = ServerQueues();
    if (queues != EngineReady)
        return queues == EngineBusy ? native_picker::UiPending : native_picker::UiRefused;
    const EngineCheck db = ServerDbState(false);
    if (db != EngineReady)
        return db == EngineBusy ? native_picker::UiPending : native_picker::UiRefused;
    return PickerCategoryBaseReady() ? native_picker::UiReady : native_picker::UiPending;
}
native_picker::UiReadState PickerArtworkLookup(void *, unsigned type, const char *name, std::uint32_t &out)
{
    out = 0;
    const bool allowed = name && ((type == 5u && !std::strcmp(name, "iw5_custom_maps_category")) ||
                                  (type == 7u && !std::strcmp(name, "iw5_custom_maps_2d")) ||
                                  (type == 8u && !std::strcmp(name, "iw5_custom_maps_category_image")));
    if (!allowed)
        return native_picker::UiRefused;
    native_picker::UiReadState state = PickerArtworkProviderGuard(0, 0u);
    if (state != native_picker::UiReady)
        return state;
    const MapValidationOps ops = {0, MapRead};
    if (ValidateMapLookupCode(ops).code)
        return native_picker::UiRefused;
    typedef void *(*Find)(unsigned, const char *, int);
    const std::uint32_t found = reinterpret_cast<std::uint32_t>(reinterpret_cast<Find>(0x821EEBF0u)(type, name, 0));
    state = PickerArtworkProviderGuard(0, 0u);
    if (state != native_picker::UiReady)
        return state;
    if (ValidateMapLookupCode(ops).code || !found || ValidateMapLookupName(ops, type, found, name).code)
        return native_picker::UiRefused;
    out = found;
    return native_picker::UiReady;
}
native_picker::UiReadState PickerArtworkOuterReady(void *)
{
    if (!StaticActive || !StaticBound || !ServerOwner(0) || !ServerFrameOwned() || !ServerIdentity() ||
        !PickerCategoryBindings())
        return native_picker::UiPending;
    if (InterlockedCompareExchange(&FrameBusy, 0, 0) || InterlockedCompareExchange(&PickerSelectionBusy, 0, 0) ||
        InterlockedCompareExchange(&CommandCalls, 0, 0) || InterlockedCompareExchange(&ActivationClaim, 0, 0))
        return native_picker::UiPending;
    std::uint32_t client = ~0u, connection = ~0u, owner = 0;
    if (!Word(0x836E5AF8u, client) || client || !Word(0x8271366Cu, connection) || connection ||
        !Word(0x831020E0u, owner) || owner != GetCurrentThreadId())
        return native_picker::UiPending;
    const AdmissionResult privateState = NativeFrontendArtworkAdmission();
    if (privateState.state != AdmissionReady)
        return privateState.state == AdmissionBusy ? native_picker::UiPending : native_picker::UiRefused;
    // The frontend package loads from any frontend menu: in the frontend, no map list open (Frontend).
    // ServerEnvironment then qualifies application queues and full recognized-phase header-ready
    // DB/event/readers. It does not substitute a fabricated readerphase0 or a boolean implementation intention.
    {
        const FrontendState frontend = Frontend();
        PickerTrace(6u, "frontend-wait", frontend.code, frontend.depth, frontend.connection);
        if (frontend.code != FrontendQuiet)
            return native_picker::UiPending;
    }
    const EngineCheck environment = ServerEnvironment(0, false);
    if (environment != EngineReady)
        return environment == EngineBusy ? native_picker::UiPending : native_picker::UiRefused;
    for (unsigned i = 0; i < sizeof(native_picker::FrontendCodeWindows) / sizeof(native_picker::FrontendCodeWindows[0]);
         ++i)
    {
        const native_picker::FrontendCodeWindow &w = native_picker::FrontendCodeWindows[i];
        if (!PickerExactRange(w.address, w.code, w.bytes))
            return native_picker::UiRefused;
    }
    if (PickerInstalled)
        return native_picker::UiRefused;
    native_picker::UiDualSnapshot now = {};
    native_picker::ReadOnlyUiDualAdapter reader(PickerCategoryReadOps, PickerProfileAuthority);
    native_picker::UiReadState state = reader.Inspect(0u, now);
    if (state != native_picker::UiReady)
        return state;
    native_picker::NativeUiDualOpen original(PickerCategoryReadOps, PickerProfileAuthority);
    state = original.Inactive(now);
    if (state != native_picker::UiReady)
        return state;
    if (InterlockedCompareExchange(&FrameBusy, 0, 0) || InterlockedCompareExchange(&PickerSelectionBusy, 0, 0) ||
        InterlockedCompareExchange(&CommandCalls, 0, 0) || InterlockedCompareExchange(&ActivationClaim, 0, 0))
        return native_picker::UiPending;
    return PickerCategoryBaseReady() ? native_picker::UiReady : native_picker::UiPending;
}
native_picker::UiReadState PickerArtworkOuterGuard(void *u, unsigned client)
{
    return client == 0u ? PickerArtworkOuterReady(u) : native_picker::UiRefused;
}
bool InitializePickerArtwork()
{
    if (PickerArtworkConstructed)
        return true;
    if (!InitializePicker())
        return false;
    PickerArtworkOps.ui = PickerCategoryReadOps;
    PickerArtworkOps.ui.guard = PickerArtworkProviderGuard;
    PickerArtworkOps.completion = PickerArtworkCompletion;
    PickerArtworkOps.lookup = PickerArtworkLookup;
    PickerNativeArtwork = new (PickerArtworkStorage) native_picker::NativeCategoryArtwork(PickerArtworkOps);
    PickerFrontendOps.ui = PickerCategoryReadOps;
    PickerFrontendOps.ui.guard = PickerArtworkOuterGuard;
    PickerFrontendOps.completion = PickerArtworkCompletion;
    PickerFrontendOps.admit = PickerArtworkOuterReady;
    PickerFrontendOps.load = native_picker::LoadNativeFrontend;
    PickerFrontendLoad = new (PickerFrontendStorage) native_picker::NativeFrontendLoad(PickerFrontendOps);
    PickerArtworkConstructed = true;
    return true;
}
native_picker::UiReadState PickerQualifyArtwork()
{
    if (!PickerArtworkConstructed || !PickerNativeArtwork || !PickerArtworkCompleted || PickerArtworkRunning)
        return native_picker::UiPending;
    // Logical same-owner reentry latch only, never an engine/admission mutex.
    if (PickerArtworkResolving)
        return native_picker::UiPending;
    PickerArtworkResolving = true;
    native_picker::ArtworkProviders providers = {};
    const native_picker::UiReadState state = PickerNativeArtwork->Resolve(providers);
    PickerArtworkResolving = false;
    return state;
}
struct PickerArtworkCallerScope
{
    bool &flag;
    explicit PickerArtworkCallerScope(bool &v) : flag(v)
    {
        flag = true;
    }
    ~PickerArtworkCallerScope()
    {
        flag = false;
    }

  private:
    PickerArtworkCallerScope(const PickerArtworkCallerScope &);
    PickerArtworkCallerScope &operator=(const PickerArtworkCallerScope &);
};
void PickerArtworkFrame()
{
    if (PickerArtworkRunning || PickerArtworkFailed || PickerArtworkCompleted)
        return;
    if (!InitializePickerArtwork())
    {
        PickerTrace(4u, "frontend-package", 1u, 0u, 0u);
        return;
    }
    PickerArtworkCallerScope caller(PickerArtworkRunning);
    if (!PickerArtworkBound)
    {
        const native_picker::UiReadState safe = PickerArtworkOuterReady(0);
        if (safe == native_picker::UiPending)
        {
            PickerTrace(4u, "frontend-package", 2u, 0u, 0u);
            return;
        }
        if (safe != native_picker::UiReady)
        {
            PickerArtworkFailed = true;
            PickerTrace(4u, "frontend-package", 3u, static_cast<unsigned>(safe), 0u);
            return;
        }
        const ManifestEntry &manifest = FrontendArtworkManifest();
        const ManifestEntry(&pair)[2] = FixedManifestPair();
        const bool lifetime = Inside(reinterpret_cast<std::uint32_t>(&manifest), sizeof(manifest)) &&
                              Inside(reinterpret_cast<std::uint32_t>(&pair), sizeof(pair));
        const AdmissionResult bound = TryArmFrontendArtwork(manifest, pair, Hooks, lifetime, FrontendArtworkBinding());
        if (bound.state == AdmissionBusy)
        {
            PickerTrace(4u, "frontend-package", 4u, bound.reason, bound.detail);
            return;
        }
        if (bound.state != AdmissionReady)
        {
            PickerArtworkFailed = true;
            PickerTrace(4u, "frontend-package", 5u, bound.reason, bound.detail);
            return;
        }
        PickerArtworkBound = true;
        PickerTrace(4u, "frontend-package", 6u, 0u, 0u);
    }
    const native_picker::UiReadState result = PickerFrontendLoad->Run();
    // 7 = load requested or still loading, 8 = loaded, 9 = refused.
    PickerTrace(4u, "frontend-package",
                result == native_picker::UiReady     ? 8u
                : result == native_picker::UiRefused ? 9u
                                                     : 7u,
                static_cast<unsigned>(result), 0u);
    if (result == native_picker::UiReady)
        PickerArtworkCompleted = true;
    else if (result == native_picker::UiRefused)
        PickerArtworkFailed = true;
}
