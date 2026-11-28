#pragma once
// Included once in each translation unit of the custom-map menu, after its headers. From here on the
// unit's writable data (initialised or not, function statics included) goes into one linker section,
// between the markers defined in custom_maps.cpp, so that it can be put back to its start-up contents
// when the plugin is unloaded.
#pragma section(".cmst$m", read, write)
#pragma data_seg(".cmst$m")
#pragma bss_seg(".cmst$m")
// Every menu line goes through one bounded writer (custom_maps.cpp): at most a fixed number of lines per
// launch, then one line saying the limit was reached. Nothing the menu prints can grow without bound.
extern "C" void CustomMapsLog(const char *format, ...);
#ifdef DbgPrint
#undef DbgPrint
#endif
#define DbgPrint CustomMapsLog
// The same writer for the raw-word and step diagnostics: they print only with codxe:\diagnostics.txt present.
extern "C" void DiagPrint(const char *format, ...);
