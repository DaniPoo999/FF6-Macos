#pragma once
#import <Foundation/Foundation.h>
#include <chrono>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <thread>

namespace ff6::media {
inline void terminate(NSTask* task) {
    if (!task.running) return;
    [task terminate];
    // FFmpeg normally exits on SIGTERM. Bound cancellation of a stuck external
    // executable and signal only the process this conversion launched.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (task.running && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (task.running) kill(task.processIdentifier, SIGKILL);
    [task waitUntilExit];
}

// Only the Builder starts the helper. Bound cancellation, wall time and disk
// use identically for the two local media conversion paths.
inline void convert(NSTask* task, const std::filesystem::path& output,
                    const std::filesystem::path& diagnostics, std::uintmax_t limit,
                    const std::function<bool()>& cancelled) {
    auto fail = [](const char* reason) { throw std::runtime_error(reason); };
    auto checkpoint = [&] {
        if (cancelled && cancelled()) fail("Media conversion cancelled");
    };
    checkpoint();
    task.standardInput = [NSFileHandle fileHandleWithNullDevice];
    task.standardOutput = [NSFileHandle fileHandleWithNullDevice];
    NSString* logPath = [NSString stringWithUTF8String:diagnostics.c_str()];
    if (!logPath || ![[NSFileManager defaultManager] createFileAtPath:logPath
                                                contents:nil attributes:nil])
        fail("cannot create converter diagnostics");
    NSFileHandle* log = [NSFileHandle fileHandleForWritingAtPath:logPath];
    if (!log) fail("Cannot open converter diagnostics");
    task.standardError = log;
    NSError* error = nil;
    if (![task launchAndReturnError:&error]) {
        [log closeFile];
        fail("Cannot launch the bundled media converter");
    }
    try {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(5);
        while (task.running) {
            checkpoint();
            if (std::chrono::steady_clock::now() > deadline) fail("FFmpeg conversion timed out");
            if (std::filesystem::file_size(diagnostics) > 1024U * 1024U)
                fail("FFmpeg produced excessive diagnostics");
            if (std::filesystem::exists(output) && std::filesystem::file_size(output) > limit)
                fail("converted media exceeds the file limit");
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
        [task waitUntilExit];
        checkpoint();
        if (!std::filesystem::is_regular_file(output) || std::filesystem::file_size(output) > limit)
            fail("Missing or oversized media output");
        if (task.terminationReason != NSTaskTerminationReasonExit || task.terminationStatus != 0)
            fail("The bundled converter could not process this media file");
    } catch (...) {
        terminate(task);
        [log closeFile];
        throw;
    }
    [log closeFile];
}
} // namespace ff6::media
