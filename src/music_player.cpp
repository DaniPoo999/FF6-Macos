#include "ff6/music_player.hpp"
#include "ff6/audio_performance.hpp"
#include "ff6/driver_timeline.hpp"
#include "ff6/optional_mods.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <type_traits>

namespace ff6 {
namespace {
PlaybackCommand grouped_command(PlaybackGroup group, bool stop) {
    switch (group) {
    case PlaybackGroup::music:
        return stop ? PlaybackCommand::stop_music : PlaybackCommand::music_volume;
    case PlaybackGroup::effects:
        return stop ? PlaybackCommand::stop_effects : PlaybackCommand::effect_volume;
    case PlaybackGroup::music_and_effects:
        return stop ? PlaybackCommand::stop : PlaybackCommand::volume;
    }
    throw std::invalid_argument("Invalid playback group");
}
struct PlaybackControl {
    PlaybackCommand command;
    std::uint8_t duration = 0, value = 0;
};

// Normalized Blackman-windowed sinc. Recordings at the mixer rate bypass
// filtering entirely. Other source rates and the native bus share this math.
template <unsigned taps, unsigned phases> class SincFilter {
    std::array<std::array<float, taps>, phases> kernel_{};

  public:
    explicit SincFilter(double cutoff) {
        for (unsigned phase = 0; phase < phases; ++phase) {
            double sum = 0;
            for (unsigned i = 0; i < taps; ++i) {
                const double x = double(i) - double(taps / 2 - 1) - double(phase) / phases;
                const double z = std::numbers::pi * cutoff * x;
                const double sinc = std::abs(z) < 1e-12 ? cutoff : cutoff * std::sin(z) / z;
                const double window = 0.42 + 0.5 * std::cos(std::numbers::pi * x / (taps / 2)) +
                                      0.08 * std::cos(2 * std::numbers::pi * x / (taps / 2));
                kernel_[phase][i] = static_cast<float>(sinc * window);
                sum += kernel_[phase][i];
            }
            for (auto& coefficient : kernel_[phase])
                coefficient = static_cast<float>(coefficient / sum);
        }
    }
    template <class Sample> StereoFrame apply(unsigned phase, Sample sample) const {
        std::array<double, 2> mixed{};
        for (unsigned i = 0; i < taps; ++i) {
            const auto frame = sample(i);
            for (unsigned channel = 0; channel < 2; ++channel)
                mixed[channel] += double(frame[channel]) * kernel_[phase][i];
        }
        StereoFrame out{};
        for (unsigned channel = 0; channel < 2; ++channel)
            out[channel] = static_cast<std::int16_t>(
                std::clamp(std::lround(mixed[channel]), -32768L, 32767L));
        return out;
    }
};

// One continuous 178:245 clock for both native effects and native fallback.
// A causal filter delays this bus by 48 native frames (1.5 ms) so the driver
// never needs a future command. Duplicate the ring to keep each tap run linear.
class NativeUpsampler {
    static constexpr unsigned divisor = std::gcd(music_sample_rate, recorded_music_rate);
    static constexpr unsigned step = music_sample_rate / divisor;
    static constexpr unsigned phases = recorded_music_rate / divisor;
    static_assert(step < phases);
    static constexpr unsigned taps = 96;
    SincFilter<taps, phases> filter_{0.96};
    std::array<StereoFrame, taps * 2> history_{};
    unsigned head_ = 0, phase_ = phases;

  public:
    bool needs_input() const { return phase_ >= phases; }
    void push(StereoFrame sample) {
        history_[head_] = history_[head_ + taps] = sample;
        head_ = (head_ + 1) % taps;
        phase_ -= phases;
    }
    StereoFrame render() {
        const auto result = filter_.apply(phase_, [&](unsigned i) { return history_[head_ + i]; });
        phase_ += step;
        return result;
    }
};

// Optional recordings are another native source, never a replacement for the
// original sequencing/cue owner. A small seekable cache bounds resident PCM.
class RecordedSong {
    static constexpr unsigned taps = 32, phases = 256;
    const StreamedMusicSource& source_;
    const std::uint8_t key_;
    const bool alternate_;
    std::unique_ptr<StreamedMusicStream> stream_;
    StreamedMusicInfo info_;
    struct Cache {
        std::array<StereoFrame, 4096> pcm{};
        std::uint64_t at = 0;
        std::size_t count = 0;
    };
    std::array<Cache, 2> caches_{};
    unsigned next_cache_ = 0;
    using Filter = SincFilter<taps, phases>;
    const unsigned rate_;
    std::unique_ptr<Filter> filter_;
    unsigned filter_speed_ = 0;
    std::uint64_t position_ = 0;
    std::uint32_t fraction_ = 0;
    bool looped_ = false;

    StereoFrame sample(std::int64_t index) {
        if (!stream_) return {};
        if (info_.loop) {
            const auto begin = static_cast<std::int64_t>((*info_.loop)[0]);
            const auto end = static_cast<std::int64_t>((*info_.loop)[1]);
            const auto length = end - begin;
            if (index >= end || (looped_ && index < begin)) {
                const auto relative = (index - begin) % length;
                index = begin + (relative < 0 ? relative + length : relative);
            }
        }
        if (index < 0 || static_cast<std::uint64_t>(index) >= info_.frame_count)
            return {};
        const auto at = static_cast<std::uint64_t>(index);
        for (const auto& cache : caches_)
            if (at >= cache.at && at - cache.at < cache.count)
                return cache.pcm[static_cast<std::size_t>(at - cache.at)];
        auto& cache = caches_[next_cache_];
        next_cache_ ^= 1U;
        cache.at = at / cache.pcm.size() * cache.pcm.size();
        const auto count = static_cast<std::size_t>(
            std::min<std::uint64_t>(cache.pcm.size(), info_.frame_count - cache.at));
        cache.count = 0;
        try {
            if (stream_->read(cache.at, std::span(cache.pcm).first(count)) != count)
                throw std::runtime_error("Replacement music decoder returned truncated PCM");
        } catch (const std::runtime_error& error) {
            if (!source_.recover(key_, alternate_, error.what())) throw;
            // Discard the whole read, including any partial PCM. Keep
            // advancing the same clock for event cues, pause and resume.
            stream_.reset();
            return {};
        }
        cache.count = count;
        return cache.pcm[static_cast<std::size_t>(at - cache.at)];
    }

  public:
    RecordedSong(const StreamedMusicSource& source, std::uint8_t key, bool alternate, unsigned rate,
                 std::unique_ptr<StreamedMusicStream> stream, StreamedMusicInfo info)
        : source_(source), key_(key), alternate_(alternate), stream_(std::move(stream)),
          info_(info), rate_(rate) {
        if (info_.sample_rate < 8000 || info_.sample_rate > 192000 ||
            info_.frame_count == 0 || info_.frame_count > (std::uint64_t{1} << 48) ||
            (info_.loop && ((*info_.loop)[0] >= (*info_.loop)[1] ||
                            (*info_.loop)[1] > info_.frame_count)))
            throw std::invalid_argument("Invalid replacement music stream metadata");
    }
    bool available() const { return bool(stream_); }
    bool finished() const { return position_ >= info_.frame_count; }
    std::uint64_t elapsed_ms() const { return position_ * 1000 / info_.sample_rate; }
    StereoFrame render(unsigned speed) {
        if (position_ >= info_.frame_count)
            return {};
        // Retain sub-frame position across changes to the paired pitch and
        // tempo envelopes. A speed of 256 advances at the source rate.
        const auto step = info_.sample_rate * speed;
        const auto denominator = rate_ * 256U;
        StereoFrame out{};
        if (stream_ && step == denominator && !fraction_) {
            out = sample(static_cast<std::int64_t>(position_));
        } else if (stream_) {
            if (filter_speed_ != speed) {
                filter_ = std::make_unique<Filter>(0.94 * std::min(1.0, double(denominator) / step));
                filter_speed_ = speed;
            }
            const auto phase = static_cast<unsigned>(std::uint64_t{fraction_} * phases /
                                                     denominator);
            out = filter_->apply(phase, [&](unsigned i) {
                return sample(static_cast<std::int64_t>(position_) + i -
                              static_cast<std::int64_t>(taps / 2 - 1));
            });
        }
        const auto advanced = fraction_ + step;
        position_ += advanced / denominator;
        fraction_ = advanced % denominator;
        if (info_.loop && position_ >= (*info_.loop)[1]) {
            position_ = (*info_.loop)[0] +
                        (position_ - (*info_.loop)[1]) % ((*info_.loop)[1] - (*info_.loop)[0]);
            looped_ = true;
        }
        return out;
    }
};

class ReplacementMusic {
    struct Song {
        std::uint8_t identity;
        std::unique_ptr<RecordedSong> recording;
        std::uint8_t section = 0;
        bool armed = false;
        std::unique_ptr<RecordedSong> next, previous;
        unsigned blend = 0;
        std::uint8_t cue = 0, pending_cue = 0;
        // The second coda marker can arrive while the first is still pending.
        std::array<std::uint64_t, 12> publish_ms{};

        void advance_ending(std::uint8_t native_cue) {
            // Measured differences between the same phrases in our native
            // render and the arranged recordings, in ms. The original F9
            // markers still come from the user's song, including all twelve
            // character cuts. The slower coda needs a separate calibration.
            constexpr std::array<unsigned, 12> portraits{
                7600, 6900, 6500, 8600, 10700, 10700, 9900, 7900, 8700, 8800, 8900, 9200};
            constexpr std::array<unsigned, 2> card{21000, 21700};
            const auto offsets = identity == 83 ? std::span<const unsigned>(portraits)
                                                : std::span<const unsigned>(card);
            const auto now = recording->elapsed_ms();
            while (pending_cue < native_cue && pending_cue < offsets.size()) {
                publish_ms[pending_cue] = now + offsets[pending_cue];
                ++pending_cue;
            }
            if (cue < pending_cue && (now >= publish_ms[cue] || recording->finished()))
                ++cue;
        }
    };
    std::shared_ptr<const StreamedMusicSource> source_;
    const unsigned rate_;
    std::optional<Song> current_, suspended_;
    bool fallback_ = false, paused_ = false;
    StereoFrame last_{}, outgoing_{};
    unsigned join_ = 0;
    DriverRamp ramp_{};
    unsigned ramp_frame_ = 0, ramp_length_ = 0;
    unsigned previous_countdown_ = 0, service_phase_ = 0;

    bool has_recording() const { return current_ && current_->recording; }
    // Keep diagnostic pauses sample-exact on the canonical clock.
    bool smooth_controls() const { return rate_ == recorded_music_rate && has_recording(); }

    // Reuse the two-millisecond song join for hard playback cuts. Start
    // from the last audible recording sample, even during another join.
    // Never pull a suspended decoder forward or fade the native effects.
    void begin_join() {
        outgoing_ = last_;
        join_ = rate_ / 500;
    }

    // The driver publishes one volume every seven normal services. Interpolate
    // the recording only, up to the NEXT driver value. The countdown matters
    // for a fade requested partway through a period. Re-anchor at every update
    // so delayed services, new commands and the last zero cannot accrue drift.
    unsigned volume_q8(const DriverRamp& ramp, unsigned countdown) {
        // Measure the current service in canonical samples times the output
        // rate. A command can arrive between any two samples of that service.
        const unsigned period = 156U * rate_;
        if (countdown != previous_countdown_) {
            previous_countdown_ = countdown;
            service_phase_ = 0;
        }
        const unsigned remaining = countdown ? countdown * period - service_phase_ : 0U;
        service_phase_ = std::min(period, service_phase_ + music_sample_rate);
        if (ramp != ramp_) {
            ramp_ = ramp;
            ramp_frame_ = 0;
            // DriverClock normal period = 39 groups of four native samples.
            ramp_length_ = std::max(1U, remaining / music_sample_rate);
        }
        if (!ramp.remaining) return ramp.value & 0xff00U;
        const int from = ramp.value;
        int to = static_cast<std::uint16_t>(from + ramp.step);
        if (ramp.remaining == 1) to &= 0xff00;
        const auto level = from + (std::int64_t{to - from} * ramp_frame_) / ramp_length_;
        if (ramp_frame_ < ramp_length_) ++ramp_frame_;
        return static_cast<unsigned>(level);
    }
    using Cues = std::array<std::uint32_t, 5>;
    std::optional<std::array<Cues, 2>> opera_;

    std::unique_ptr<RecordedSong> open_recording(std::uint8_t key, bool alternate) const {
        std::unique_ptr<StreamedMusicStream> stream;
        StreamedMusicInfo info;
        try {
            stream = source_->open(key, alternate);
            if (!stream) return {};
            info = stream->info();
        } catch (const std::runtime_error& error) {
            const auto timing = source_->recover(key, alternate, error.what());
            if (!timing) throw;
            stream.reset();
            info = *timing;
        }
        return std::make_unique<RecordedSong>(*source_, key, alternate, rate_, std::move(stream), info);
    }

  public:
    ReplacementMusic(std::shared_ptr<const StreamedMusicSource> source, unsigned rate)
        : source_(std::move(source)), rate_(rate) {}
    void set_opera(ByteView data) {
        if (data.empty()) return;
        auto& sequences = opera_.emplace();
        std::size_t at = 0;
        for (auto& sequence : sequences) {
            for (auto& ms : sequence) {
                ms = read32(data, at);
                at += 4;
            }
        }
    }
    std::optional<std::uint8_t> cue() const {
        if (!has_recording()) return {};
        if (current_->identity == 83 || current_->identity == 84) return current_->cue;
        if (!opera_ || (current_->identity != 39 && current_->identity != 69))
            return {};
        const auto& cues = (*opera_)[current_->identity == 39 ? 0 : 1];
        const auto elapsed = current_->recording->elapsed_ms();
        return static_cast<std::uint8_t>(std::upper_bound(cues.begin(), cues.end(), elapsed) -
                                         cues.begin());
    }
    std::optional<bool> finished() const {
        if (!has_recording()) return {};
        // In particular, waiting on the native inn jingle would resume the
        // suspended song before the recording's audible tail has finished.
        if (current_->identity == 56 || current_->identity == 62 ||
            current_->identity == 83 || current_->identity == 84)
            return current_->recording->finished();
        if (!opera_) return {};
        switch (current_->identity) {
        case 39: case 65: case 66: case 68: case 69:
            return current_->recording->finished();
        default: return {};
        }
    }
    void load(SongLoad command, std::optional<std::uint8_t> saved_identity, bool resumed,
              std::uint8_t preview_movement) {
        // The native driver decides which snapshot survives, including loads
        // that bypass suspension. Do not duplicate its game-specific rules.
        const bool same_resume = resumed && current_ && current_->identity == command.identity;
        if (!same_resume) {
            ramp_ = {};
            previous_countdown_ = 0;
            if (current_ && saved_identity == current_->identity)
                suspended_ = std::move(current_);
            const bool restore = resumed && suspended_ && suspended_->identity == command.identity;
            // A silent jingle tail can lead straight into a nonzero sample at
            // the suspended cursor. Keep fresh attacks from silence exact.
            if (last_ != StereoFrame{} || (restore && rate_ == recorded_music_rate)) begin_join();
            else join_ = 0;
            if (restore) {
                current_ = std::move(suspended_);
            } else {
                const auto key = preview_movement ? tower_continuations.at(preview_movement - 1U)
                                                  : command.identity;
                auto recording = open_recording(key, command.alternate);
                current_.emplace();
                current_->identity = command.identity;
                current_->section = preview_movement;
                current_->recording = std::move(recording);
            }
        }
        if (!saved_identity)
            suspended_.reset();
        fallback_ = false;
        paused_ = false;
    }
    void arm_section() {
        if (!has_recording() || current_->armed) return;
        if (current_->identity == 32 && !current_->section) {
            current_->armed = true;
            return;
        }
        if (current_->identity != 59 ||
            current_->section >= tower_continuations.size()) return;
        current_->next = open_recording(tower_continuations[current_->section], false);
        current_->armed = true;
    }
    void pause(bool paused) {
        if (smooth_controls() && paused_ != paused) begin_join();
        paused_ = paused;
    }
    void before_control(PlaybackControl command, const PlaybackControls& previous) {
        if (!smooth_controls() || paused_) return;
        const bool volume = command.command == PlaybackCommand::music_volume ||
                            command.command == PlaybackCommand::volume;
        const auto& level = previous.music_volume;
        const bool step = volume && !command.duration &&
                          (level.remaining || (level.value >> 8U) != command.value);
        const bool mute = command.command == PlaybackCommand::mute &&
                          (previous.muted == 255) != (command.value == 255);
        if (step || mute) begin_join();
    }
    void stop() {
        if (rate_ == recorded_music_rate && last_ != StereoFrame{}) begin_join();
        else join_ = 0;
        current_.reset();
        suspended_.reset();
    }
    void use_native_song() {
        current_.reset();
        fallback_ = true;
    }
    // Some original songs contain environmental sounds in the score itself.
    // Tag just those notes at publication so their tails, volume and echo
    // follow the effects bus. The train voices later switch to instruments.
    std::uint8_t native_notes(const DriverState& state) const {
        // An intentionally unmapped cue (including silence) starts on the
        // audible bus. Only newly keyed voices can join it. Switching to
        // the full synthesis here would expose the hidden score's echo.
        if (!has_recording()) return current_ ? 0xff : 0;
        if (current_->identity == 79) return 0x03; // Wind on voices 1 and 2.
        if (current_->identity != 32) return 0;
        std::uint8_t mask = 0;
        for (unsigned i = 4; i < 8; ++i)
            if (state.music.controls[i].sample_slot == (i < 6 ? 0x28 : 0x04))
                mask |= static_cast<std::uint8_t>(1U << i);
        return mask;
    }
    bool use_separate_mix(const PlaybackControls& control, bool linked_rate) const {
        if (!has_recording()) return !fallback_;
        if (!current_->recording->available()) return false;
        // Independent channel mutes or unequal pitch and tempo require
        // stems. Keep the stream advancing during these diagnostic controls.
        return (!control.muted || control.muted == 255) &&
               (linked_rate || (control.tempo.value >> 8U) == (control.pitch.value >> 8U));
    }
    StereoFrame render(const PlaybackControls& control, std::uint8_t native_cue, unsigned countdown) {
        if (!has_recording() || paused_)
            return {};
        auto& song = *current_;
        // $89 requests a branch. Wait for the sequencer to consume it, so
        // long fights loop and a scroll never cuts a movement mid-phrase.
        const unsigned overlap = rate_ / 50;
        if (song.identity == 32 && !song.section) {
            // The recording begins with the tune. Until the score consumes
            // F7, only the accelerating rail sounds should be audible.
            if (!song.armed || control.conditional) return {};
            song.armed = false;
            ++song.section;
        } else if (song.armed && !control.conditional) {
            if (!song.next) {
                use_native_song();
                return {};
            }
            song.armed = false;
            ++song.section;
            song.previous = std::move(song.recording);
            song.recording = std::move(song.next);
            song.blend = song.recording->available() && song.previous->available() ? overlap : 0;
            if (!song.blend) song.previous.reset();
        }
        // Same signed adjustment as prepare_pitch. Apply the paired changes
        // once to the music cursor, never to the native effect clock.
        const unsigned modifier = control.tempo.value >> 8U;
        const unsigned speed = modifier < 128 ? 256 + 2 * modifier : modifier;
        auto out = song.recording->render(speed);
        if (song.blend) {
            const auto tail = song.previous->render(speed);
            if (!song.previous->available() || !song.recording->available()) song.blend = 0;
            for (unsigned c = 0; c < out.size(); ++c)
                out[c] = static_cast<std::int16_t>(
                    (std::int64_t{tail[c]} * song.blend +
                     std::int64_t{out[c]} * (overlap - song.blend)) / overlap);
            if (!song.blend || --song.blend == 0) song.previous.reset();
        }
        if (song.identity == 83 || song.identity == 84) song.advance_ending(native_cue);
        const unsigned volume = volume_q8(control.music_volume, countdown);
        if (!song.recording->available() || control.muted == 255 || volume == 0)
            return {};
        if (control.mono) {
            const auto average = static_cast<std::int16_t>((int(out[0]) + out[1]) / 2);
            out = {average, average};
        }
        const auto trim = source_->mix_gain_q8(song.identity);
        for (auto& channel : out)
            channel = static_cast<std::int16_t>(std::clamp<std::int64_t>(
                std::int64_t{channel} * volume * trim / (255 * 256 * 256),
                -32768, 32767));
        return out;
    }
    StereoFrame present(StereoFrame out, bool separate) {
        // A damaged stream or a diagnostic fallback needs the full native
        // output immediately, even if a recording was mid-transition.
        if (!separate) {
            join_ = 0;
            last_ = {};
            return {};
        }
        // A stop or a load at zero gain still needs the outgoing half.
        if (join_) {
            const unsigned length = rate_ / 500;
            for (unsigned c = 0; c < out.size(); ++c)
                out[c] = static_cast<std::int16_t>((std::int64_t{outgoing_[c]} * join_ +
                    std::int64_t{out[c]} * (length - join_)) / length);
            --join_;
        }
        last_ = out;
        return out;
    }
};
// Translate typed host/game requests to the existing semantic handler contract.
// The signed-to-unsigned conversions below are defined modulo 256; the recovered
// ramp implementation performs signed comparison and explicit fixed-point math.
std::optional<PlaybackControl> playback_control(const MusicPlayerCommand& command) {
    return std::visit(
        [](const auto& value) -> std::optional<PlaybackControl> {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, PlaybackVolumeRamp>)
                return PlaybackControl{grouped_command(value.group, false), value.duration,
                                       value.target};
            else if constexpr (std::is_same_v<T, EffectPanRamp>)
                return PlaybackControl{PlaybackCommand::effect_pan, value.duration, value.target};
            else if constexpr (std::is_same_v<T, MusicTempoRamp>)
                return PlaybackControl{PlaybackCommand::tempo, value.duration,
                                       static_cast<std::uint8_t>(value.target)};
            else if constexpr (std::is_same_v<T, MusicPitchRamp>)
                return PlaybackControl{PlaybackCommand::pitch, value.duration,
                                       static_cast<std::uint8_t>(value.target)};
            else if constexpr (std::is_same_v<T, MonoPlayback>)
                return PlaybackControl{PlaybackCommand::mono, 0,
                                       static_cast<std::uint8_t>(value.enabled)};
            else if constexpr (std::is_same_v<T, MutedPlaybackVoices>)
                return PlaybackControl{PlaybackCommand::mute, 0, value.mask};
            else if constexpr (std::is_same_v<T, MusicCue>)
                return PlaybackControl{PlaybackCommand::conditional};
            else if constexpr (std::is_same_v<T, StopPlayback>)
                return PlaybackControl{grouped_command(value.group, true)};
            else
                return std::nullopt;
        },
        command);
}
} // namespace

std::bitset<85> load_game_song_policy(const ContentPack& pack) {
    const auto data = pack.get("audio_auto_suspend_songs");
    if (data.size() != 5 || data.back() != 255)
        throw std::invalid_argument("Invalid game-song suspension table");
    std::bitset<85> result;
    for (const auto song : data.first(4)) {
        if (song >= result.size() || result[song])
            throw std::invalid_argument("Invalid automatic song suspension identity");
        result.set(song);
    }
    return result;
}

struct MusicPlayer::Impl {
    MusicScripts scripts;
    SampleBank samples;
    DriverSequencer driver;
    DriverTimeline timeline{0, 256};
    AudioPerformance performance;
    Synthesis synthesis;
    std::unique_ptr<ReplacementMusic> replacement;
    std::unique_ptr<Synthesis> effects_synthesis;
    std::unique_ptr<NativeUpsampler> upsampler;
    unsigned output_rate() const { return upsampler ? recorded_music_rate : music_sample_rate; }
    SoundTime output_at = 128;
    SoundTime command_ready_at = 0;
    std::bitset<85> song_policy;
    // CPU-side requested identity survives natural driver termination/fade-out;
    // only an explicit music stop invalidates it. It is not a voice-owner mask.
    std::optional<std::uint8_t> game_song;
    // Field map loading can finish before the outgoing battle fade. Keep
    // this one accepted resume outside the command queue so input, events
    // and effects continue on time while the score reaches silence.
    bool finish_before_resume = false;
    std::optional<SongLoad> field_resume;
    bool music_poll = false;
    struct ScheduledCommand {
        SoundTime at;
        MusicPlayerCommand command;
        bool linked_rate = false;
    };
    std::deque<ScheduledCommand> commands;
    bool linked_rate = false;

    Impl(MusicScripts script_data, SampleBank sample_data, EchoFilterPresets filters,
         NotePitchTable pitches, std::uint8_t song, std::bitset<85> policy,
         std::shared_ptr<const StreamedMusicSource> replacement_source, MusicOutput output)
        : scripts(std::move(script_data)), samples(std::move(sample_data)),
          driver(scripts, samples, filters, pitches), performance(samples),
          synthesis(std::vector<StereoFrame>(FF6_ROM_VALUE_AUDIO_INITIAL_ECHO_DELAY_0 * 512), {}), song_policy(policy), game_song(song) {
        if (replacement_source) {
            if (output == MusicOutput::playback)
                upsampler = std::make_unique<NativeUpsampler>();
            replacement = std::make_unique<ReplacementMusic>(std::move(replacement_source), output_rate());
            effects_synthesis = std::make_unique<Synthesis>(std::vector<StereoFrame>(FF6_ROM_VALUE_AUDIO_INITIAL_ECHO_DELAY_0 * 512),
                                                           std::array<StereoFrame, 8>{});
        }
        load({song, 255, false, false}, 0);
    }
    void load(SongLoad command, SoundTime begun, std::uint8_t preview_movement = 0) {
        const auto request = driver.load(command, preview_movement);
        if (replacement)
            replacement->load(command, driver.state().playback.ownership.suspended_song,
                              request.resume.has_value(), preview_movement);
        const auto start = timeline.begin_load(begun, request);
        performance.append(start.release);
        // Preview assets are already resident. This is an explicit native ready
        // event, not a reconstruction of the game's CPU transfer duration.
        const auto finish = timeline.finish_load(start.awaiting_content_at);
        performance.append(finish.output);
        music_poll = false;
        game_song = command.identity;
        finish_before_resume = false;
        field_resume.reset();
    }
    struct CommandResult {
        bool advanced = false;
        std::optional<DriverHandlerWork> handled;
    };
    void begin_service(const DriverIdlePoll& poll) {
        if (!poll.opportunity.due())
            return;
        auto effects = driver.state().playback.ownership.effects();
        if (replacement)
            effects |= replacement->native_notes(driver.state());
        const auto begin = driver.begin_service();
        const auto published = timeline.begin_service(poll.sampled_at, begin).publication;
        performance.append(published);
        if (replacement && published.buffered)
            for (const auto& change : published.buffered->changes)
                if (const auto* gate = std::get_if<PublishedNoteGate>(&change.value);
                    gate && gate->kind == NoteGate::starts)
                    performance.append_effect_note_owners(change.at, effects);
        music_poll = begin.music_poll;
    }
    CommandResult dispatch_song(SongLoad selected, std::uint8_t preview_movement = 0) {
        const auto dispatch = 16U + driver_dispatch_work(DriverRequestFamily::allocation).duration();
        if (timeline.available_at() > std::numeric_limits<SoundTime>::max() - dispatch)
            throw std::overflow_error("Music command timeline exhausted");
        load(selected, timeline.available_at() + dispatch, preview_movement);
        return {true, {}};
    }
    CommandResult inspect_command() {
        const bool due = !commands.empty() && commands.front().at <= timeline.available_at();
        if (field_resume) {
            // Loading a song clears the effect voices too. Finish the handoff
            // before a new command so a fresh field effect cannot be cut off
            // by the delayed load. Stop cancels it without opening a stream.
            if (due) {
                const auto& next = commands.front().command;
                if (const auto* song = std::get_if<GameSong>(&next);
                    song && !song->preview_movement && song->identity == field_resume->identity) {
                    commands.pop_front(); // PlaySong already accepted this identity.
                    return {};
                }
                if (const auto* stop = std::get_if<StopPlayback>(&next);
                    stop && stop->group != PlaybackGroup::effects)
                    field_resume.reset();
            }
            if (field_resume && (due || !driver.state().playback.controls.music_volume.remaining))
                return dispatch_song(*field_resume);
        }
        if (!due) return {};
        CommandResult result;
        const auto& command = commands.front().command;
        std::optional<SongLoad> selected;
        std::uint8_t preview_movement = 0;
        if (const auto* game = std::get_if<GameSong>(&command)) {
            preview_movement = game->preview_movement;
            if (!preview_movement && game_song == game->identity) {
                // PlaySong returns before changing volume or suspension state.
                commands.pop_front();
                return result;
            }
            selected = SongLoad{game->identity, game->volume, game->alternate,
                                game->suspend_current || (!preview_movement && song_policy[game->identity])};
        } else if (const auto* song = std::get_if<SongLoad>(&command))
            selected = *song;
        if (selected) {
            const auto& playback = driver.state().playback;
            if (finish_before_resume && std::holds_alternative<GameSong>(command) &&
                !preview_movement && !selected->suspend_current && !selected->alternate &&
                playback.ownership.suspended_song == selected->identity &&
                playback.controls.music_volume.remaining && !playback.ownership.paused()) {
                field_resume = *selected;
            } else {
                result = dispatch_song(*selected, preview_movement);
            }
        } else if (const auto* effect = std::get_if<GameSoundEffect>(&command)) {
            result.handled = {DriverRequestFamily::allocation,
                              driver.effect(effect->identity, effect->pan), false};
        } else if (const auto* system = std::get_if<SystemSoundEffect>(&command)) {
            result.handled = {DriverRequestFamily::system_effect,
                              driver.system_effect(system->identity), false};
        } else if (const auto* pause_command = std::get_if<PauseMusic>(&command)) {
            const auto request =
                driver.command(PlaybackCommand::pause, 0, pause_command->paused ? 1 : 0);
            const auto pause = timeline.publish_pause(request);
            performance.append(pause.publication);
            if (replacement)
                replacement->pause(pause_command->paused);
            music_poll = false;
            if (pause.idle)
                begin_service(*pause.idle);
            result.advanced = true;
        } else {
            const auto control = playback_control(command);
            if (!control)
                throw std::logic_error("Unhandled native music command");
            if (const auto* ramp = std::get_if<PlaybackVolumeRamp>(&command);
                ramp && ramp->group != PlaybackGroup::effects)
                finish_before_resume = ramp->finish_before_resume && !ramp->target && ramp->duration;
            if (replacement)
                replacement->before_control(*control, driver.state().playback.controls);
            const auto requested =
                driver.command(control->command, control->duration, control->value);
            if (replacement && control->command == PlaybackCommand::conditional)
                replacement->arm_section();
            // These commands change retained state/dirty masks. Voices and
            // releases publish at their normal service boundaries; inventing an
            // immediate gain/reset here would change fades and effect ownership.
            const auto family = control->command <= PlaybackCommand::pitch ||
                                        control->command == PlaybackCommand::conditional
                                    ? DriverRequestFamily::mix_controls
                                    : DriverRequestFamily::playback_controls;
            result.handled = {family, requested.work, false};
            if (const auto* stop = std::get_if<StopPlayback>(&command);
                stop && stop->group != PlaybackGroup::effects) {
                finish_before_resume = false;
                game_song.reset();
                if (replacement)
                    replacement->stop();
            }
            if (control->command == PlaybackCommand::tempo ||
                control->command == PlaybackCommand::pitch)
                linked_rate = commands.front().linked_rate;
        }
        commands.pop_front();
        return result;
    }
    struct NativeFrame {
        StereoFrame full{}, effects{};
    };
    NativeFrame render_native() {
        if (output_at > std::numeric_limits<SoundTime>::max() - 64)
            throw std::overflow_error("Music timeline exhausted");
        // Resolve source selection through the next priming boundary. The native
        // producer advances independently of SDL's buffer size or device clock.
        while (timeline.available_at() <= output_at + 38) {
            // Stop between music and effects so a command can be assigned to
            // that inspection without advancing an entire service prematurely.
            const auto command =
                !driver.service_pending() || music_poll ? inspect_command() : CommandResult{};
            if (command.advanced) {
                command_ready_at = timeline.available_at();
                continue;
            }
            if (driver.service_pending()) {
                performance.append(
                    timeline.finish_service(driver.finish_service(), command.handled).publication);
                music_poll = false;
                if (command.handled)
                    command_ready_at = timeline.available_at();
                continue;
            }
            const auto poll = timeline.poll_idle(command.handled);
            if (command.handled)
                command_ready_at = timeline.available_at();
            begin_service(poll);
        }
        const auto input =
            performance.controls(output_at, (synthesis.next_sample_index() & 1U) == 0);
        NativeFrame native;
        native.full = synthesis.render(input).echo.output;
        if (replacement) {
            auto effects_input = input;
            const auto effects = performance.effect_voice_mask();
            for (unsigned i = 0; i < effects_input.voices.size(); ++i)
                if ((effects & (1U << i)) == 0)
                    effects_input.voices[i].volume = {};
            // Keep a separate echo history: switching to a recording must not
            // reveal delayed SNES music through the effects bus. Waveforms,
            // modulation, routing and effect gains remain the native controls.
            native.effects = effects_synthesis->render(effects_input).echo.output;
        }
        output_at += 64;
        return native;
    }
    StereoFrame render() {
        if (!replacement)
            return render_native().full;
        const bool advance = !upsampler || upsampler->needs_input();
        const auto native = advance ? render_native() : NativeFrame{};
        const auto music = replacement->render(driver.state().playback.controls,
                                                driver.state().global.output_code,
                                                driver.state().control_countdown);
        // Select after rendering the recording: a missing continuation can
        // return ownership to the native song at the current branch.
        const bool separate =
            replacement->use_separate_mix(driver.state().playback.controls, linked_rate);
        auto result = separate ? native.effects : native.full;
        if (upsampler) {
            if (advance) upsampler->push(result);
            result = upsampler->render();
        }
        const auto bed = replacement->present(music, separate);
        return bed == StereoFrame{} ? result : mix_recording(result, bed);
    }
};
MusicPlayer::MusicPlayer(const ContentPack& pack, std::uint8_t song,
                         std::shared_ptr<const StreamedMusicSource> replacement_music, MusicOutput output)
    : MusicPlayer(load_music_scripts(pack), load_sample_bank(pack), load_echo_filters(pack),
                  load_note_pitches(pack), song, load_game_song_policy(pack),
                  std::move(replacement_music), output) {
    if (impl_->replacement) impl_->replacement->set_opera(pixel_opera(pack));
}
MusicPlayer::MusicPlayer(MusicScripts scripts, SampleBank samples, EchoFilterPresets filters,
                         NotePitchTable pitches, std::uint8_t song, std::bitset<85> song_policy,
                         std::shared_ptr<const StreamedMusicSource> replacement_music, MusicOutput output)
    : impl_(std::make_unique<Impl>(std::move(scripts), std::move(samples), filters, pitches, song,
                                   song_policy, std::move(replacement_music), output)) {}
MusicPlayer::~MusicPlayer() = default;
unsigned MusicPlayer::output_rate() const { return impl_->output_rate(); }
void MusicPlayer::render(std::span<StereoFrame> frames) {
    for (auto& frame : frames)
        frame = impl_->render();
}
void MusicPlayer::schedule(std::uint64_t frame, MusicPlayerCommand command) {
    if (frame < rendered_frames() || frame > (std::numeric_limits<SoundTime>::max() - 192) / 64)
        throw std::invalid_argument("Music command frame outside renderable future");
    const auto at = 128 + frame * 64;
    if (!impl_->commands.empty() && at < impl_->commands.back().at)
        throw std::invalid_argument("Music commands must be scheduled in frame order");
    if (impl_->commands.size() == music_command_capacity)
        throw std::length_error("Music command queue is full");
    if (const auto* song = std::get_if<SongLoad>(&command))
        (void)impl_->scripts.song(song->identity);
    if (const auto* song = std::get_if<GameSong>(&command)) {
        (void)impl_->scripts.song(song->identity);
        if (song->preview_movement && (song->identity != 59 || song->alternate ||
            song->suspend_current || song->preview_movement > tower_continuations.size()))
            throw std::invalid_argument("Invalid music preview movement");
    }
    if (const auto* effect = std::get_if<SystemSoundEffect>(&command))
        (void)impl_->scripts.system_effect(effect->identity);
    const auto control = playback_control(command); // Validate before changing the queue.
    // The Opera failure sends $84 and $85 together. The driver still handles
    // them on separate polls, sometimes a service apart. Avoid briefly
    // switching buses between the two or applying the speed change twice.
    bool pair = false;
    if (impl_->replacement && control && (control->command == PlaybackCommand::tempo ||
        control->command == PlaybackCommand::pitch) && !impl_->commands.empty() &&
        impl_->commands.back().at == at && !impl_->commands.back().linked_rate) {
        const auto previous = playback_control(impl_->commands.back().command);
        const auto other = control->command == PlaybackCommand::tempo ?
            PlaybackCommand::pitch : PlaybackCommand::tempo;
        pair = previous && previous->command == other && previous->duration == control->duration &&
               previous->value == control->value;
    }
    impl_->commands.push_back({at, command, pair});
    if (pair)
        impl_->commands[impl_->commands.size() - 2].linked_rate = true;
}
std::size_t MusicPlayer::pending_commands() const {
    return impl_->commands.size();
}
bool MusicPlayer::commands_ready() const {
    return impl_->commands.empty() && impl_->command_ready_at <= impl_->output_at;
}
std::optional<std::uint8_t> MusicPlayer::playing_song() const {
    return impl_->driver.state().playback.ownership.song;
}
std::uint8_t MusicPlayer::music_position() const {
    // Field F9 waits on a cue number. Derive it from consumed source frames
    // so pausing, suspension and resuming cannot desynchronize the captions.
    if (impl_->replacement)
        if (auto cue = impl_->replacement->cue()) return *cue;
    return impl_->driver.state().global.output_code;
}
bool MusicPlayer::music_finished() const {
    const auto& playback = impl_->driver.state().playback;
    // Event FA observes the driver's selected completion condition: after a
    // music fade to zero, Main reports the remaining fade duration, not live
    // sequencer voices. A silent looping song need not terminate to release it.
    if (!commands_ready() || impl_->field_resume) return false;
    if (playback.controls.fade_status) return playback.controls.music_volume.remaining == 0;
    if (impl_->replacement)
        if (auto ended = impl_->replacement->finished()) return *ended;
    return playback.ownership.music == 0;
}
std::optional<std::uint8_t> MusicPlayer::suspended_song() const {
    return impl_->driver.state().playback.ownership.suspended_song;
}
bool MusicPlayer::paused() const {
    return impl_->driver.state().playback.ownership.paused();
}
PlaybackControls MusicPlayer::playback_controls() const {
    return impl_->driver.state().playback.controls;
}
std::uint64_t MusicPlayer::rendered_frames() const {
    return impl_->synthesis.next_sample_index();
}
} // namespace ff6
