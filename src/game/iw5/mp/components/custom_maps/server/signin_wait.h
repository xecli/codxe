#pragma once
#include "server_policy.h"
namespace iw5_normal_file
{
enum SigninWaitCode
{
    SigninNotApplicable,
    SigninReady,
    SigninBusy,
    SigninWrongOwner,
    SigninBadCallbacks,
    SigninControllerIdentity,
    SigninUnsupportedController,
    SigninStateIdentity
};
struct SigninWaitResult
{
    SigninWaitCode code;
    int value;
};
struct SigninWaitOps
{
    void *user;
    bool (*owner)(void *);
    bool (*identity)(void *);
    int (*controller)(void *);
    int (*signin)(void *, int);
};
// Caller retains existing identity, context and native-readiness admission first.
// This helper adds only the exact first-load post-setup signed-out wait.
inline SigninWaitResult CheckPostSetupSignin(const EngineStartResult &state, unsigned load, bool nullContext,
                                             bool started, const SigninWaitOps &o)
{
    SigninWaitResult r = {SigninNotApplicable, 0};
    if (load != 1u || !nullContext || started || state.phase != EngineSettings || state.setupCalls != 1u ||
        state.startCalls != 0u)
        return r;
    if (!o.owner || !o.identity || !o.controller || !o.signin)
    {
        r.code = SigninBadCallbacks;
        return r;
    }
    if (!o.owner(o.user))
    {
        r.code = SigninWrongOwner;
        return r;
    }
    const int controller = o.controller(o.user);
    if (!o.identity(o.user))
    {
        r.code = SigninControllerIdentity;
        return r;
    }
    if (controller != 0)
    {
        r.code = SigninUnsupportedController;
        r.value = controller;
        return r;
    }
    const int signin = o.signin(o.user, controller);
    if (!o.identity(o.user))
    {
        r.code = SigninStateIdentity;
        return r;
    }
    r.code = signin <= 0 ? SigninBusy : SigninReady;
    r.value = signin;
    return r;
}
} // namespace iw5_normal_file
