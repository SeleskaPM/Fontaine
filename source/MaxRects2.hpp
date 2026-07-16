#pragma once

#include <utility>
#include <vector>
#include "Rect.hpp"

namespace rbp {

/*
This class implements the Maximal Rectangles (Best Area Fit variation) algorithm
described in Jukka Jylänki's document: https://github.com/juj/RectangleBinPack/blob/master/RectangleBinPack.pdf
This implementation doesn't rotate the rectangles.
*/
class MaxRectsBin2 {
public:
    MaxRectsBin2(int width, int height) noexcept;

    // pair.first = x coordinate, pair.second = y coordinate
    std::pair<int, int> insert(int rect_width, int rect_height);
    void reset();
private:
    int find_best_free_rectangle(int rect_width, int rect_height) const noexcept;
    void compute_new_free_rects(const Rect free_rect, const Rect inserted_rect) noexcept;
    
    std::vector<Rect> m_free_rects;
    std::vector<Rect> m_new_rects;
    std::vector<char> m_erase_flags;
    int m_width = 0; // bin width
    int m_height = 0; // bin height
};

} // namespace rbp
