#pragma once

// Debug-link output (the kernel's DbgPrint) is queued and printed by a CodXe system thread: a plugin that hooks debug
// output can hold its caller for a long time, and that caller must never be a game thread or the title loader thread.
//
// CodxeDbgPrint formats into a stack buffer (no heap) and puts the line into a fixed queue without waiting; a full
// queue drops the line and counts it. Every DbgPrint in CodXe is this function: the macro below follows the SDK
// headers (pch.h, custom_maps/loader/loader_abi.h), and only common/log.cpp calls the kernel's DbgPrint.
#ifdef __cplusplus
extern "C"
{
#endif
void CodxeDbgPrint(const char *format, ...);
#ifdef __cplusplus
}
#endif

#ifdef DbgPrint
#undef DbgPrint
#endif
#define DbgPrint CodxeDbgPrint
