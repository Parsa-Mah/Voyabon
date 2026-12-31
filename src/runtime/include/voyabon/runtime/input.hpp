// voyabon-runtime - deterministic headless input model and action mapping.
//
// An InputFrame is a per-tick snapshot of raw control values sampled by a
// windowed adapter or a test (no OS polling here). ActionMap evaluates named
// digital/axis actions in fixed point; deadzones, scaling, binding order, and
// edge state are deterministic. Action maps are programmatic in M8b.0 (no
// project document yet).
#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

inline constexpr std::size_t kMaxActions = 64;
inline constexpr std::size_t kMaxBindingsPerAction = 16;
inline constexpr std::int32_t kMaxBindingScaleUnits = 8;

enum class InputDevice : std::uint8_t {
    Keyboard = 0,
    MouseButton = 1,
    MouseAxis = 2,
    GamepadButton = 3,
    GamepadAxis = 4,
};

struct InputControl {
    InputDevice device = InputDevice::Keyboard;
    std::uint16_t deviceIndex = 0;
    std::uint16_t code = 0;

    bool operator==(const InputControl&) const = default;
    auto operator<=>(const InputControl&) const = default;
};

/// Raw control values for one tick. Buttons are 0/1; axes are [-1, 1].
class InputFrame {
public:
    std::expected<void, core::ErrorRecord> setButton(const InputControl& control, bool pressed);
    std::expected<void, core::ErrorRecord> setAxis(const InputControl& control, core::Fixed value);

    /// Missing controls are neutral (0).
    core::Fixed value(const InputControl& control) const;
    bool button(const InputControl& control) const;

    const std::map<InputControl, core::Fixed>& values() const { return values_; }

private:
    std::map<InputControl, core::Fixed> values_;
};

enum class ActionKind : std::uint8_t { Digital = 0, Axis = 1 };

struct ActionBinding {
    InputControl control;
    /// Signed multiplier applied to the (deadzoned) control value; 0 is rejected.
    core::Fixed scale;
    /// Optional per-binding deadzone overriding the action default.
    std::optional<core::Fixed> deadzone;

    ActionBinding();
    bool operator==(const ActionBinding&) const = default;
};

struct ActionDefinition {
    std::string name;
    ActionKind kind = ActionKind::Digital;
    core::Fixed deadzone;
    std::vector<ActionBinding> bindings;

    ActionDefinition();
    bool operator==(const ActionDefinition&) const = default;
};

struct ActionStateEntry {
    core::Fixed previous;
    core::Fixed current;

    bool operator==(const ActionStateEntry&) const = default;
};

/// Per-action previous/current values (digital: 0/1, axis: [-1, 1]).
struct ActionState {
    std::map<std::string, ActionStateEntry> entries;

    const ActionStateEntry* find(const std::string& name) const;
    core::Fixed value(const std::string& name) const;
    bool pressed(const std::string& name) const;
    bool released(const std::string& name) const;
    bool held(const std::string& name) const;
};

/// Named actions mapped to controls. Bindings are stored in canonical sorted
/// order so evaluation is independent of insertion order.
class ActionMap {
public:
    std::expected<void, core::ErrorRecord> addAction(ActionDefinition definition);

    const ActionDefinition* find(const std::string& name) const;
    const std::map<std::string, ActionDefinition>& actions() const { return actions_; }

    /// Evaluate every action for one tick against `input`. Previous values
    /// come from `previous` (missing entries default to 0).
    std::expected<ActionState, core::ErrorRecord>
    evaluate(const InputFrame& input, const ActionState* previous = nullptr) const;

private:
    std::map<std::string, ActionDefinition> actions_;
};

}  // namespace voyabon::runtime
