// voyabon-service-client - client-safe service method metadata.
//
// Method names, required scopes, descriptions, and handshake flags live in
// manifest.cpp without any server/vault/code-mode dependency, so the manifest
// (and `voyabon service manifest`) can be produced by the lightweight service
// client library. dispatch.cpp pairs this metadata with handlers by name and
// fails fast if the two tables drift.
#pragma once

#include <string>
#include <vector>

#include "voyabon/service.hpp"

namespace voyabon::service::detail {

struct MethodMetadata {
    std::string name;
    std::vector<Scope> scopes;
    std::string description;
    bool handshake = false;
};

const std::vector<MethodMetadata>& methodMetadata();

}  // namespace voyabon::service::detail
