#pragma once
namespace iw5_normal_file
{
// Row arithmetic of the extra CUSTOM MAPS row. The stock map list has BONUS MAPS at row 0 (when shown) and
// the maps after it. The custom row is inserted at CustomRowIndex; maps from there on move down by one.
// Every answer is the stock answer when the row is not in the list (active == false).
const int CustomRowIndex = 1;
// Map rows the game's count routine (0x8230F648) reports; its callers add BONUS MAPS themselves.
inline int CustomRowCount(int stockCount, bool active)
{
    return active ? stockCount + 1 : stockCount;
}
// The row to hand to the stock row-to-map routine (0x82309F80). The custom row has no map in the stock
// table: CustomRowNoMap, never a stock index (the map name and text routines answer for it themselves).
const int CustomRowNoMap = -1;
inline int CustomRowStockRow(int row, bool active)
{
    return active && row >= CustomRowIndex ? (row == CustomRowIndex ? CustomRowNoMap : row - 1) : row;
}
// The list row for a map name, from the stock name-to-row routine's answer (0x8230A128: 0 for BONUS MAPS
// or an unknown name, else the stock row). A custom zone or the row's own name selects the custom row.
inline int CustomRowFromStock(int stockRow, bool customName, bool active)
{
    if (!active)
        return stockRow;
    if (customName)
        return CustomRowIndex;
    return stockRow >= CustomRowIndex ? stockRow + 1 : stockRow;
}
} // namespace iw5_normal_file
