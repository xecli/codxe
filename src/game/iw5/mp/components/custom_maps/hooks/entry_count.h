#pragma once
#include <xtl.h>
// Number of threads currently inside an entry of the custom-map menu. Defined in custom_maps.cpp, outside
// the state section.
// The count includes the game routines an entry wraps (the whole per-frame routine, the fastfile open and read
// start), so a thread of the title is inside for most of its frame.
extern "C" volatile LONG LoaderInside;
// Changes at every entry and every exit: the teardown tells threads that still run (it moves) from threads the
// title's exit has stopped where they were (it stays).
extern "C" volatile LONG LoaderEntryMoves;
struct EntryInside
{
    EntryInside()
    {
        InterlockedIncrement(&LoaderInside);
        InterlockedIncrement(&LoaderEntryMoves);
    }
    ~EntryInside()
    {
        InterlockedDecrement(&LoaderInside);
        InterlockedIncrement(&LoaderEntryMoves);
    }

  private:
    EntryInside(const EntryInside &);
    EntryInside &operator=(const EntryInside &);
};
