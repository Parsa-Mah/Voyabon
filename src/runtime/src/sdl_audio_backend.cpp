// voyabon-runtime-audio-sdl - SDL3 audio command consumer (M8b.1).
#include "voyabon/runtime/sdl_audio_backend.hpp"

#include <map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "voyabon/project.hpp"

namespace voyabon::runtime {

namespace {

constexpr std::uint32_t kMaxWavBytes = 16u * 1024u * 1024u;

float toFloat(core::Fixed value) {
    return static_cast<float>(value.backing()) / 65536.0f;
}

core::ErrorRecord sdlError(const char* code, const std::string& message, const char* sdlMessage) {
    return core::ErrorRecord(
        code, message, nlohmann::json{{"sdl_error", sdlMessage != nullptr ? sdlMessage : ""}});
}

}  // namespace

struct SdlAudioBackend::Impl {
    struct Clip {
        SDL_AudioSpec spec{};
        std::vector<std::uint8_t> bytes;
        std::uint32_t sampleRate = 0;
    };
    bool opened = false;
    std::map<std::string, Clip> clips;
    std::map<std::string, SDL_AudioStream*> streams;

    void stopAll() {
        for (auto& [clip, stream] : streams) {
            if (stream != nullptr) SDL_DestroyAudioStream(stream);
        }
        streams.clear();
    }

    ~Impl() { stopAll(); }
};

SdlAudioBackend::SdlAudioBackend() : impl_(std::make_unique<Impl>()) {}
SdlAudioBackend::~SdlAudioBackend() {
    close();
}

std::expected<void, core::ErrorRecord> SdlAudioBackend::open() {
    if (impl_->opened) return {};
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        return std::unexpected(
            sdlError("audio-unavailable", "SDL audio subsystem failed to start", SDL_GetError()));
    }
    impl_->opened = true;
    return {};
}

void SdlAudioBackend::close() {
    if (!impl_) return;
    impl_->stopAll();
    impl_->clips.clear();
    if (impl_->opened) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        impl_->opened = false;
    }
}

bool SdlAudioBackend::isOpen() const {
    return impl_ && impl_->opened;
}

std::expected<void, core::ErrorRecord> SdlAudioBackend::registerClipWav(const std::string& clip,
                                                                        const std::string& path) {
    if (!core::isSafeFileId(clip)) {
        return std::unexpected(core::ErrorRecord("invalid-id",
                                                 "audio clip id must be a safe lowercase id",
                                                 nlohmann::json{{"field", "clip"}, {"limit", 64}}));
    }
    if (!impl_->opened) {
        return std::unexpected(core::ErrorRecord("audio-unavailable", "audio backend is not open",
                                                 nlohmann::json::object()));
    }
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
    if (io == nullptr) {
        return std::unexpected(
            sdlError("audio-clip-open-failed", "cannot open WAV clip file", SDL_GetError()));
    }
    const std::int64_t size = SDL_GetIOSize(io);
    if (size <= 0 || static_cast<std::uint64_t>(size) > kMaxWavBytes) {
        SDL_CloseIO(io);
        return std::unexpected(
            core::ErrorRecord("out-of-range", "WAV clip size is outside the supported bound",
                              nlohmann::json{{"limit", kMaxWavBytes}, {"bytes", size}}));
    }
    SDL_AudioSpec spec{};
    Uint8* buffer = nullptr;
    Uint32 length = 0;
    if (!SDL_LoadWAV_IO(io, true, &spec, &buffer, &length) || buffer == nullptr || length == 0) {
        if (buffer != nullptr) SDL_free(buffer);
        return std::unexpected(
            sdlError("audio-decode-failed", "SDL_LoadWAV failed", SDL_GetError()));
    }
    Impl::Clip loaded;
    loaded.spec = spec;
    loaded.sampleRate = static_cast<std::uint32_t>(spec.freq);
    loaded.bytes.assign(buffer, buffer + length);
    SDL_free(buffer);
    impl_->clips[clip] = std::move(loaded);
    return {};
}

std::expected<void, core::ErrorRecord> SdlAudioBackend::submit(const AudioCommand& command) {
    if (auto error = validateAudioCommand(command)) return std::unexpected(std::move(*error));
    if (!impl_->opened) {
        return std::unexpected(core::ErrorRecord("audio-unavailable", "audio backend is not open",
                                                 nlohmann::json::object()));
    }
    const auto clipIt = impl_->clips.find(command.clip);
    if (clipIt == impl_->clips.end()) {
        return std::unexpected(core::ErrorRecord(
            "unknown-audio-asset", "audio clip has not been registered with the backend",
            nlohmann::json{{"clip", command.clip}}));
    }
    auto streamIt = impl_->streams.find(command.clip);
    switch (command.kind) {
        case AudioCommandKind::Play: {
            if (streamIt != impl_->streams.end()) {
                SDL_DestroyAudioStream(streamIt->second);
                impl_->streams.erase(streamIt);
            }
            SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(
                SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &clipIt->second.spec, nullptr, nullptr);
            if (stream == nullptr) {
                return std::unexpected(sdlError(
                    "audio-play-failed", "cannot open SDL audio device stream", SDL_GetError()));
            }
            SDL_SetAudioStreamGain(stream, toFloat(command.volume));
            SDL_SetAudioStreamFrequencyRatio(stream, toFloat(command.pitch));
            // Pan is a fixed-point command field; SDL3's audio-stream API has
            // no portable pan control, so it is validated and carried only.
            const Impl::Clip& clip = clipIt->second;
            if (!clip.bytes.empty()) {
                SDL_PutAudioStreamData(stream, clip.bytes.data(),
                                       static_cast<int>(clip.bytes.size()));
            }
            if (!SDL_ResumeAudioStreamDevice(stream)) {
                SDL_DestroyAudioStream(stream);
                return std::unexpected(sdlError("audio-play-failed",
                                                "cannot resume SDL audio stream", SDL_GetError()));
            }
            impl_->streams.emplace(command.clip, stream);
            return {};
        }
        case AudioCommandKind::Stop:
            if (streamIt != impl_->streams.end()) {
                SDL_DestroyAudioStream(streamIt->second);
                impl_->streams.erase(streamIt);
            }
            return {};
        case AudioCommandKind::SetVolume:
            if (streamIt != impl_->streams.end()) {
                SDL_SetAudioStreamGain(streamIt->second, toFloat(command.volume));
            }
            return {};
        case AudioCommandKind::SetPan:
            return {};
        case AudioCommandKind::SetPitch:
            if (streamIt != impl_->streams.end()) {
                SDL_SetAudioStreamFrequencyRatio(streamIt->second, toFloat(command.pitch));
            }
            return {};
        case AudioCommandKind::SetLoop:
            // Loop metadata is tracked by the headless backend / future mixer;
            // SDL3's stream API replays one buffer per Play in M8b.1.
            return {};
    }
    return {};
}

void SdlAudioBackend::reset() {
    if (!impl_) return;
    impl_->stopAll();
    impl_->clips.clear();
}

}  // namespace voyabon::runtime
