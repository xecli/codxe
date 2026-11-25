#pragma once

// The log file a user can send: codxe:\codxe.log, with the previous launch kept as codxe.prev.log.
//
// Lines are copied into a fixed ring buffer by whoever logs (game threads and hooks included: no allocation, no file
// call), and one low-priority writer thread appends them to the file. DbgPrint is unchanged: callers still print to
// the debug link themselves. The file holds no gamertag, XUID, console ID or network address.
namespace codxe_log
{
// Opens the log (rotating the previous one) and starts the writer thread. Safe to call once; lines logged before it
// are not kept. Returns false when the file cannot be opened; logging then stays debug-link only.
bool Start(const char *product);

// Appends one line (a trailing newline is added when missing). level: 'E' error, 'W' warning, 'I' info, 'D' detail.
// Lines that report a refusal, failure or error are flushed to disk promptly.
void Line(char level, const char *text);

// Prints a formatted line to the debug link (DbgPrint) and appends it to the log as level 'I'.
void Print(const char *format, ...);

// Asks the writer to write and flush what is buffered now (before a risky step such as a map load).
void Flush();

// While busy (a map load), the writer skips its timed writes; flushes still happen.
void SetBusy(bool busy);

// Writes the "clean exit" line, flushes and stops the writer. Called when the plugin unloads.
void Stop();
} // namespace codxe_log
