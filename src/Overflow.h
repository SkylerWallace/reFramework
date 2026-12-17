#pragma once

namespace settings::ui {
// Equipment member rows have a 50-unit pitch in the reference canvas.
// Count only complete additional rows in the space freed by the stat grid.
constexpr int MemberCapacity(float room) {
    return room>=0 && room<=512 ? 8+int(room/50.0f) : 0;
}

// A stock desired count of zero leaves the list unbounded. Preserve
// narrower limits already chosen by another screen owner.
constexpr bool FitRoster(int rows,int capacity,int desired) {
    return capacity>0 && rows>capacity && rows<=256 && (desired==0 || desired>capacity);
}

// Only the stock, explicitly black thumb needs contrast against the blue
// roster. Keep custom themes, linked colors, and the original opacity.
struct ThumbColor { float rgb[3],alpha; };
constexpr bool StockThumb(ThumbColor c,int rule) {
    return rule==0 && c.alpha>0 && c.alpha<=1 && c.rgb[0]==0 && c.rgb[1]==0 && c.rgb[2]==0;
}
constexpr bool OwnsThumb(ThumbColor current,ThumbColor original) {
    return current.alpha==original.alpha && current.rgb[0]==1 && current.rgb[1]==1 && current.rgb[2]==1;
}

// Position 0 hides a stock bar. Never replace a bar already placed by a
// screen owner. Revert only changes still owned by this adapter.
enum class BarChange { Keep, Show, Hide, Release };
inline BarChange Overflow(int rows,int visible,int position,bool owned) {
    if (rows<0 || rows>65535 || visible<1 || visible>65535 || position<0 || position>2)
        return BarChange::Keep;
    if (owned && position!=1) return BarChange::Release;
    if (!owned && position==0 && rows>visible) return BarChange::Show;
    if (owned && rows<=visible) return BarChange::Hide;
    return BarChange::Keep;
}
}
