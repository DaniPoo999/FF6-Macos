#pragma once
#include "ff6/input.hpp"
#include <algorithm>

namespace ff6 {
struct MenuListMove {
    bool paged = false, play_sound = false;
};

// C3/1F50 and C3/81C7. Scroll offsets are item indices. Page jumps retain
// the visible row and column, even when the last jump is shorter than a page.
// A shoulder at the end of the list selects the edge row silently and
// consumes the input, even if the player pressed Confirm on the same frame.
inline MenuListMove move_menu_list(unsigned& cursor, unsigned& scroll, unsigned size,
                                   unsigned height, Buttons repeat, unsigned columns = 1,
                                   bool paging = true, bool horizontal = true) {
    if (!size) {
        cursor = scroll = 0;
        return {};
    }
    const auto before = cursor;
    const auto page = height * columns;
    const bool forward = held(repeat, Button::r);
    const bool paged = paging && size > page && (forward || held(repeat, Button::l));
    if (paged) {
        const auto next = forward ? std::min(scroll + page, size - page)
                                  : scroll > page ? scroll - page : 0U;
        if (next == scroll) {
            cursor = next + (forward ? page - columns : 0U) + cursor % columns;
            return {true, false};
        }
        cursor = next + (cursor - scroll);
        scroll = next;
    } else {
        if (held(repeat, Button::up)) {
            if (cursor >= columns)
                cursor -= columns;
        } else if (held(repeat, Button::down)) {
            if (cursor + columns < size)
                cursor += columns;
        } else if (horizontal && held(repeat, Button::left) && cursor)
            --cursor;
        else if (horizontal && held(repeat, Button::right) && cursor + 1 < size)
            ++cursor;
        const auto row = cursor / columns * columns;
        if (row < scroll)
            scroll = row;
        if (row >= scroll + page)
            scroll = row + columns - page;
    }
    return {paged, cursor != before};
}
} // namespace ff6
