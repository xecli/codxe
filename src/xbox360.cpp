#include "pch.h"
#include "common/log.h"

namespace xbox
{
namespace
{

void *ResolveFunction(const char *moduleName, unsigned int ordinal)
{
    HMODULE moduleHandle = GetModuleHandle(moduleName);
    if (moduleHandle == nullptr)
        return nullptr;

    return GetProcAddress(moduleHandle, reinterpret_cast<const char *>(ordinal));
}

const DWORD XNOTIFY_DELAY_MS = 1000;

struct Notification
{
    volatile LONG inUse;
    WCHAR displayText[160];
};

Notification g_notifications[2];

/**
 * Check if we are running in Xenia Canary.
 *
 * https://github.com/xenia-canary/xenia-canary
 */
bool DetectXenia()
{
    // https://github.com/ClementDreptin/XexUtils/blob/ae8a8b832315678255c00d6a9b967a9136155503/src/Xam_.cpp#L168
    // https://github.com/RBEnhanced/RB3Enhanced/blob/106c4290ee4fc2a91da65f4092a2b881971dc59c/source/xbox360.c#L16

    return (reinterpret_cast<uintptr_t>(ResolveFunction("xam.xex", 1)) >> 24) != 0x81;
}

bool DetectDevkit()
{
    const DWORD HARDWARE_FLAG_NOT_RETAIL = 0x10;
    return (XboxHardwareInfo->Flags & HARDWARE_FLAG_NOT_RETAIL) != 0;
}

Environment DetectEnvironment()
{
    if (DetectXenia())
    {
        return ENVIRONMENT_XENIA;
    }

    return DetectDevkit() ? ENVIRONMENT_XBOX_DEVKIT : ENVIRONMENT_XBOX_RETAIL;
}

void CopyAsciiToWide(const char *source, WCHAR *destination, size_t destination_count)
{
    if (destination == nullptr || destination_count == 0)
    {
        return;
    }

    size_t i = 0;
    if (source != nullptr)
    {
        for (; source[i] != '\0' && i + 1 < destination_count; i++)
        {
            destination[i] = static_cast<unsigned char>(source[i]);
        }
    }

    destination[i] = L'\0';
}

DWORD WINAPI NotifyThread(void *argument)
{
    Notification *notification = static_cast<Notification *>(argument);

    Sleep(XNOTIFY_DELAY_MS);
    XNotifyQueueUI(XNOTIFYUI_TYPE_EXCLAIM, XUSER_INDEX_ANY, XNOTIFY_SYSTEM, notification->displayText, nullptr);
    InterlockedExchange(&notification->inUse, 0);
    return 0;
}
} // namespace

Environment GetEnvironment()
{
    static Environment environment = DetectEnvironment();
    return environment;
}

const char *GetEnvironmentName(Environment environment)
{
    switch (environment)
    {
    case ENVIRONMENT_XENIA:
        return "Xenia";
    case ENVIRONMENT_XBOX_DEVKIT:
        return "Xbox 360 Devkit";
    case ENVIRONMENT_XBOX_RETAIL:
        return "Xbox 360";
    default:
        assert(false);
        return "Unknown";
    }
}

void Notify(const char *message)
{
    assert(message != nullptr);

    Notification *notification = nullptr;
    for (size_t i = 0; i < ARRAYSIZE(g_notifications); i++)
    {
        if (InterlockedCompareExchange(&g_notifications[i].inUse, 1, 0) == 0)
        {
            notification = &g_notifications[i];
            break;
        }
    }

    if (notification == nullptr)
    {
        DbgPrint("[codxe] Notification queue is full.\n");
        return;
    }

    char branded_message[160];
    _snprintf_s(branded_message, sizeof(branded_message), _TRUNCATE, "CoD Xe: %s", message);
    CopyAsciiToWide(branded_message, notification->displayText, ARRAYSIZE(notification->displayText));

    HANDLE thread = nullptr;
    const NTSTATUS status =
        ExCreateThread(&thread, 0, nullptr, nullptr, NotifyThread, notification, EX_CREATE_FLAG_TITLE_EXEC);
    if (!NT_SUCCESS(status))
    {
        InterlockedExchange(&notification->inUse, 0);
        DbgPrint("[codxe] Failed to create notification thread: 0x%08X.\n", status);
        return;
    }

    CloseHandle(thread);
}

namespace
{
const unsigned NOTICE_KINDS = 4;
char g_noticeText[NOTICE_KINDS][64];
// per kind: 0 none yet, 1 written to the log and waiting for NoticesShow, 2 done
volatile LONG g_noticeState[NOTICE_KINDS] = {}, g_noticesShown = 0;

void PostNotice(const char *message)
{
    char branded[80];
    WCHAR wide[80];
    _snprintf_s(branded, sizeof(branded), _TRUNCATE, "CoD Xe: %s", message);
    CopyAsciiToWide(branded, wide, ARRAYSIZE(wide));
    XNotifyQueueUI(XNOTIFYUI_TYPE_EXCLAIM, XUSER_INDEX_ANY, XNOTIFY_SYSTEM, wide, nullptr); // XAM copies the text
}
} // namespace

void NoticeOnce(unsigned kind, const char *message)
{
    if (kind >= NOTICE_KINDS || !message || InterlockedCompareExchange(&g_noticeState[kind], 3, 0) != 0)
        return;
    codxe_log::Print("[codxe][Notice] %s\n", message);
    strncpy_s(g_noticeText[kind], sizeof(g_noticeText[kind]), message, _TRUNCATE);
    InterlockedExchange(&g_noticeState[kind], 1);
    if (g_noticesShown && InterlockedCompareExchange(&g_noticeState[kind], 2, 1) == 1)
        PostNotice(g_noticeText[kind]);
}

void NoticesShow()
{
    InterlockedExchange(&g_noticesShown, 1);
    for (unsigned kind = 0; kind < NOTICE_KINDS; ++kind)
        if (InterlockedCompareExchange(&g_noticeState[kind], 2, 1) == 1)
            PostNotice(g_noticeText[kind]);
}

void NoticesReset()
{
    InterlockedExchange(&g_noticesShown, 0);
    for (unsigned kind = 0; kind < NOTICE_KINDS; ++kind)
        InterlockedExchange(&g_noticeState[kind], 0);
}

} // namespace xbox
