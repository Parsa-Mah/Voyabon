// voyabon-runtime - deterministic audio event/command boundary (M8b.1).
//
// The simulation emits ordered audio commands at tick boundaries; audio never
// feeds back into game state or checksums. The runtime is SDL-free: headless
// tests use NullAudioBackend, while the optional SDL3 windowed adapter lives
// in the separate voyabon-runtime-audio-sdl target.
#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

enum class AudioCommandKind : std::uint8_t {
    Play = 0,
    Stop = 1,
    SetVolume = 2,
    SetPan = 3,
    SetPitch = 4,
    SetLoop = 5,
};

struct AudioCommand {
    AudioCommandKind kind = AudioCommandKind::Play;
    std::string clip;
    bool loop = false;
    core::Fixed volume;  // [0, 1]
    core::Fixed pan;     // [-1, 1]
    core::Fixed pitch;   // [0.25, 4]

    AudioCommand();
    bool operator==(const AudioCommand&) const = default;
};

/// Validate an audio command (safe clip id, clamped fixed-point ranges).
std::optional<core::ErrorRecord> validateAudioCommand(const AudioCommand& command,
                                                      const std::string& field = "audio");

/// Platform-neutral audio command sink. Implementations consume ordered
/// commands; failures are structured diagnostics and never affect simulation.
class AudioBackend {
public:
    virtual ~AudioBackend() = default;
    virtual std::expected<void, core::ErrorRecord> submit(const AudioCommand& command) = 0;
    virtual void reset() = 0;
};

/// Headless deterministic backend: records commands and logical sound state,
/// reports missing-asset diagnostics when a clip catalog is configured.
class NullAudioBackend final : public AudioBackend {
public:
    struct SoundState {
        bool loop = false;
        core::Fixed volume;
        core::Fixed pan;
        core::Fixed pitch;
    };

    explicit NullAudioBackend(std::set<std::string> catalog = {}, bool requireCatalog = false);

    std::expected<void, core::ErrorRecord> submit(const AudioCommand& command) override;
    void reset() override;

    const std::vector<AudioCommand>& commands() const { return commands_; }
    const std::vector<core::ErrorRecord>& diagnostics() const { return diagnostics_; }
    const std::map<std::string, SoundState>& activeSounds() const { return active_; }
    std::uint64_t appliedCount() const { return applied_; }

private:
    std::set<std::string> catalog_;
    bool requireCatalog_ = false;
    std::vector<AudioCommand> commands_;
    std::vector<core::ErrorRecord> diagnostics_;
    std::map<std::string, SoundState> active_;
    std::uint64_t applied_ = 0;
};

}  // namespace voyabon::runtime
