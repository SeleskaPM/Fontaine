#include "Rect.hpp"

bool rbp::rect_fits(Rect a, Rect b) noexcept
{
    return b.w <= a.w && b.h <= a.h;
}

bool rbp::rect_overlaps(Rect a, Rect b) noexcept
{
    const bool x_overlap = b.x <= a.x + (a.w - 1) && b.x + (b.w - 1) >= a.x;
    const bool y_overlap = b.y <= a.y + (a.h - 1) && b.y + (b.h - 1) >= a.y;
    return x_overlap && y_overlap;
}

bool rbp::rect_inside(Rect a, Rect b) noexcept
{
    return b.x >= a.x && b.x + b.w <= a.x + a.w && b.y >= a.y && b.y + b.h <= a.y + a.h;
}
