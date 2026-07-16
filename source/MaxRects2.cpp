#include "MaxRects2.hpp"
#include <algorithm>
#include <cstring>
#include <cstdint>

namespace rbp {
    
MaxRectsBin2::MaxRectsBin2(int width, int height) noexcept
    : m_width(width), m_height(height)
{
    m_free_rects.reserve(20);
    m_new_rects.reserve(20);
    m_erase_flags.resize(20);

    Rect r = {0, 0, width, height};
    m_free_rects.push_back(r);
}

std::pair<int, int> MaxRectsBin2::insert(int rect_width, int rect_height)
{
    const int best_index = find_best_free_rectangle(rect_width, rect_height);
    if (best_index == -1)
        return std::pair<int, int>(-1, -1);

    const Rect chosen_rect = m_free_rects[best_index];
    std::pair<int, int> result(chosen_rect.x, chosen_rect.y);
    const Rect placed_rect = {chosen_rect.x, chosen_rect.y, rect_width, rect_height};

    // compute new free rects
    for (int i = 0; i < static_cast<int>(m_free_rects.size());) {
        if (rect_overlaps(m_free_rects[i], placed_rect)) {
            compute_new_free_rects(m_free_rects[i], placed_rect);

            m_free_rects[i] = m_free_rects.back();
            m_free_rects.pop_back();
        }
        else { ++i; }
    }

    // validate the new free rects against themselves
    if (m_erase_flags.size() < m_new_rects.size()) {
        m_erase_flags.resize(m_new_rects.size());
    }
    // m_new_rects.size() can avoid extra work
    std::memset(m_erase_flags.data(), 0, m_new_rects.size());

    int ssize = static_cast<int>(m_new_rects.size());
    for (int i = 0; i < ssize; ++i) {
        const Rect a = m_new_rects[i];

        for (int j = i + 1; j < ssize; ++j) {
            const Rect b = m_new_rects[j];

            if (rect_inside(a, b)) {
                m_erase_flags[j] = 1;
            }
            else if (rect_inside(b, a)) {
                m_erase_flags[i] = 1;
            }
        }
    }

    for (int i = ssize - 1; i > -1; --i) {
        if (m_erase_flags[i]) {
            m_new_rects[i] = m_new_rects.back();
            m_new_rects.pop_back();
        }
    }

    // validate the new free rects against the other free rects
    ssize = static_cast<int>(m_free_rects.size());
    for (int i = 0; i < ssize; ++i) {
        for (int j = 0; j < static_cast<int>(m_new_rects.size());) {
            // there is no need to test the reverse because the new rectangles can only be smaller
            if (rect_inside(m_free_rects[i], m_new_rects[j])) {
                m_new_rects[j] = m_new_rects.back();
                m_new_rects.pop_back();
            }
            else { ++j; }
        }
    }

    // add the new free rects
    m_free_rects.insert(m_free_rects.end(), m_new_rects.begin(), m_new_rects.end());

    m_new_rects.clear();
    return result;
}

void MaxRectsBin2::reset()
{
    m_free_rects.clear();
    Rect r = {0, 0, m_width, m_height};
    m_free_rects.push_back(r);
}

int MaxRectsBin2::find_best_free_rectangle(int rect_width, int rect_height) const noexcept
{
    // Best Area Fit score (lower is better)
    std::int32_t baf = 0x7FFFFFFF;
    // Best Short Side Fit score (lower is better)
    int bssf = 0x7FFF; // used to break ties

    std::int32_t unused_area = 0;
    int unused_width = 0;
    int unused_height = 0;
    int mud = 0; // most used dimension

    int best_free_rect_index = -1;
    const int ssize = static_cast<int>(m_free_rects.size());
    for (int i = 0; i < ssize; ++i) {
        const Rect free_rect = m_free_rects[i];

        // check if the free rect is big enough
        if (free_rect.w >= rect_width && free_rect.h >= rect_height) {
            unused_area = static_cast<std::int32_t>(free_rect.w) * free_rect.h - (static_cast<std::int32_t>(rect_width) * rect_height);
            unused_width = free_rect.w - rect_width;
            unused_height = free_rect.h - rect_height;

            mud = std::min(unused_width, unused_height);

            if (unused_area < baf || (unused_area == baf && mud < bssf)) {
                best_free_rect_index = i;
                baf = unused_area;
                bssf = mud;
            }
        }

    }

    return best_free_rect_index;
}

void MaxRectsBin2::compute_new_free_rects(const Rect free_rect, const Rect inserted_rect) noexcept
{
    // po = plus one
    const int inserted_rect_right_po = inserted_rect.x + inserted_rect.w;
    const int inserted_rect_ceiling_po = inserted_rect.y + inserted_rect.h;
    const int free_rect_right_po = free_rect.x + free_rect.w;
    const int free_rect_ceiling_po = free_rect.y + free_rect.h;

    // compute potential new free rectangles located above and below
    if (inserted_rect.x < free_rect_right_po && inserted_rect_right_po > free_rect.x) {
        // overlap is on the lower side, create new potential free rectangle above
        if (inserted_rect_ceiling_po < free_rect_ceiling_po) {
            Rect new_free_rectangle = free_rect;
            new_free_rectangle.y = inserted_rect_ceiling_po;
            new_free_rectangle.h = free_rect_ceiling_po - inserted_rect_ceiling_po;

            m_new_rects.push_back(new_free_rectangle);
        }

        // overlap is on the upper side, create new potential free rectangle below
        if (inserted_rect.y > free_rect.y && inserted_rect.y < free_rect_ceiling_po) {
            Rect new_free_rectangle = free_rect;
            new_free_rectangle.h = inserted_rect.y - free_rect.y;

            m_new_rects.push_back(new_free_rectangle);
        }
    }

    // compute potential new free rectangles located left and right
    if (inserted_rect.y < free_rect_ceiling_po && inserted_rect_ceiling_po > free_rect.y) {
        // overlap is on the right side, create new potential free rectangle at the left
        if (inserted_rect.x > free_rect.x && inserted_rect.x < free_rect_right_po) {
            Rect new_free_rectangle = free_rect;
            new_free_rectangle.w = inserted_rect.x - free_rect.x;

            m_new_rects.push_back(new_free_rectangle);
        }

        // overlap is on the left side, create new potential free rectangle at the right
        if (inserted_rect_right_po < free_rect_right_po) {
            Rect new_free_rectangle = free_rect;
            new_free_rectangle.x = inserted_rect_right_po;
            new_free_rectangle.w = free_rect_right_po - inserted_rect_right_po;

            m_new_rects.push_back(new_free_rectangle);
        }
    }
}

} // namespace rbp
