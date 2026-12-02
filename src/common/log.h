#pragma once

// The log file a user can send: codxe:\codxe.log, with the previous launch kept as codxe.prev.log.
//
// Lines are copied into a fixed ring buffer by whoever logs (game threads and hooks included: no allocation, no file
// call), and one low-priority writer thread appends them to the file. The file holds no gamertag, XUID, console ID or
// network address.
//
// The debug link has its own fixed queue and system thread (see debug_link.h): nothing but that thread calls the
// kernel's DbgPrint.
namespace codxe_log
{
// Opens the log (rotating the previous one) and starts the writer thread. Called once per title launch (again after
// Stop); lines logged before it are not kept. Returns false when the file cannot be opened; logging then stays debug-link only.
bool Start(const char *product);

// Appends one line (a trailing newline is added when missing). level: 'E' error, 'W' warning, 'I' info, 'D' detail.
// Lines that report a refusal, failure or error are flushed to disk promptly.
void Line(char level, const char *text);

// Queues a formatted line for the debug link and appends it to the log as level 'I'.
void Print(const char *format, ...);

// Asks the writer to write and flush what is buffered now (before a risky step such as a map load).
void Flush();

// Flush, and wait (at most waitMs) until the writer has put every line logged so far on disk. For the line before a
// step that can stop the console: the log then ends with that line. Costs up to one writer tick (0.5 s); not for a
// frame.
void FlushNow(unsigned waitMs);

// While busy (a map load), the writer skips its timed writes; flushes still happen.
void SetBusy(bool busy);

// Stops the writer, which writes the rest, the "clean exit" line, flushes and closes the file. Called when the title
// exits; waits at most 2 s, because the writer's last file calls can wait for the title teardown. The next Start waits
// for a writer still closing its file.
void Stop();

// Stop, then wait until the writer thread and the debug-link thread have ended. Called once when the DLL unloads (or
// refuses to load).
void Shutdown();

// Starts the thread that prints queued debug-link lines. Called once when the DLL loads; lines queued before it are
// printed when it starts, lines after Shutdown are dropped.
void StartDebugLink();

// Queues one already formatted line for the debug link. Never waits; a full queue drops the line.
void DebugLine(const char *text);
} // namespace codxe_log
