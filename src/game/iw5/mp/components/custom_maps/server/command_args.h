#pragma once
#include <cstddef>
#include <cstdint>

// TU24 console command arguments. The engine's CmdArgs (nesting at +0, argc[8] at +0x44, argv[8] at +0x64) is
// the global at 0x83001F50; command handlers read it inline. The window below is the stock "set" handler at
// 0x822A35F0 doing exactly that (lis/addi of 0x83001F50, argc[nesting] at +0x44, argv[nesting] at +0x64; the
// "unbind" handler at 0x8216F2D0 reads it the same way). It is compared before the structure is used.
namespace iw5_custom_map_menu
{
const std::uint32_t CommandArgsAddress = 0x83001F50u;
const std::uint32_t CommandArgsArgcOffset = 0x44u;
const std::uint32_t CommandArgsArgvOffset = 0x64u;
const std::uint32_t CommandArgsMaxNesting = 7u;
static const unsigned char CommandArgsReaderBytes[] = {
    0x3d, 0x60, 0x83, 0x00, 0x3b, 0xeb, 0x1f, 0x50, 0x39, 0x3f, 0x00, 0x44, 0x81, 0x6b, 0x1f,
    0x50, 0x55, 0x6a, 0x10, 0x3a, 0x7d, 0x6a, 0x48, 0x2e, 0x2f, 0x0b, 0x00, 0x03, 0x41, 0x98,
    0x00, 0x78, 0x3d, 0x20, 0x82, 0x07, 0x2f, 0x0b, 0x00, 0x01, 0x3b, 0xc9, 0x11, 0xa0, 0x40,
    0x99, 0x00, 0x14, 0x39, 0x7f, 0x00, 0x64, 0x7d, 0x4a, 0x58, 0x2e, 0x80, 0x6a, 0x00, 0x04};
struct CommandArgsWindow
{
    std::uint32_t address;
    std::size_t count;
    const unsigned char *bytes;
};
static const CommandArgsWindow CommandArgsReader = {0x822a35f0u, sizeof(CommandArgsReaderBytes),
                                                    CommandArgsReaderBytes};
} // namespace iw5_custom_map_menu
