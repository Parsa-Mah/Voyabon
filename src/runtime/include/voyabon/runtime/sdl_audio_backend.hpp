// voyabon-runtime-audio-sdl - optional SDL3 windowed audio backend (M8b.1).
//
// Kept separate from voyabon-runtime so the runtime library remains SDL-free.
// It consumes the same ordered AudioCommand stream as NullAudioBackend; audio
// never feeds back into simulation state/checksums. Build only when SDL3 is
// available (VOYABON_BUILD_GUI/PLAYER/RENDER2D_SDLGPU).
#pragma once

#include <expected>
#include <memory>
#include <string>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/audio.hpp"

namespace voyabon::runtime {

class SdlAudioBackend final : public AudioBackend {
public:
    SdlAudioBackend();
    ~SdlAudioBackend() override;
    SdlAudioBackend(const SdlAudioBackend&) = delete;
    SdlAudioBackend& operator=(const SdlAudioBackend&) = delete;

    /// Initialize the SDL3 audio subsystem (windowed adapter). Fails with a
    /// structured error when SDL audio is unavailable.
    std::expected<void, core::ErrorRecord> open();
    void close();
    bool isOpen() const;

    /// Load a WAV file as a clip via SDL_LoadWAV (bounded size). Ogg Vorbis
    /// decoding is deferred to a later EV if needed (see 2d-runtime.md §5.5).
    std::expected<void, core::ErrorRecord> registerClipWav(const std::string& clip,
                                                           const std::string& path);

    std::expected<void, core::ErrorRecord> submit(const AudioCommand& command) override;
    void reset() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace voyabon::runtime
