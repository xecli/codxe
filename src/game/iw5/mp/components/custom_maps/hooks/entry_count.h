#pragma once
#include <xtl.h>
// Number of threads currently inside an entry of the custom-map menu. Defined in custom_maps.cpp, outside
// the state section.
extern "C" volatile LONG LoaderInside;
struct EntryInside
{
    EntryInside()
    {
        InterlockedIncrement(&LoaderInside);
    }
    ~EntryInside()
    {
        InterlockedDecrement(&LoaderInside);
    }

  private:
    EntryInside(const EntryInside &);
    EntryInside &operator=(const EntryInside &);
};
