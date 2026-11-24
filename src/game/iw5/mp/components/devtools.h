#pragma once

#include "pch.h"

// Prints through the bounded menu log, only when DevToolsDiagnostics() is on (raw words, step traces).
extern "C" void DiagPrint(const char *format, ...);

namespace iw5
{
namespace mp
{
// Developer tools: a command mailbox the PC writes over the debug link, and a frame-time overlay (cx_drawfps).
// Both run from the per-frame screen draw on the main thread.
class DevTools : public Module
{
  public:
    DevTools();
    ~DevTools();

    static void OnDvarInit();
};

// The custom-map frame hook reports how long its periodic pass took; the overlay shows the longest per second.
void DevToolsNotePass(unsigned int milliseconds);

// Investigation reports (menu registry, GSC test dvars, map-load gametype) run only when codxe:\diagnostics.txt
// exists: each prints several debug lines, which cost tens of milliseconds while a debugger listens.
bool DevToolsDiagnostics();
} // namespace mp
} // namespace iw5
