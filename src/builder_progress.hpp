#pragma once
#include <array>
#include <functional>
#include <stdexcept>
#include <string>

namespace builder {
enum class Phase { check, extract, opening, ending, soundtrack, assemble, sign, publish, complete };

struct Update {
    unsigned percent;
    const char* stage;
    std::string detail;
};
using Reporter = std::function<void(const Update&)>;

// Work units approximate the relative cost of the selected steps. Progress
// changes only on actual milestones, never on a timer or predicted duration.
class Progress {
    std::array<unsigned, 8> weights_;
    Reporter report_;
public:
    Progress(bool opening, bool ending, bool music, const Reporter& report)
        : weights_{1, 2, opening ? 7U : 0U, ending ? 7U : 0U, music ? 50U : 0U, 1, 1, 1},
          report_(report) {}

    void operator()(Phase phase, const std::string& detail, std::size_t done = 0,
                    std::size_t count = 1) const {
        if (done >= count) throw std::invalid_argument("Invalid build step");
        constexpr const char* names[] = {"Checking inputs", "Extracting game data",
            "Converting movies", "Converting movies", "Converting music",
            "Assembling game", "Verifying game", "Installing game", "Complete"};
        const auto step = static_cast<std::size_t>(phase);
        std::size_t total = 0, finished = 0;
        for (std::size_t i = 0; i < weights_.size(); ++i) {
            total += weights_[i];
            if (i < step) finished += weights_[i];
        }
        const auto partial = step < weights_.size() ? weights_[step] * done : 0;
        auto percent = 100 * (finished * count + partial) / (total * count);
        report_({static_cast<unsigned>(percent), names[step], detail});
    }
};
} // namespace builder
