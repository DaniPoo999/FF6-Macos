#pragma once
#include "ff6/mixer.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

// The game owns time. Only rendered PCM may be discarded here. SDL's logical
// default device follows changes of physical output without a game restart.
class GameAudioOutput {
  public:
    explicit GameAudioOutput(unsigned rate)
        : spec_{SDL_AUDIO_S16, 2, static_cast<int>(rate)} {
        open();
    }

    struct Stats {
        std::uint64_t max_queued_bytes = 0;
        std::uint64_t resyncs = 0;
        std::uint64_t opens = 0;
        std::uint64_t skipped_frames = 0;
    };
    const Stats& stats() const { return stats_; }
    SDL_AudioDeviceID device() const { return device_; }
    bool muted() const { return muted_; }
    bool dummy() const {
        const auto* driver = SDL_GetCurrentAudioDriver();
        return driver && std::string_view(driver) == "dummy";
    }

    void handle_event(const SDL_Event& event) {
        if (event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED && !event.adevice.recording &&
            device_ && event.adevice.which == device_) {
            disconnect("playback device removed");
            retry_at_ = 0;
        } else if (event.type == SDL_EVENT_AUDIO_DEVICE_ADDED && !event.adevice.recording &&
                   !device_) {
            // Defer opening until the next game tick, including during movies.
            retry_at_ = 0;
        }
    }

    // A Mac can wake with a different default output. Retire the pre-sleep
    // stream and its samples, then reacquire only when gameplay advances.
    void after_wake() {
        reset_stream();
        retry_at_ = 0;
    }

    void set_muted(bool value) {
        muted_ = value;
        if (stream_ && !apply_gain())
            disconnect(SDL_GetError());
    }

    void activate(bool active) {
        // Each replacement stream starts paused. Prime it with two fresh
        // ticks, independent of how long the session has already been running.
        const bool play = active && primed_;
        if (!stream_ || play == playing_)
            return;
        if (!(play ? SDL_ResumeAudioStreamDevice(stream_.get())
                   : SDL_PauseAudioStreamDevice(stream_.get()))) {
            disconnect(SDL_GetError());
            return;
        }
        playing_ = play;
    }

    void submit(std::span<const ff6::StereoFrame> block) {
        if (!stream_ && SDL_GetTicks() >= retry_at_)
            open();
        if (!stream_ || !enqueue(block))
            stats_.skipped_frames += block.size();
    }

  private:
    SDL_AudioSpec spec_;
    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> stream_{
        nullptr, SDL_DestroyAudioStream};
    SDL_AudioDeviceID device_ = 0;
    Stats stats_;
    Uint64 retry_at_ = 0;
    int previous_bytes_ = 0;
    bool muted_ = false, playing_ = false, primed_ = false, waiting_for_drain_ = false;

    bool apply_gain() { return SDL_SetAudioStreamGain(stream_.get(), muted_ ? 0.0f : 1.0f); }

    void reset_stream() {
        stream_.reset();
        device_ = 0;
        playing_ = primed_ = waiting_for_drain_ = false;
        previous_bytes_ = 0;
    }

    void disconnect(const char* reason) {
        if (!retry_at_)
            SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Audio output unavailable (%s), retrying", reason);
        reset_stream();
        retry_at_ = SDL_GetTicks() + 1000;
    }

    void open() {
        if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            disconnect(SDL_GetError());
            return;
        }
        stream_.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec_,
                                                nullptr, nullptr));
        if (stream_)
            device_ = SDL_GetAudioStreamDevice(stream_.get());
        if (!device_ || !apply_gain()) {
            disconnect(SDL_GetError());
            return;
        }
        retry_at_ = 0;
        ++stats_.opens;
        const auto* driver = SDL_GetCurrentAudioDriver();
        const auto* name = SDL_GetAudioDeviceName(device_);
        SDL_Log("Field output: %s / %s / mixer %d Hz", driver ? driver : "unknown driver",
                name ? name : "default device", spec_.freq);
    }

    bool enqueue(std::span<const ff6::StereoFrame> block) {
        // SDL reports input bytes, so the same 16-tick bound applies at both
        // the native and recorded sample rates, regardless of device format.
        const auto bytes = static_cast<int>(block.size_bytes());
        int queued = SDL_GetAudioStreamQueued(stream_.get());
        if (queued < 0) {
            disconnect(SDL_GetError());
            return false;
        }
        if (queued < previous_bytes_)
            waiting_for_drain_ = false;
        if (queued > 15 * bytes) {
            if (waiting_for_drain_ && playing_) {
                // A full second queue without consuming a single byte is a
                // stalled device. A slow but draining output can stay open.
                disconnect("playback stalled");
                return false;
            }
            activate(false);
            if (!stream_)
                return false;
            if (!SDL_ClearAudioStream(stream_.get())) {
                disconnect(SDL_GetError());
                return false;
            }
            queued = 0;
            primed_ = false;
            waiting_for_drain_ = true;
            ++stats_.resyncs;
        }
        if (!SDL_PutAudioStreamData(stream_.get(), block.data(), bytes)) {
            disconnect(SDL_GetError());
            return false;
        }
        previous_bytes_ = queued + bytes;
        primed_ = primed_ || previous_bytes_ >= 2 * bytes;
        stats_.max_queued_bytes = std::max(stats_.max_queued_bytes,
                                           static_cast<std::uint64_t>(previous_bytes_));
        return true;
    }
};
