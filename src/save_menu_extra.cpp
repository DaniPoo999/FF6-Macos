#include "ff6/save_menu.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/fit_text.hpp"
#include <algorithm>
#include <utility>

namespace ff6 {
namespace {
constexpr unsigned page = 8;
constexpr unsigned book = 0, player = 1;
bool usable(const SaveSlot& slot) { return slot.game && slot.game->advance; }
} // namespace

void SaveMenu::load_extras(const ContentPack& pack) {
    if (mode_ != SaveMenuMode::load) return;
    if (has_advance_feature(pack, AdvanceFeature::bestiary))
        book_.emplace(pack);
    if (has_advance_feature(pack, AdvanceFeature::music_player))
        tracks_ = decode_advance_catalog(pack.get(advance_music_resource),
                                          AdvanceFeature::music_player, false);
    extra_ = book_ ? book : player;
}

bool SaveMenu::music_unlocked() const {
    return std::ranges::any_of(slots_, [](const auto& slot) {
        return usable(slot) && slot.game->advance->game_cleared;
    });
}

void SaveMenu::next_book_slot(unsigned step) {
    for (unsigned i = 0; i < slots_.size(); ++i) {
        book_slot_ = (book_slot_ + step) % 3;
        if (usable(slots_[book_slot_])) return;
    }
}

std::optional<AdvanceTrack> SaveMenu::take_preview() {
    return std::exchange(preview_, {});
}

AdvanceProgress SaveMenu::book_progress() const {
    auto progress = *slots_[book_slot_].game->advance;
    progress.bestiary_seen |= viewed_[book_slot_];
    return progress;
}

std::optional<MenuSound> SaveMenu::advance_extras(Buttons press, Buttons repeat, const SaveStore* store) {
    if (phase_ == SaveMenuPhase::slots) {
        if (store) refresh_load(*store, false);
        phase_ = SaveMenuPhase::extra;
        book_slot_ = cursor_ ? cursor_ - 1 : 0;
        if (!usable(slots_[book_slot_])) next_book_slot(1);
        return MenuSound::select;
    }
    // Keep an open book or player on its current snapshot. Refresh only
    // when returning to Extra or acting on a selection there.
    const auto refresh = [&] {
        if (!store) return;
        refresh_load(*store, false);
        if (!usable(slots_[book_slot_])) next_book_slot(1);
    };
    if (phase_ == SaveMenuPhase::bestiary) {
        auto progress = book_progress();
        const auto update = book_->advance(press, repeat, progress);
        viewed_[book_slot_] = progress.bestiary_seen & ~slots_[book_slot_].game->advance->bestiary_seen;
        if (update.close) {
            phase_ = SaveMenuPhase::extra;
            refresh();
        }
        return update.sound;
    }
    if (phase_ == SaveMenuPhase::extra) {
        const auto selected = book_slot_;
        const bool had_book = usable(slots_[selected]);
        if (press) refresh();
        if (held(press, Button::b) || held(press, Button::y)) {
            phase_ = SaveMenuPhase::slots;
            return MenuSound::cancel;
        }
        if (book_ && !tracks_.empty() && (held(press, Button::up) || held(press, Button::down))) {
            extra_ ^= 1U;
            return MenuSound::move;
        }
        if (extra_ == book && (held(press, Button::left) || held(press, Button::right))) {
            book_slot_ = selected;
            next_book_slot(held(press, Button::right) ? 1U : 2U);
            if (selected != book_slot_) return MenuSound::move;
        }
        if (held(press, Button::a)) {
            if (extra_ == book) {
                // If the selected save disappeared, show the replacement
                // slot before letting another press open its book.
                if (!usable(slots_[book_slot_]) || (had_book && selected != book_slot_))
                    return MenuSound::invalid;
                phase_ = SaveMenuPhase::bestiary;
            } else {
                if (!music_unlocked()) return MenuSound::invalid;
                phase_ = SaveMenuPhase::player;
            }
            return MenuSound::select;
        }
        return {};
    }
    if (held(press, Button::b) || held(press, Button::x)) {
        const bool back = held(press, Button::b);
        if (back) {
            phase_ = SaveMenuPhase::extra;
            refresh();
        }
        if (playing_ || (back && interrupted_)) preview_ = AdvanceTrack{};
        if (back) interrupted_ = false;
        playing_.reset();
        return MenuSound::cancel;
    }
    if (held(press, Button::a)) {
        preview_ = advance_track(tracks_.at(track_).identity);
        playing_ = track_;
        interrupted_ = true;
        return MenuSound::select;
    }
    const auto count = static_cast<unsigned>(tracks_.size());
    const auto before = track_;
    if (held(repeat, Button::down)) track_ = (track_ + 1) % count;
    else if (held(repeat, Button::up)) track_ = (track_ + count - 1) % count;
    else if (held(repeat, Button::r) || held(repeat, Button::right))
        track_ = std::min(track_ + page, count - 1);
    else if (held(repeat, Button::l) || held(repeat, Button::left))
        track_ -= std::min(track_, page);
    if (before == track_) return {};
    if (track_ < top_) top_ = track_;
    if (track_ >= top_ + page) top_ = track_ - page + 1;
    return MenuSound::move;
}

RasterScene SaveMenu::extras_scene() const {
    if (phase_ == SaveMenuPhase::bestiary) {
        const auto& game = slots_[book_slot_].game.value();
        return book_->scene(book_progress(), {game.skin, game.colors[game.skin]}, game.font_color, intensity_);
    }
    MenuCanvas canvas(assets_, appearance_, 32767, intensity_);
    canvas.rectangle({0, 1, 1, 28, 2});
    canvas.rectangle({0, 1, 5, 28, 16});
    canvas.rectangle({0, 1, 23, 28, 2});
    const auto hint = [&](std::string_view text, int x, unsigned cells) {
        canvas.label(small_menu_text(text), x, 195, 0, cells, true);
    };
    if (phase_ == SaveMenuPhase::extra) {
        canvas.label(small_menu_text("Extra"), 24, 23, 3, 12);
        if (book_) {
            const bool available = usable(slots_[book_slot_]);
            canvas.label(book_->title(), 40, 63, available ? 0 : 1, 14);
            if (available) {
                canvas.label(small_menu_text("Slot"), 160, 63, 3, 5);
                canvas.number(book_slot_ + 1, 1, 200, 63);
            }
        }
        if (!tracks_.empty())
            canvas.label(small_menu_text("Music Player"), 40, book_ ? 87 : 63, music_unlocked() ? 0 : 1, 24);
        canvas.cursor(20, extra_ == player && book_ ? 84 : 60);
        if (extra_ == book)
            hint(usable(slots_[book_slot_]) ? "Left/Right: Select save" : "Save your game first", 24, 26);
        else if (!music_unlocked())
            hint("Clear the game to unlock", 24, 26);
        else {
            hint("A Play", 32, 12);
            hint("B Back", 128, 12);
        }
    } else {
        canvas.label(small_menu_text("Music Player"), 24, 23, 3, 12);
        if (playing_) {
            canvas.label(small_menu_text("Playing"), 144, 23, 3, 8);
            canvas.number(*playing_ + 1, 2, 208, 23);
        }
        if (top_) canvas.page_arrow(true, 120, 36);
        if (top_ + page < tracks_.size()) canvas.page_arrow(false, 120, 170);
        for (unsigned i = top_; i < top_ + page && i < tracks_.size(); ++i) {
            const int y = 55 + static_cast<int>(i - top_) * 16;
            canvas.number(i + 1, 2, 32, y, 3);
            canvas.label(small_menu_text(tracks_[i].text), 56, y, playing_ == i ? 3 : 0, 22);
        }
        canvas.cursor(14, 52 + static_cast<int>(track_ - top_) * 16);
        hint("A Play", 20, 9);
        hint("X Stop", 92, 9);
        hint("B Back", 164, 9);
    }
    return canvas.finish();
}
} // namespace ff6
