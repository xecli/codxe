#pragma once
#include <cstddef>

namespace iw5_custom_map_menu
{
// One CoD Xe ticker entry as a line of the TU24 newsfeed text (news/mp_newsfeed1.news layout: CR LF lines).
//
// The ticker (0x82308660) draws a line with the byte count from its cursor to the line break as the character limit.
// The text routines count only glyphs against that limit (0x82407B00): a colour code (^ and 0..;) and CR or LF are
// not counted, so a line with k colour codes is drawn 2k glyphs past its end, on a new row (the line break), into the
// next line; while an entry slides in or out those letters showed. Stock lines have no colour codes. After the
// CR LF, 2k spaces are therefore written: they are the glyphs drawn past the end (blank), and the ticker's advance
// (0x82187940) skips them, since the next message starts at the first letter or digit.
// Returns the new length, or n unchanged when the line does not fit in capacity (with its terminator).
inline unsigned TickerColourCodes(const char *line)
{
    unsigned codes = 0;
    for (const char *p = line; *p; ++p)
    {
        if (p[0] == '^' && p[1] && p[1] != '^' && p[1] >= '0' && p[1] <= ';')
        {
            ++codes;
            ++p;
        }
    }
    return codes;
}
inline unsigned TickerAppendLine(char *out, unsigned n, unsigned capacity, const char *line)
{
    std::size_t m = 0;
    while (line[m])
        ++m;
    const unsigned pad = 2u * TickerColourCodes(line);
    if (n + m + 2u + pad + 1u > capacity)
        return n;
    for (std::size_t i = 0; i < m; ++i)
        out[n++] = line[i];
    out[n++] = '\r';
    out[n++] = '\n';
    for (unsigned i = 0; i < pad; ++i)
        out[n++] = ' ';
    out[n] = 0;
    return n;
}
} // namespace iw5_custom_map_menu
