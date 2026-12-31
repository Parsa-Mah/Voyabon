// voyabon-runtime - audio command validation and headless null backend.
#include "voyabon/runtime/audio.hpp"

#include <utility>

#include "voyabon/project.hpp"

namespace voyabon::runtime {

namespace {

core::Fixed fixedInt(std::int32_t whole) {
    return core::Fixed::fromBacking(whole * core::Fixed::kOne).value();
}

}  // namespace

AudioCommand::AudioCommand() : volume(fixedInt(1)), pan(core::Fixed()), pitch(fixedInt(1)) {}

std::optional<core::ErrorRecord> validateAudioCommand(const AudioCommand& command,
                                                      const std::string& field) {
    if (!core::isSafeFileId(command.clip)) {
        return core::ErrorRecord("invalid-id", "audio clip reference must be a safe lowercase id",
                                 nlohmann::json{{"field", field + ".clip"}});
    }
    if (command.volume.backing() < 0 || command.volume.backing() > core::Fixed::kOne) {
        return core::ErrorRecord("out-of-range", "audio volume must be within [0, 1]",
                                 nlohmann::json{{"field", field + ".volume"}});
    }
    if (command.pan.backing() < -core::Fixed::kOne || command.pan.backing() > core::Fixed::kOne) {
        return core::ErrorRecord("out-of-range", "audio pan must be within [-1, 1]",
                                 nlohmann::json{{"field", field + ".pan"}});
    }
    if (command.pitch.backing() < core::Fixed::kOne / 4 ||
        command.pitch.backing() > 4 * core::Fixed::kOne) {
        return core::ErrorRecord("out-of-range", "audio pitch must be within [0.25, 4]",
                                 nlohmann::json{{"field", field + ".pitch"}});
    }
    return std::nullopt;
}

NullAudioBackend::NullAudioBackend(std::set<std::string> catalog, bool requireCatalog)
    : catalog_(std::move(catalog)), requireCatalog_(requireCatalog) {}

std::expected<void, core::ErrorRecord> NullAudioBackend::submit(const AudioCommand& command) {
    if (auto error = validateAudioCommand(command)) return std::unexpected(*error);
    if (requireCatalog_ || !catalog_.empty()) {
        if (catalog_.count(command.clip) == 0) {
            core::ErrorRecord diagnostic(
                "unknown-audio-asset", "audio clip is not present in the asset catalog",
                nlohmann::json{{"clip", command.clip}, {"kind", static_cast<int>(command.kind)}});
            diagnostics_.push_back(diagnostic);
            return std::unexpected(diagnostic);
        }
    }
    commands_.push_back(command);
    ++applied_;
    switch (command.kind) {
        case AudioCommandKind::Play: {
            SoundState state;
            state.loop = command.loop;
            state.volume = command.volume;
            state.pan = command.pan;
            state.pitch = command.pitch;
            active_[command.clip] = state;
            break;
        }
        case AudioCommandKind::Stop:
            active_.erase(command.clip);
            break;
        case AudioCommandKind::SetVolume:
            if (auto it = active_.find(command.clip); it != active_.end()) {
                it->second.volume = command.volume;
            }
            break;
        case AudioCommandKind::SetPan:
            if (auto it = active_.find(command.clip); it != active_.end()) {
                it->second.pan = command.pan;
            }
            break;
        case AudioCommandKind::SetPitch:
            if (auto it = active_.find(command.clip); it != active_.end()) {
                it->second.pitch = command.pitch;
            }
            break;
        case AudioCommandKind::SetLoop:
            if (auto it = active_.find(command.clip); it != active_.end()) {
                it->second.loop = command.loop;
            }
            break;
    }
    return {};
}

void NullAudioBackend::reset() {
    commands_.clear();
    diagnostics_.clear();
    active_.clear();
    applied_ = 0;
}

}  // namespace voyabon::runtime
