#pragma once

namespace rbp {

struct Rect {
    int x, y;
    int w, h; // width, height
};

// does 'b' fits in 'a'?
bool rect_fits(Rect a, Rect b) noexcept;

bool rect_overlaps(Rect a, Rect b) noexcept;

// is 'b' completely inside 'a'?
bool rect_inside(Rect a, Rect b) noexcept;

} // namespace rbp
