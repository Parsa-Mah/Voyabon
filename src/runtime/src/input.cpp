// voyabon-runtime - deterministic input/action evaluation.
#include "voyabon/runtime/input.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "internal.hpp"
#include "voyabon/project.hpp"

namespace voyabon::runtime {

namespace {

bool isValidDevice(InputDevice device) {
    switch (device) {
        case InputDevice::Keyboard:
        case InputDevice::MouseButton:
        case InputDevice::MouseAxis:
        case InputDevice::GamepadButton:
        case InputDevice::GamepadAxis:
            return true;
    }
    return false;
}

bool isButtonDevice(InputDevice device) {
    return device == InputDevice::Keyboard || device == InputDevice::MouseButton ||
           device == InputDevice::GamepadButton;
}

bool isAxisDevice(InputDevice device) {
    return device == InputDevice::MouseAxis || device == InputDevice::GamepadAxis;
}

bool validControl(const InputControl& control) {
    return isValidDevice(control.device);
}

bool validDeadzone(core::Fixed deadzone) {
    return deadzone.backing() >= 0 && deadzone.backing() < kFixedOne;
}

std::expected<core::Fixed, core::ErrorRecord> evaluateBinding(const ActionDefinition& action,
                                                              const ActionBinding& binding,
                                                              const InputFrame& input) {
    const core::Fixed raw = input.value(binding.control);
    if (action.kind == ActionKind::Digital) {
        auto scaled = fixedMul(raw, binding.scale, "input.digital");
        if (!scaled) return std::unexpected(scaled.error());
        return scaled->backing() > 0 ? core::Fixed::fromBacking(kFixedOne).value() : core::Fixed();
    }

    const core::Fixed deadzone = binding.deadzone.value_or(action.deadzone);
    core::Fixed deadzoned;
    if (raw.backing() == 0 || std::abs(raw.backing()) <= deadzone.backing()) {
        deadzoned = core::Fixed();
    } else {
        const std::int64_t magnitude =
            raw.backing() < 0 ? -static_cast<std::int64_t>(raw.backing()) : raw.backing();
        const std::int64_t net = magnitude - deadzone.backing();
        const std::int64_t denominator = static_cast<std::int64_t>(kFixedOne) - deadzone.backing();
        const std::int64_t rescaled = (net * kFixedOne) / denominator;
        const std::int32_t signedBacking =
            static_cast<std::int32_t>(raw.backing() < 0 ? -rescaled : rescaled);
        deadzoned = core::Fixed::fromBacking(signedBacking).value();
    }
    return fixedMul(deadzoned, binding.scale, "input.axis");
}

}  // namespace

ActionBinding::ActionBinding() : scale(core::Fixed::fromBacking(kFixedOne).value()) {}

ActionDefinition::ActionDefinition() : deadzone(core::Fixed::fromDecimal("0.2").value()) {}

std::expected<void, core::ErrorRecord> InputFrame::setButton(const InputControl& control,
                                                             bool pressed) {
    if (!validControl(control) || !isButtonDevice(control.device)) {
        return std::unexpected(detail::makeError(
            "invalid-value", "button input requires a keyboard/mouse-button/gamepad-button control",
            nlohmann::json{{"field", "input.control"}}));
    }
    values_[control] = core::Fixed::fromBacking(pressed ? kFixedOne : 0).value();
    return {};
}

std::expected<void, core::ErrorRecord> InputFrame::setAxis(const InputControl& control,
                                                           core::Fixed value) {
    if (!validControl(control) || !isAxisDevice(control.device)) {
        return std::unexpected(detail::makeError(
            "invalid-value", "axis input requires a mouse-axis/gamepad-axis control",
            nlohmann::json{{"field", "input.control"}}));
    }
    if (value.backing() < -kFixedOne || value.backing() > kFixedOne) {
        return std::unexpected(detail::makeError("out-of-range",
                                                 "axis input must be normalized to [-1, 1]",
                                                 nlohmann::json{{"field", "input.axis"}}));
    }
    values_[control] = value;
    return {};
}

core::Fixed InputFrame::value(const InputControl& control) const {
    const auto it = values_.find(control);
    return it == values_.end() ? core::Fixed() : it->second;
}

bool InputFrame::button(const InputControl& control) const {
    return value(control).backing() != 0;
}

const ActionStateEntry* ActionState::find(const std::string& name) const {
    const auto it = entries.find(name);
    return it == entries.end() ? nullptr : &it->second;
}

core::Fixed ActionState::value(const std::string& name) const {
    const ActionStateEntry* entry = find(name);
    return entry == nullptr ? core::Fixed() : entry->current;
}

bool ActionState::pressed(const std::string& name) const {
    const ActionStateEntry* entry = find(name);
    return entry != nullptr && entry->current.backing() > 0 && entry->previous.backing() <= 0;
}

bool ActionState::released(const std::string& name) const {
    const ActionStateEntry* entry = find(name);
    return entry != nullptr && entry->current.backing() <= 0 && entry->previous.backing() > 0;
}

bool ActionState::held(const std::string& name) const {
    const ActionStateEntry* entry = find(name);
    return entry != nullptr && entry->current.backing() > 0;
}

std::expected<void, core::ErrorRecord> ActionMap::addAction(ActionDefinition definition) {
    if (!core::isSafeFileId(definition.name)) {
        return std::unexpected(detail::makeError(
            "invalid-id", "action name must be a safe lowercase id (max 64 chars)",
            nlohmann::json{{"field", "action.name"}}));
    }
    if (actions_.size() >= kMaxActions) {
        return std::unexpected(
            detail::makeError("out-of-range", "action count exceeds the maximum",
                              nlohmann::json{{"field", "actions"}, {"limit", kMaxActions}}));
    }
    if (actions_.count(definition.name) != 0) {
        return std::unexpected(
            detail::makeError("duplicate-id", "duplicate action name",
                              nlohmann::json{{"field", "action.name"}, {"name", definition.name}}));
    }
    if (definition.kind != ActionKind::Digital && definition.kind != ActionKind::Axis) {
        return std::unexpected(
            detail::makeError("invalid-value", "action kind must be digital or axis",
                              nlohmann::json{{"field", "action.kind"}, {"name", definition.name}}));
    }
    if (!validDeadzone(definition.deadzone)) {
        return std::unexpected(detail::makeError(
            "out-of-range", "action deadzone must be in [0, 1)",
            nlohmann::json{{"field", "action.deadzone"}, {"name", definition.name}}));
    }
    if (definition.bindings.size() > kMaxBindingsPerAction) {
        return std::unexpected(detail::makeError("out-of-range",
                                                 "action binding count exceeds the maximum",
                                                 nlohmann::json{{"field", "action.bindings"},
                                                                {"name", definition.name},
                                                                {"limit", kMaxBindingsPerAction}}));
    }
    for (const ActionBinding& binding : definition.bindings) {
        if (!validControl(binding.control)) {
            return std::unexpected(detail::makeError(
                "invalid-value", "binding control has an unknown device kind",
                nlohmann::json{{"field", "action.bindings.control"}, {"name", definition.name}}));
        }
        const std::int64_t scale = binding.scale.backing();
        if (scale == 0 || scale < -kMaxBindingScaleUnits * kFixedOne ||
            scale > kMaxBindingScaleUnits * kFixedOne) {
            return std::unexpected(detail::makeError(
                "out-of-range", "binding scale must be non-zero within [-8, 8]",
                nlohmann::json{{"field", "action.bindings.scale"}, {"name", definition.name}}));
        }
        if (binding.deadzone.has_value() && !validDeadzone(*binding.deadzone)) {
            return std::unexpected(detail::makeError(
                "out-of-range", "binding deadzone must be in [0, 1)",
                nlohmann::json{{"field", "action.bindings.deadzone"}, {"name", definition.name}}));
        }
    }

    std::sort(definition.bindings.begin(), definition.bindings.end(),
              [](const ActionBinding& a, const ActionBinding& b) {
                  if (a.control != b.control) return a.control < b.control;
                  if (a.scale != b.scale) return a.scale < b.scale;
                  const bool aHas = a.deadzone.has_value();
                  const bool bHas = b.deadzone.has_value();
                  if (aHas != bHas) return aHas < bHas;
                  if (aHas && *a.deadzone != *b.deadzone) return *a.deadzone < *b.deadzone;
                  return false;
              });
    const std::string name = definition.name;
    actions_.emplace(name, std::move(definition));
    return {};
}

const ActionDefinition* ActionMap::find(const std::string& name) const {
    const auto it = actions_.find(name);
    return it == actions_.end() ? nullptr : &it->second;
}

std::expected<ActionState, core::ErrorRecord>
ActionMap::evaluate(const InputFrame& input, const ActionState* previous) const {
    ActionState state;
    for (const auto& [name, definition] : actions_) {
        core::Fixed current;
        if (definition.kind == ActionKind::Digital) {
            for (const ActionBinding& binding : definition.bindings) {
                auto value = evaluateBinding(definition, binding, input);
                if (!value) return std::unexpected(value.error());
                if (value->backing() > 0) {
                    current = core::Fixed::fromBacking(kFixedOne).value();
                    break;
                }
            }
        } else {
            std::int64_t sum = 0;
            for (const ActionBinding& binding : definition.bindings) {
                auto value = evaluateBinding(definition, binding, input);
                if (!value) return std::unexpected(value.error());
                sum += value->backing();
                if (sum > kFixedOne) sum = kFixedOne;
                if (sum < -kFixedOne) sum = -kFixedOne;
            }
            current = core::Fixed::fromBacking(static_cast<std::int32_t>(sum)).value();
        }
        const ActionStateEntry* prior = previous != nullptr ? previous->find(name) : nullptr;
        const core::Fixed priorValue = prior != nullptr ? prior->current : core::Fixed();
        state.entries.emplace(name, ActionStateEntry{priorValue, current});
    }
    return state;
}

}  // namespace voyabon::runtime
