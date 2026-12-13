// Shared fixtures for voyabon-service tests.
#pragma once

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "voyabon/service.hpp"

namespace voyabon::service::test {

namespace fs = std::filesystem;

inline std::atomic<int> fixtureCounter{0};

inline void writeFile(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

inline void writeTinyPng(const fs::path& path) {
    static const unsigned char bytes[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00,
        0x00, 0x1f, 0x15, 0xc4, 0x89, 0x00, 0x00, 0x00, 0x0a, 0x49, 0x44, 0x41, 0x54, 0x78,
        0x9c, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01, 0x0d, 0x0a, 0x2d, 0xb4, 0x00,
        0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
}

inline nlohmann::json minimalCard(const std::string& id, const std::string& name) {
    return nlohmann::json{{"id", id}, {"name", name}, {"cost", 1},
                          {"effects", nlohmann::json::array()}};
}

struct TempProject {
    fs::path root;

    explicit TempProject(const std::string& tag) {
        root = fs::temp_directory_path() /
               ("vbsvc-" + std::to_string(fixtureCounter.fetch_add(1)) + "-" + tag);
        fs::create_directories(root / "cards");
        fs::create_directories(root / "decks");
        writeFile(root / "project.json", R"({ "name": "ServiceTest", "version": "0.1.0" })");
        writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 32 })");
        writeFile(root / "cards" / "spark.json",
                  R"({ "id": "spark", "name": "Spark", "cost": 1,
                       "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
        writeFile(root / "cards" / "mend.json",
                  R"({ "id": "mend", "name": "Mend", "cost": 2,
                       "effects": [ { "type": "heal", "payload": { "amount": 3 } } ] })");
        writeFile(root / "decks" / "aggro.json",
                  R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
        writeFile(root / "decks" / "control.json",
                  R"({ "id": "control", "cards": [ { "card": "mend", "quantity": 4 } ] })");
        writeFile(root / "duel.json",
                  R"({ "hp": 20, "starting_hand": 2, "draw_per_turn": 1,
                       "deck_ids": ["aggro", "control"] })");

        // Windows temp paths may use an 8.3 short name (RUNNER~1) while the
        // service canonicalizes to the long form. Use the canonical path so
        // path comparisons and project-id derivation match the service.
        std::error_code canonicalError;
        const fs::path canonical = fs::weakly_canonical(root, canonicalError);
        if (!canonicalError) root = canonical;
    }

    ~TempProject() {
        std::error_code error;
        fs::remove_all(root, error);
    }
};

struct TestService {
    TempProject project;
    ServiceOptions options;
    std::unique_ptr<Server> server;

    explicit TestService(const std::string& tag) : project(tag) {
        options.projectPath = project.root;
        options.socketPath = project.root / "svc.sock";
        options.stateDir = project.root / "state";
        options.auditPath = project.root / ".voyabon" / "audit.jsonl";
        options.maxSimulationMatches = 8;
    }

    ~TestService() {
        if (server) server->stop();
    }

    std::expected<void, ServiceError> start() {
        server = std::make_unique<Server>(options);
        return server->start();
    }

    Token createToken(const std::string& name, std::vector<Scope> scopes,
                      ApprovalMode approval = ApprovalMode::Auto,
                      const std::string& role = "") {
        auto store = TokenStore::load(project.root, options.stateDir);
        EXPECT_TRUE(store.has_value());
        auto token = store->create(name, std::move(scopes), approval, role);
        EXPECT_TRUE(token.has_value());
        return *token;
    }

    ClientOptions clientOptions() const {
        ClientOptions clientOptions;
        clientOptions.socketPath = options.socketPath;
        clientOptions.host = options.listenHost;
        clientOptions.port = options.listenPort;
        return clientOptions;
    }

    std::vector<Scope> allScopes() const {
        return {Scope::Read, Scope::Write, Scope::Simulate, Scope::Admin};
    }
};

}  // namespace voyabon::service::test
