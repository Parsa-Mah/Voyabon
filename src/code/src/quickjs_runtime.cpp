// voyabon-code - capability-bound QuickJS runtime (P5.6).
//
// A fresh JSRuntime/JSContext is created per run. The context has only the
// JavaScript language built-ins plus the single injected host bridge; there is
// no std/os module loader, filesystem, network, process, timer, or dynamic
// import path. Memory, stack, output, call, and wall-clock limits are enforced
// here. Scopes and approvals are enforced by the host handler in the service,
// never by the interpreter.
#include "voyabon/code.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <utility>

#include <quickjs.h>

namespace voyabon::code {
namespace {

constexpr std::uint64_t kMaxInterrupts = 20'000'000;
constexpr std::uint64_t kTimeoutCheckMask = 255;
constexpr std::size_t kMinMemoryBytes = 1 * 1024 * 1024;
constexpr std::size_t kMinStackBytes = 64 * 1024;

struct EvalState {
    const RuntimeLimits* limits = nullptr;
    const HostHandler* host = nullptr;
    std::chrono::steady_clock::time_point deadline;
    bool timedOut = false;
    bool steppedOut = false;
    std::size_t calls = 0;
    std::uint64_t interrupts = 0;
};

int interruptHandler(JSContext*, void* opaque) {
    auto* state = static_cast<EvalState*>(opaque);
    ++state->interrupts;
    if (state->interrupts > kMaxInterrupts) {
        state->steppedOut = true;
        return 1;
    }
    if ((state->interrupts & kTimeoutCheckMask) == 0 &&
        std::chrono::steady_clock::now() > state->deadline) {
        state->timedOut = true;
        return 1;
    }
    return 0;
}

std::string exceptionMessage(JSContext* ctx, JSValueConst exception) {
    const auto stringProperty = [&](JSValueConst object, const char* name) {
        JSValue value = JS_GetPropertyStr(ctx, object, name);
        std::string text;
        if (JS_IsString(value)) {
            const char* bytes = JS_ToCString(ctx, value);
            if (bytes != nullptr) {
                text = bytes;
                JS_FreeCString(ctx, bytes);
            }
        }
        JS_FreeValue(ctx, value);
        return text;
    };
    if (JS_IsString(exception)) {
        const char* text = JS_ToCString(ctx, exception);
        std::string message = text != nullptr ? text : "script error";
        if (text != nullptr) JS_FreeCString(ctx, text);
        return message;
    }
    if (!JS_IsObject(exception)) {
        const char* text = JS_ToCString(ctx, exception);
        std::string message = text != nullptr ? text : "script error";
        if (text != nullptr) JS_FreeCString(ctx, text);
        return message;
    }
    const std::string name = stringProperty(exception, "name");
    const std::string message = stringProperty(exception, "message");
    std::string stack = stringProperty(exception, "stack");
    if (stack.size() > 4096) stack.resize(4096);
    if (!message.empty()) {
        std::string text = name.empty() ? message : name + ": " + message;
        if (!stack.empty()) text += "\n" + stack;
        return text;
    }
    if (!stack.empty()) return stack;
    return name.empty() ? "script error" : name;
}

struct ExceptionInfo {
    std::string message;
    std::string code;
    std::string serviceCode;
    nlohmann::json data = nlohmann::json::object();
};

nlohmann::json valueToJson(JSContext* ctx, JSValueConst value, bool& serializable,
                           std::size_t& bytes);

ExceptionInfo exceptionInfo(JSContext* ctx) {
    JSValue exception = JS_GetException(ctx);
    ExceptionInfo info;
    info.message = exceptionMessage(ctx, exception);
    if (JS_IsObject(exception)) {
        const auto stringProperty = [&](const char* name) {
            JSValue value = JS_GetPropertyStr(ctx, exception, name);
            std::string text;
            if (JS_IsString(value)) {
                const char* bytes = JS_ToCString(ctx, value);
                if (bytes != nullptr) {
                    text = bytes;
                    JS_FreeCString(ctx, bytes);
                }
            }
            JS_FreeValue(ctx, value);
            return text;
        };
        info.code = stringProperty("code");
        info.serviceCode = stringProperty("service_code");
        JSValue data = JS_GetPropertyStr(ctx, exception, "data");
        if (JS_IsObject(data)) {
            bool serializable = true;
            std::size_t bytes = 0;
            nlohmann::json parsed = valueToJson(ctx, data, serializable, bytes);
            if (serializable && parsed.is_object()) info.data = std::move(parsed);
        }
        JS_FreeValue(ctx, data);
    }
    JS_FreeValue(ctx, exception);
    return info;
}

nlohmann::json envelopeFor(const HostResult& result) {
    if (result.ok) return nlohmann::json{{"ok", true}, {"value", result.value}};
    nlohmann::json error{{"code", result.code}, {"service_code", result.code},
                         {"message", result.message}};
    if (result.data.is_object() && !result.data.empty()) error["data"] = result.data;
    return nlohmann::json{{"ok", false}, {"error", std::move(error)}};
}

JSValue envelopeValue(JSContext* ctx, nlohmann::json envelope) {
    const std::string text = envelope.dump();
    return JS_NewStringLen(ctx, text.data(), text.size());
}

JSValue hostBridge(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* state = static_cast<EvalState*>(JS_GetContextOpaque(ctx));
    if (state == nullptr || state->limits == nullptr || state->host == nullptr) {
        return envelopeValue(ctx, envelopeFor(HostResult::failure(
                                       "runtime-unavailable", "host bridge is not configured")));
    }
    if (state->calls >= state->limits->maxCalls) {
        return envelopeValue(ctx, envelopeFor(HostResult::failure(
                                       "call-limit", "host call limit reached",
                                       nlohmann::json{{"max_calls", state->limits->maxCalls}})));
    }
    ++state->calls;
    if (argc < 2) {
        return envelopeValue(ctx, envelopeFor(HostResult::failure(
                                       "invalid-host-call", "__voyabon_host(method, params)")));
    }
    const char* methodText = JS_ToCString(ctx, argv[0]);
    if (methodText == nullptr) return JS_EXCEPTION;
    const std::string method = methodText;
    JS_FreeCString(ctx, methodText);

    const char* paramsText = JS_ToCString(ctx, argv[1]);
    if (paramsText == nullptr) return JS_EXCEPTION;
    const std::size_t paramsSize = std::char_traits<char>::length(paramsText);
    if (paramsSize > kHardMaxHostResultBytes) {
        JS_FreeCString(ctx, paramsText);
        return envelopeValue(ctx, envelopeFor(HostResult::failure(
                                       "params-limit", "host call parameters are too large")));
    }
    nlohmann::json params = nlohmann::json::parse(paramsText, nullptr, false);
    JS_FreeCString(ctx, paramsText);
    if (params.is_discarded() || !params.is_object()) {
        return envelopeValue(ctx, envelopeFor(HostResult::failure(
                                       "invalid-host-call",
                                       "host call parameters must be a JSON object")));
    }

    HostResult result;
    try {
        result = (*state->host)(HostCall{method, std::move(params)});
    } catch (const std::exception& error) {
        result = HostResult::failure("host-error", error.what());
    } catch (...) {
        result = HostResult::failure("host-error", "host call threw an unknown error");
    }
    nlohmann::json envelope = envelopeFor(result);
    const std::size_t serialized = envelope.dump().size();
    if (serialized > kHardMaxHostResultBytes) {
        envelope = envelopeFor(HostResult::failure(
            "host-result-limit", "host result is too large",
            nlohmann::json{{"bytes", serialized}, {"max_bytes", kHardMaxHostResultBytes}}));
    }
    return envelopeValue(ctx, std::move(envelope));
}

nlohmann::json valueToJson(JSContext* ctx, JSValueConst value, bool& serializable,
                           std::size_t& bytes) {
    serializable = true;
    JSValue serialized = JS_JSONStringify(ctx, value, JS_UNDEFINED, JS_UNDEFINED);
    if (JS_IsException(serialized)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        serializable = false;
        return nullptr;
    }
    if (JS_IsUndefined(serialized)) {
        JS_FreeValue(ctx, serialized);
        bytes = 4;  // "null"
        return nullptr;
    }
    const char* text = JS_ToCString(ctx, serialized);
    if (text == nullptr) {
        JS_FreeValue(ctx, serialized);
        serializable = false;
        return nullptr;
    }
    const std::size_t size = std::char_traits<char>::length(text);
    nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, serialized);
    if (parsed.is_discarded()) {
        serializable = false;
        return nullptr;
    }
    bytes = size;
    return parsed;
}

ExecutionResult failure(std::string code, std::string message,
                        std::size_t calls = 0) {
    ExecutionResult result;
    result.ok = false;
    result.code = std::move(code);
    result.message = std::move(message);
    result.hostCalls = calls;
    return result;
}

}  // namespace

std::unique_ptr<CodeRuntime> makeQuickJsRuntime() {
    class QuickJsRuntime final : public CodeRuntime {
    public:
        ExecutionResult run(const std::string& sdkSource, const std::string& script,
                            HostHandler host, const RuntimeLimits& limits) override {
            if (script.size() > kMaxScriptBytes) {
                return failure("script-too-large", "script exceeds the 64 KiB limit");
            }
            if (host == nullptr) return failure("runtime-unavailable", "host handler is required");

            JSRuntime* runtime = JS_NewRuntime();
            if (runtime == nullptr) return failure("runtime-unavailable", "cannot create runtime");
            struct RuntimeGuard {
                JSRuntime* runtime;
                ~RuntimeGuard() { JS_FreeRuntime(runtime); }
            } runtimeGuard{runtime};

            const std::size_t memory =
                std::max(limits.maxMemoryBytes, kMinMemoryBytes);
            const std::size_t stack = std::max(limits.maxStackBytes, kMinStackBytes);
            JS_SetMemoryLimit(runtime, memory);
            JS_SetMaxStackSize(runtime, stack);
            JS_SetCanBlock(runtime, false);

            JSContext* ctx = JS_NewContext(runtime);
            if (ctx == nullptr) return failure("memory", "cannot create context within limit");
            struct ContextGuard {
                JSContext* ctx;
                ~ContextGuard() { JS_FreeContext(ctx); }
            } contextGuard{ctx};

            EvalState state;
            state.limits = &limits;
            state.host = &host;
            state.deadline =
                std::chrono::steady_clock::now() + std::chrono::milliseconds(limits.timeoutMs);
            JS_SetContextOpaque(ctx, &state);
            JS_SetInterruptHandler(runtime, interruptHandler, &state);

            JSValue global = JS_GetGlobalObject(ctx);
            JS_SetPropertyStr(ctx, global, "__voyabon_host",
                              JS_NewCFunction(ctx, hostBridge, "__voyabon_host", 2));
            JS_FreeValue(ctx, global);

            const auto evaluate = [&](const std::string& source) {
                return JS_Eval(ctx, source.data(), source.size(), "<voyabon-code>",
                               JS_EVAL_TYPE_GLOBAL);
            };

            JSValue prelude = evaluate(sdkSource);
            const bool preludeOk = !JS_IsException(prelude);
            if (!preludeOk) {
                const ExceptionInfo info = exceptionInfo(ctx);
                JS_FreeValue(ctx, prelude);
                ExecutionResult result =
                    failure("sdk-error", "generated SDK failed to load: " + info.message,
                            state.calls);
                return result;
            }
            JS_FreeValue(ctx, prelude);

            std::string wrapped;
            wrapped.reserve(script.size() + 48);
            wrapped += "(function () {\n\"use strict\";\n";
            wrapped += script;
            wrapped += "\n})()";
            JSValue value = evaluate(wrapped);

            if (JS_IsException(value)) {
                const ExceptionInfo info = exceptionInfo(ctx);
                JS_FreeValue(ctx, value);
                std::string code =
                    state.timedOut ? "timeout"
                                   : state.steppedOut ? "step-limit" : info.code;
                if (code.empty()) {
                    code = info.message.find("out of memory") != std::string::npos ? "memory"
                                                                                  : "script-error";
                }
                ExecutionResult result = failure(code, info.message, state.calls);
                result.data = info.data;
                if (!info.serviceCode.empty() && !result.data.contains("service_code")) {
                    result.data["service_code"] = info.serviceCode;
                }
                if (code == "timeout") {
                    result.data["timeout_ms"] = limits.timeoutMs;
                }
                return result;
            }

            bool serializable = true;
            std::size_t bytes = 0;
            nlohmann::json output = valueToJson(ctx, value, serializable, bytes);
            JS_FreeValue(ctx, value);
            if (!serializable) {
                return failure("result-not-json", "script result is not JSON-serializable",
                               state.calls);
            }
            if (bytes > limits.maxOutputBytes) {
                ExecutionResult result = failure("output-limit", "script result is too large",
                                                 state.calls);
                result.data = nlohmann::json{{"bytes", bytes},
                                             {"max_bytes", limits.maxOutputBytes}};
                result.outputBytes = bytes;
                return result;
            }

            ExecutionResult result;
            result.ok = true;
            result.value = std::move(output);
            result.hostCalls = state.calls;
            result.outputBytes = bytes;
            return result;
        }
    };
    return std::make_unique<QuickJsRuntime>();
}

}  // namespace voyabon::code
