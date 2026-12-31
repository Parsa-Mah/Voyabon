// voyabon-runtime - Phase 8b M8b.0 headless runtime tests.
//
// Covers fixed-point trig/overflow, the entity/component world, transform
// hierarchy resolution, scene/prefab format 1 canonical JSON/validation/prefab
// expansion, deterministic input actions, fixed-step/checksum/accumulator
// behavior, read-only snapshots and the render2d bridge (NullDevice hashes),
// plus a deterministic malformed-document mutation loop.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/hash.hpp"
#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/render2d/gpu_device.hpp"
#include "voyabon/render2d/null_device.hpp"
#include "voyabon/render2d/renderer.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/runtime/entity.hpp"
#include "voyabon/runtime/fixed_math.hpp"
#include "voyabon/runtime/input.hpp"
#include "voyabon/runtime/render2d_bridge.hpp"
#include "voyabon/runtime/runtime.hpp"
#include "voyabon/runtime/scene_document.hpp"
#include "voyabon/runtime/snapshot.hpp"
#include "voyabon/runtime/transform.hpp"

namespace {

namespace rt = voyabon::runtime;
namespace r2d = voyabon::render2d;
using nlohmann::json;
using voyabon::core::ErrorRecord;
using voyabon::core::Fixed;

Fixed fx(const char* text) {
    auto value = Fixed::fromDecimal(text);
    EXPECT_TRUE(value.has_value()) << "fromDecimal(" << text << ")";
    return value.has_value() ? *value : Fixed();
}

Fixed fint(std::int32_t whole) {
    auto value = Fixed::fromInt(whole);
    EXPECT_TRUE(value.has_value());
    return value.has_value() ? *value : Fixed();
}

rt::InputControl keyboard(std::uint16_t code) {
    return rt::InputControl{rt::InputDevice::Keyboard, 0, code};
}

rt::InputControl gamepadButton(std::uint16_t code, std::uint16_t index = 0) {
    return rt::InputControl{rt::InputDevice::GamepadButton, index, code};
}

rt::InputControl gamepadAxis(std::uint16_t code) {
    return rt::InputControl{rt::InputDevice::GamepadAxis, 0, code};
}

rt::InputControl mouseAxis(std::uint16_t code) {
    return rt::InputControl{rt::InputDevice::MouseAxis, 0, code};
}

bool hasCode(const rt::ValidationErrors& errors, const std::string& code) {
    for (const auto& error : errors) {
        if (error.code == code) return true;
    }
    return false;
}

std::vector<std::string> codes(const rt::ValidationErrors& errors) {
    std::vector<std::string> out;
    for (const auto& error : errors)
        out.push_back(error.code);
    return out;
}

rt::PrefabDocument makeCratePrefab() {
    const char* text = R"({
      "format_version": 1,
      "id": "crate",
      "name": "Crate Prefab",
      "entities": [
        {
          "id": "root",
          "name": "Crate Root",
          "components": {
            "transform": {
              "position": {"x": "0.0000", "y": "0.0000"},
              "rotation": "0.0000",
              "scale": {"x": "1.0000", "y": "1.0000"}
            },
            "quad": {
              "size": {"x": "16.0000", "y": "16.0000"},
              "color": "#ffffff",
              "material": "unlit",
              "blend": "alpha",
              "layer": 0,
              "order": 0,
              "y_sort": false
            }
          }
        },
        {
          "id": "body",
          "parent": "root",
          "components": {
            "transform": {
              "position": {"x": "4.0000", "y": "0.0000"}
            },
            "quad": {
              "size": {"x": "8.0000", "y": "8.0000"},
              "color": "#ff000080",
              "layer": 1,
              "order": -1,
              "material": "lit",
              "blend": "additive",
              "y_sort": true
            }
          }
        }
      ]
    })";
    auto prefab = rt::PrefabDocument::fromJSON(json::parse(text));
    EXPECT_TRUE(prefab.has_value()) << (prefab ? "" : prefab.error()[0].message);
    return prefab.has_value() ? *prefab : rt::PrefabDocument{};
}

rt::PrefabLookup crateLookup(const rt::PrefabDocument* prefab) {
    return [prefab](const std::string& id) -> const rt::PrefabDocument* {
        return prefab != nullptr && prefab->id == id ? prefab : nullptr;
    };
}

// ---------------------------------------------------------------------------
// Fixed-point trig and checked arithmetic
// ---------------------------------------------------------------------------

TEST(RuntimeFixedMath, NormalizeTurnsWrapsToUnitInterval) {
    EXPECT_EQ(rt::normalizeTurns(fx("0")).backing(), 0);
    EXPECT_EQ(rt::normalizeTurns(fx("0.25")).backing(), 16384);
    EXPECT_EQ(rt::normalizeTurns(fx("-0.25")).backing(), 49152);
    EXPECT_EQ(rt::normalizeTurns(fx("1.25")).backing(), 16384);
    EXPECT_EQ(rt::normalizeTurns(fx("-1.5")).backing(), 32768);
}

TEST(RuntimeFixedMath, SinCosExactQuarterAndPeriodValues) {
    EXPECT_EQ(rt::sinTurns(fx("0")).backing(), 0);
    EXPECT_EQ(rt::sinTurns(fx("0.25")).backing(), rt::kFixedOne);
    EXPECT_EQ(rt::sinTurns(fx("0.5")).backing(), 0);
    EXPECT_EQ(rt::sinTurns(fx("0.75")).backing(), -rt::kFixedOne);
    EXPECT_EQ(rt::sinTurns(fx("1")).backing(), rt::sinTurns(fx("0")).backing());

    EXPECT_EQ(rt::cosTurns(fx("0")).backing(), rt::kFixedOne);
    EXPECT_EQ(rt::cosTurns(fx("0.25")).backing(), 0);
    EXPECT_EQ(rt::cosTurns(fx("0.5")).backing(), -rt::kFixedOne);
    EXPECT_EQ(rt::cosTurns(fx("0.75")).backing(), 0);
    EXPECT_EQ(rt::cosTurns(fx("1")).backing(), rt::kFixedOne);
}

TEST(RuntimeFixedMath, SinCosUnitAnglesAndSymmetry) {
    // 45 degrees: 0.7071 * 65536 = 46341; 30 degrees: 0.5 * 65536 = 32768.
    EXPECT_NEAR(rt::sinTurns(fx("0.125")).backing(), 46341, 1);
    // 1/12 and 1/6 turns are not exact 4-digit decimals; use exact Q16.16 backing.
    EXPECT_NEAR(rt::sinTurns(Fixed::fromBacking(5461).value()).backing(), 32766, 2);
    EXPECT_NEAR(rt::sinTurns(Fixed::fromBacking(10923).value()).backing(), 56757, 2);
    EXPECT_EQ(rt::sinTurns(fx("-0.125")).backing(), -rt::sinTurns(fx("0.125")).backing());
    EXPECT_EQ(rt::cosTurns(fx("-0.125")).backing(), rt::cosTurns(fx("0.125")).backing());
    for (const char* angle : {"0", "0.1", "0.125", "0.3", "0.5", "0.75", "0.9"}) {
        const auto shifted = rt::fixedAdd(fx(angle), fx("0.5")).value();
        EXPECT_EQ(rt::sinTurns(shifted).backing(), -rt::sinTurns(fx(angle)).backing());
    }
}

TEST(RuntimeFixedMath, CheckedArithmeticReturnsRuntimeOverflow) {
    const Fixed maximum = Fixed::fromBacking(Fixed::kMaxBacking).value();
    auto sum = rt::fixedAdd(maximum, maximum);
    ASSERT_FALSE(sum.has_value());
    EXPECT_EQ(sum.error().code, "runtime-overflow");

    auto product = rt::fixedMul(maximum, fint(2));
    ASSERT_FALSE(product.has_value());
    EXPECT_EQ(product.error().code, "runtime-overflow");

    auto division = rt::fixedDiv(fint(1), Fixed());
    ASSERT_FALSE(division.has_value());
    EXPECT_EQ(division.error().code, "runtime-overflow");

    rt::Mat2x3Fixed parent = rt::Mat2x3Fixed::identity();
    parent.a = fx("1024");
    rt::Mat2x3Fixed local = rt::Mat2x3Fixed::identity();
    local.a = fx("1024");
    auto composed = rt::composeMat2x3(parent, local);
    ASSERT_FALSE(composed.has_value());
    EXPECT_EQ(composed.error().code, "runtime-overflow");
}

// ---------------------------------------------------------------------------
// World, stable IDs, typed components, hierarchy
// ---------------------------------------------------------------------------

TEST(RuntimeWorld, EntityIdsAreMonotonicNeverRecycledAndDespawnCleansHierarchy) {
    rt::World world;
    auto a = world.spawn();
    auto b = world.spawn();
    auto c = world.spawn();
    ASSERT_TRUE(a && b && c);
    EXPECT_EQ(*a, 1u);
    EXPECT_EQ(*b, 2u);
    EXPECT_EQ(*c, 3u);

    ASSERT_TRUE(world.setParent(*c, *b).has_value());
    EXPECT_TRUE(world.despawn(*b));
    EXPECT_FALSE(world.despawn(*b));
    EXPECT_EQ(world.parent(*c), rt::kInvalidEntityId);
    EXPECT_TRUE(world.children(*b).empty());

    auto d = world.spawn();
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(*d, 4u);  // 2 is never recycled
    EXPECT_EQ(world.entitiesSorted(), (std::vector<rt::EntityId>{1, 3, 4}));
    EXPECT_FALSE(world.alive(2));
    EXPECT_EQ(world.entityCount(), 3u);
}

TEST(RuntimeWorld, ComponentQueriesAreSortedByEntityId) {
    rt::World world;
    const auto e1 = world.spawn().value();
    const auto e2 = world.spawn().value();
    const auto e3 = world.spawn().value();
    rt::Quad2D quad;
    quad.size = {fx("4"), fx("4")};
    ASSERT_TRUE(world.setQuad(e3, quad).has_value());
    quad.size = {fx("8"), fx("8")};
    ASSERT_TRUE(world.setQuad(e1, quad).has_value());
    ASSERT_TRUE(world.setQuad(e2, quad).has_value());
    EXPECT_EQ(world.entitiesWithQuad(), (std::vector<rt::EntityId>{e1, e2, e3}));
    EXPECT_EQ(world.entitiesWithTransform(), (std::vector<rt::EntityId>{}));

    rt::Transform2D transform;
    transform.rotation = fx("-0.25");
    ASSERT_TRUE(world.setTransform(e2, transform).has_value());
    const auto* stored = world.findTransform(e2);
    ASSERT_NE(stored, nullptr);
    EXPECT_EQ(stored->rotation.backing(), 49152);  // normalized to 0.75 turns
    EXPECT_TRUE(world.removeTransform(e2));
    EXPECT_EQ(world.entitiesWithTransform(), (std::vector<rt::EntityId>{}));

    EXPECT_TRUE(world.removeQuad(e2));
    EXPECT_EQ(world.entitiesWithQuad(), (std::vector<rt::EntityId>{e1, e3}));

    quad.size = {Fixed(), fx("4")};
    auto invalidSize = world.setQuad(e1, quad);
    ASSERT_FALSE(invalidSize.has_value());
    EXPECT_EQ(invalidSize.error().code, "out-of-range");
    auto missing = world.setQuad(999, quad);
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "unknown-entity");
}

TEST(RuntimeWorld, SpawnBoundsEntityKeysAndParentValidation) {
    rt::World world;
    const auto root = world.spawn().value();
    const auto first = world.spawn().value();
    const auto second = world.spawn().value();
    ASSERT_TRUE(world.setParent(first, root).has_value());
    ASSERT_TRUE(world.setParent(second, root).has_value());
    EXPECT_EQ(world.children(root), (std::vector<rt::EntityId>{first, second}));

    auto self = world.setParent(root, root);
    ASSERT_FALSE(self.has_value());
    EXPECT_EQ(self.error().code, "parent-cycle");

    const auto third = world.spawn().value();
    ASSERT_TRUE(world.setParent(third, first).has_value());
    auto cycle = world.setParent(root, third);
    ASSERT_FALSE(cycle.has_value());
    EXPECT_EQ(cycle.error().code, "parent-cycle");

    auto missingParent = world.setParent(third, 999);
    ASSERT_FALSE(missingParent.has_value());
    EXPECT_EQ(missingParent.error().code, "unknown-parent");

    EXPECT_TRUE(world.setEntityKey(root, "root/key-a").has_value());
    EXPECT_EQ(world.entityKey(root), "root/key-a");
    EXPECT_EQ(world.setEntityKey(root, "bad\nkey").error().code, "invalid-value");
    EXPECT_EQ(world.setEntityKey(root, std::string(rt::kMaxEntityKeyBytes + 1, 'x')).error().code,
              "out-of-range");

    // Depth bound: 65 nodes (64 edges) are allowed; one more edge is rejected.
    rt::World chain;
    const auto top = chain.spawn().value();
    rt::EntityId previous = top;
    for (int i = 0; i < 64; ++i) {
        const auto child = chain.spawn().value();
        ASSERT_TRUE(chain.setParent(child, previous).has_value()) << "depth " << i + 1;
        previous = child;
    }
    const auto tooDeep = chain.spawn().value();
    auto depthError = chain.setParent(tooDeep, previous);
    ASSERT_FALSE(depthError.has_value());
    EXPECT_EQ(depthError.error().code, "out-of-range");

    rt::World capped;
    for (std::size_t i = 0; i < rt::kMaxEntities; ++i) {
        ASSERT_TRUE(capped.spawn().has_value()) << "entity " << i;
    }
    auto overflow = capped.spawn();
    ASSERT_FALSE(overflow.has_value());
    EXPECT_EQ(overflow.error().code, "out-of-range");
}

TEST(RuntimeTransform, HierarchyCompositionGoldenValues) {
    rt::World world;
    const auto parent = world.spawn().value();
    const auto child = world.spawn().value();
    rt::Transform2D parentTransform;
    parentTransform.position = {fint(10), Fixed()};
    parentTransform.rotation = fx("0.25");  // 90 degrees
    parentTransform.scale = {fint(2), fint(2)};
    rt::Transform2D childTransform;
    childTransform.position = {fint(1), Fixed()};
    ASSERT_TRUE(world.setTransform(parent, parentTransform).has_value());
    ASSERT_TRUE(world.setTransform(child, childTransform).has_value());
    ASSERT_TRUE(world.setParent(child, parent).has_value());

    auto resolved = rt::resolveWorldTransforms(world);
    ASSERT_TRUE(resolved.has_value());
    const auto& worldChild = (*resolved)[child];
    // Child local (1,0) scaled by 2 and rotated 90 degrees -> (0,2) + (10,0).
    EXPECT_EQ(worldChild.a.backing(), 0);
    EXPECT_EQ(worldChild.b.backing(), -2 * rt::kFixedOne);
    EXPECT_EQ(worldChild.tx.backing(), 10 * rt::kFixedOne);
    EXPECT_EQ(worldChild.c.backing(), 2 * rt::kFixedOne);
    EXPECT_EQ(worldChild.d.backing(), 0);
    EXPECT_EQ(worldChild.ty.backing(), 2 * rt::kFixedOne);
}

TEST(RuntimeTransform, NegativeScaleAndCacheInvalidation) {
    rt::SceneRuntime runtime(7);
    const auto parent = runtime.spawnEntity("parent").value();
    const auto child = runtime.spawnEntity("child").value();
    rt::Transform2D parentTransform;
    parentTransform.position = {fint(10), Fixed()};
    parentTransform.scale = {fint(-2), fint(3)};
    rt::Transform2D childTransform;
    childTransform.position = {fint(1), fint(1)};
    ASSERT_TRUE(runtime.setTransform(parent, parentTransform).has_value());
    ASSERT_TRUE(runtime.setTransform(child, childTransform).has_value());
    ASSERT_TRUE(runtime.setParent(child, parent).has_value());

    auto world = runtime.worldTransform(child);
    ASSERT_TRUE(world.has_value());
    EXPECT_EQ(world->a.backing(), -2 * rt::kFixedOne);
    EXPECT_EQ(world->d.backing(), 3 * rt::kFixedOne);
    EXPECT_EQ(world->tx.backing(), 8 * rt::kFixedOne);  // 10 + (-2)*1
    EXPECT_EQ(world->ty.backing(), 3 * rt::kFixedOne);  // 0 + 3*1

    parentTransform.position = {fint(20), Fixed()};
    ASSERT_TRUE(runtime.setTransform(parent, parentTransform).has_value());
    auto moved = runtime.worldTransform(child);
    ASSERT_TRUE(moved.has_value());
    EXPECT_EQ(moved->tx.backing(), 18 * rt::kFixedOne);

    EXPECT_TRUE(runtime.removeTransform(parent));
    auto reset = runtime.worldTransform(child);
    ASSERT_TRUE(reset.has_value());
    EXPECT_EQ(reset->tx.backing(), 1 * rt::kFixedOne);
    EXPECT_EQ(reset->ty.backing(), 1 * rt::kFixedOne);
}

TEST(RuntimeTransform, ResolveOverflowIsStructuredError) {
    rt::SceneRuntime runtime(9);
    rt::ActionMap map;
    rt::ActionDefinition jump;
    jump.name = "jump";
    jump.kind = rt::ActionKind::Digital;
    rt::ActionBinding binding;
    binding.control = keyboard(32);
    jump.bindings = {binding};
    ASSERT_TRUE(map.addAction(jump).has_value());
    ASSERT_TRUE(runtime.setActionMap(map).has_value());
    const auto parent = runtime.spawnEntity("parent").value();
    const auto child = runtime.spawnEntity("child").value();
    rt::Transform2D big;
    big.position = {fx("1024"), Fixed()};
    big.scale = {fx("1024"), fx("1024")};
    rt::Transform2D local;
    local.position = {fx("1024"), Fixed()};
    ASSERT_TRUE(runtime.setTransform(parent, big).has_value());
    ASSERT_TRUE(runtime.setTransform(child, local).has_value());
    ASSERT_TRUE(runtime.setParent(child, parent).has_value());

    auto overflow = runtime.worldTransform(child);
    ASSERT_FALSE(overflow.has_value());
    EXPECT_EQ(overflow.error().code, "runtime-overflow");
    rt::InputFrame frame;
    ASSERT_TRUE(frame.setButton(keyboard(32), true).has_value());
    const std::uint64_t checksumBefore = runtime.stateChecksum();
    auto step = runtime.step(frame);
    ASSERT_FALSE(step.has_value());
    EXPECT_EQ(step.error().code, "runtime-overflow");
    // A failed tick is atomic: tick count, action state, and checksum are unchanged.
    EXPECT_EQ(runtime.tickCount(), 0u);
    EXPECT_EQ(runtime.stateChecksum(), checksumBefore);
    EXPECT_EQ(runtime.actionState().value("jump").backing(), 0);
    EXPECT_FALSE(runtime.actionState().held("jump"));
}

// ---------------------------------------------------------------------------
// Scene/prefab format 1
// ---------------------------------------------------------------------------

TEST(RuntimeScene, CanonicalRoundTripGoldenAndDefaultsOmitted) {
    // Input is intentionally unsorted and includes explicit defaults; canonical
    // output sorts arrays, normalizes rotation, and omits defaults.
    const char* input = R"({
      "format_version": 1,
      "id": "main",
      "name": "Main Scene",
      "entities": [
        {
          "id": "root",
          "name": "Root",
          "components": {
            "transform": {
              "position": {"x": "1.5", "y": "-2"},
              "rotation": "1.25",
              "scale": {"x": "1", "y": "1"}
            },
            "quad": {
              "size": {"x": "16", "y": "8"},
              "color": "#336699",
              "material": "masked",
              "blend": "additive",
              "layer": 2,
              "order": -1,
              "y_sort": true
            }
          }
        },
        {
          "id": "plain",
          "name": "plain",
          "components": {
            "quad": {
              "size": {"x": "4", "y": "4"},
              "color": "#fff",
              "material": "unlit",
              "blend": "alpha",
              "layer": 0,
              "order": 0,
              "y_sort": false
            }
          }
        }
      ],
      "prefab_instances": [
        {
          "id": "crate_1",
          "prefab": "crate",
          "parent": "root",
          "overrides": [
            {"entity": "root", "path": "/quad/color", "value": "#00ff00ff"},
            {"entity": "body", "path": "/transform/position/x", "value": "24"}
          ]
        }
      ]
    })";
    // Invalid color "#fff" must fail; test a valid version with defaults explicitly set.
    auto invalid = rt::SceneDocument::fromJSON(json::parse(input));
    ASSERT_FALSE(invalid.has_value());
    EXPECT_TRUE(hasCode(invalid.error(), "invalid-value"));

    json normalizedInput = json::parse(input);
    normalizedInput["entities"][1]["components"]["quad"]["color"] = "#ffffff";
    auto parsed = rt::SceneDocument::fromJSON(normalizedInput);
    ASSERT_TRUE(parsed.has_value()) << parsed.error()[0].toJSON().dump();

    const char* expectedText = R"({
  "entities": [
    {
      "components": {
        "quad": {
          "size": {
            "x": "4.0000",
            "y": "4.0000"
          }
        }
      },
      "id": "plain"
    },
    {
      "components": {
        "quad": {
          "blend": "additive",
          "color": "#336699",
          "layer": 2,
          "material": "masked",
          "order": -1,
          "size": {
            "x": "16.0000",
            "y": "8.0000"
          },
          "y_sort": true
        },
        "transform": {
          "position": {
            "x": "1.5000",
            "y": "-2.0000"
          },
          "rotation": "0.2500",
          "scale": {
            "x": "1.0000",
            "y": "1.0000"
          }
        }
      },
      "id": "root",
      "name": "Root"
    }
  ],
  "format_version": 1,
  "id": "main",
  "name": "Main Scene",
  "prefab_instances": [
    {
      "id": "crate_1",
      "overrides": [
        {
          "entity": "body",
          "path": "/transform/position/x",
          "value": "24.0000"
        },
        {
          "entity": "root",
          "path": "/quad/color",
          "value": "#00ff00"
        }
      ],
      "parent": "root",
      "prefab": "crate"
    }
  ]
}
)";
    const std::string expected = json::parse(expectedText).dump(2) + "\n";
    EXPECT_EQ(parsed->dump(), expected);
    // Canonical load -> dump -> parse -> dump is byte-identical.
    auto reparsed = rt::SceneDocument::fromJSON(json::parse(parsed->dump()));
    ASSERT_TRUE(reparsed.has_value());
    EXPECT_EQ(reparsed->dump(), parsed->dump());
    // Empty prefab_instances is omitted canonically.
    json emptyInstances = normalizedInput;
    emptyInstances["prefab_instances"] = json::array();
    auto emptyParsed = rt::SceneDocument::fromJSON(emptyInstances);
    ASSERT_TRUE(emptyParsed.has_value());
    EXPECT_FALSE(emptyParsed->toJSON().contains("prefab_instances"));
}

TEST(RuntimeScene, CanonicalDecimalsRoundTripWithoutDriftAndEmptyNameCanonicalizes) {
    const char* inputText = R"({
      "format_version": 1,
      "id": "main",
      "name": "Main",
      "entities": [
        {
          "id": "root",
          "name": "",
          "components": {
            "transform": {
              "position": {"x": "0.2", "y": "-0.2556"},
              "rotation": "-0.8",
              "scale": {"x": "0.0056", "y": "-0.2"}
            },
            "quad": {
              "size": {"x": "0.2", "y": "0.2556"},
              "color": "#FFFFFF",
              "material": "unlit",
              "blend": "alpha",
              "layer": 0,
              "order": 0,
              "y_sort": false
            }
          }
        }
      ],
      "prefab_instances": [
        {
          "id": "c1",
          "prefab": "crate",
          "overrides": [
            {"entity": "root", "path": "/transform/position/x", "value": "0.2"},
            {"entity": "root", "path": "/quad/color", "value": "#FFFFFF"}
          ]
        }
      ]
    })";
    auto parsed = rt::SceneDocument::fromJSON(json::parse(inputText));
    ASSERT_TRUE(parsed.has_value()) << parsed.error()[0].message;
    EXPECT_EQ(parsed->entities[0].name, "root");  // empty name canonicalizes as omitted/id

    const char* expectedText = R"({
  "entities": [
    {
      "components": {
        "quad": {
          "size": {
            "x": "0.2000",
            "y": "0.2556"
          }
        },
        "transform": {
          "position": {
            "x": "0.2000",
            "y": "-0.2556"
          },
          "rotation": "0.2000",
          "scale": {
            "x": "0.0056",
            "y": "-0.2000"
          }
        }
      },
      "id": "root"
    }
  ],
  "format_version": 1,
  "id": "main",
  "name": "Main",
  "prefab_instances": [
    {
      "id": "c1",
      "overrides": [
        {
          "entity": "root",
          "path": "/quad/color",
          "value": "#ffffff"
        },
        {
          "entity": "root",
          "path": "/transform/position/x",
          "value": "0.2000"
        }
      ],
      "prefab": "crate"
    }
  ]
}
)";
    const std::string expected = json::parse(expectedText).dump(2) + "\n";
    EXPECT_EQ(parsed->dump(), expected);
    auto reparsed = rt::SceneDocument::fromJSON(json::parse(parsed->dump()));
    ASSERT_TRUE(reparsed.has_value());
    EXPECT_EQ(reparsed->dump(), parsed->dump());
    const auto& transform = *parsed->entities[0].transform;
    const auto& reparsedTransform = *reparsed->entities[0].transform;
    EXPECT_EQ(transform.position.x.backing(), fx("0.2").backing());
    EXPECT_EQ(transform.position.y.backing(), fx("-0.2556").backing());
    EXPECT_EQ(transform.rotation.backing(), fx("0.2").backing());
    EXPECT_EQ(transform.scale.x.backing(), fx("0.0056").backing());
    EXPECT_EQ(transform.scale.y.backing(), fx("-0.2").backing());
    EXPECT_EQ(reparsedTransform.position.x.backing(), transform.position.x.backing());
    EXPECT_EQ(reparsedTransform.position.y.backing(), transform.position.y.backing());
    EXPECT_EQ(reparsedTransform.scale.x.backing(), transform.scale.x.backing());
    EXPECT_EQ(parsed->entities[0].quad->size.x.backing(), fx("0.2").backing());
    EXPECT_EQ(reparsed->entities[0].quad->size.y.backing(), fx("0.2556").backing());
}

TEST(RuntimePrefab, SingleRootValidationAndNestedPrefabRejection) {
    const char* valid = R"({
      "format_version": 1,
      "id": "crate",
      "name": "Crate",
      "entities": [
        {"id": "body", "parent": "root"},
        {"id": "root"}
      ]
    })";
    auto prefab = rt::PrefabDocument::fromJSON(json::parse(valid));
    ASSERT_TRUE(prefab.has_value());
    auto reparsed = rt::PrefabDocument::fromJSON(json::parse(prefab->dump()));
    ASSERT_TRUE(reparsed.has_value());
    EXPECT_EQ(reparsed->dump(), prefab->dump());
    const json reparsedJson = reparsed->toJSON();
    const auto& entities = reparsedJson["entities"];
    EXPECT_EQ(entities[0]["id"], "body");
    EXPECT_EQ(entities[1]["id"], "root");

    json nested = json::parse(valid);
    nested["prefab_instances"] = json::array();
    auto nestedResult = rt::PrefabDocument::fromJSON(nested);
    ASSERT_FALSE(nestedResult.has_value());
    EXPECT_TRUE(hasCode(nestedResult.error(), "unsupported-nested-prefab"));

    json twoRoots = json::parse(valid);
    twoRoots["entities"] = json::array({{{"id", "a"}}, {{"id", "b"}}});
    auto twoRootResult = rt::PrefabDocument::fromJSON(twoRoots);
    ASSERT_FALSE(twoRootResult.has_value());
    EXPECT_TRUE(hasCode(twoRootResult.error(), "invalid-value"));

    json empty = json::parse(valid);
    empty["entities"] = json::array();
    auto emptyResult = rt::PrefabDocument::fromJSON(empty);
    ASSERT_FALSE(emptyResult.has_value());
    EXPECT_TRUE(hasCode(emptyResult.error(), "invalid-value"));

    json cycle = json::parse(valid);
    cycle["entities"] = json::parse(R"([
        {"id": "root"},
        {"id": "a", "parent": "b"},
        {"id": "b", "parent": "a"}
    ])");
    auto cycleResult = rt::PrefabDocument::fromJSON(cycle);
    ASSERT_FALSE(cycleResult.has_value());
    EXPECT_TRUE(hasCode(cycleResult.error(), "parent-cycle"));

    json missingParent = json::parse(valid);
    missingParent["entities"] = json::parse(R"([{"id": "a", "parent": "ghost"}])");
    auto missingResult = rt::PrefabDocument::fromJSON(missingParent);
    ASSERT_FALSE(missingResult.has_value());
    EXPECT_TRUE(hasCode(missingResult.error(), "unknown-parent"));

    // Canonical prefab bytes: entities sorted, name/equal-id and quad defaults omitted,
    // rotation normalized, 2-space indent + trailing newline.
    const char* canonicalInput = R"({
      "format_version": 1,
      "id": "crate",
      "name": "Crate",
      "entities": [
        {
          "id": "root",
          "name": "root",
          "components": {
            "transform": {
              "position": {"x": "0", "y": "0"},
              "rotation": "1.25",
              "scale": {"x": "1", "y": "1"}
            }
          }
        },
        {
          "id": "body",
          "parent": "root",
          "components": {
            "quad": {
              "size": {"x": "8", "y": "8"},
              "color": "#ffffff",
              "material": "unlit",
              "blend": "alpha",
              "layer": 0,
              "order": 0,
              "y_sort": false
            }
          }
        }
      ]
    })";
    auto canonical = rt::PrefabDocument::fromJSON(json::parse(canonicalInput));
    ASSERT_TRUE(canonical.has_value()) << canonical.error()[0].message;
    const char* expectedPrefabText = R"({
  "entities": [
    {
      "components": {
        "quad": {
          "size": {
            "x": "8.0000",
            "y": "8.0000"
          }
        }
      },
      "id": "body",
      "parent": "root"
    },
    {
      "components": {
        "transform": {
          "position": {
            "x": "0.0000",
            "y": "0.0000"
          },
          "rotation": "0.2500",
          "scale": {
            "x": "1.0000",
            "y": "1.0000"
          }
        }
      },
      "id": "root"
    }
  ],
  "format_version": 1,
  "id": "crate",
  "name": "Crate"
}
)";
    EXPECT_EQ(canonical->dump(), json::parse(expectedPrefabText).dump(2) + "\n");

    json badVersion = json::parse(valid);
    badVersion["format_version"] = 2;
    auto badVersionResult = rt::PrefabDocument::fromJSON(badVersion);
    ASSERT_FALSE(badVersionResult.has_value());
    EXPECT_TRUE(hasCode(badVersionResult.error(), "unsupported-format-version"));

    json missingName = json::parse(valid);
    missingName.erase("name");
    auto missingNameResult = rt::PrefabDocument::fromJSON(missingName);
    ASSERT_FALSE(missingNameResult.has_value());
    EXPECT_TRUE(hasCode(missingNameResult.error(), "missing-required-field"));

    json badId = json::parse(valid);
    badId["id"] = "Bad Id";
    auto badIdResult = rt::PrefabDocument::fromJSON(badId);
    ASSERT_FALSE(badIdResult.has_value());
    EXPECT_TRUE(hasCode(badIdResult.error(), "invalid-id"));
}

TEST(RuntimeScene, StructuredValidationErrorsAreDeterministic) {
    const auto expectCode = [](const json& document, const std::string& expectedCode) {
        auto first = rt::SceneDocument::fromJSON(document);
        ASSERT_FALSE(first.has_value()) << "expected " << expectedCode;
        EXPECT_TRUE(hasCode(first.error(), expectedCode))
            << "expected " << expectedCode << " got "
            << ::testing::PrintToString(codes(first.error()));
        for (const auto& error : first.error()) {
            EXPECT_FALSE(error.message.empty());
            EXPECT_TRUE(error.context.is_object());
        }
        auto second = rt::SceneDocument::fromJSON(document);
        ASSERT_FALSE(second.has_value());
        EXPECT_EQ(codes(first.error()), codes(second.error()));
    };

    json base = {
        {"format_version", 1},
        {"id", "main"},
        {"name", "Main"},
        {"entities", json::array()},
    };
    expectCode(json::array(), "invalid-type");
    {
        auto doc = base;
        doc.erase("format_version");
        expectCode(doc, "missing-required-field");
    }
    {
        auto doc = base;
        doc["format_version"] = 2;
        expectCode(doc, "unsupported-format-version");
    }
    {
        auto doc = base;
        doc["format_version"] = "1";
        expectCode(doc, "invalid-type");
    }
    {
        auto doc = base;
        doc.erase("id");
        expectCode(doc, "missing-required-field");
    }
    {
        auto doc = base;
        doc["id"] = "Main";
        expectCode(doc, "invalid-id");
    }
    {
        auto doc = base;
        doc.erase("name");
        expectCode(doc, "missing-required-field");
    }
    {
        auto doc = base;
        doc["name"] = "Main\nScene";
        expectCode(doc, "invalid-value");
    }
    {
        auto doc = base;
        doc["extra"] = true;
        expectCode(doc, "unknown-field");
    }
    {
        auto doc = base;
        doc.erase("entities");
        expectCode(doc, "missing-required-field");
    }
    {
        auto doc = base;
        doc["entities"] = json::object();
        expectCode(doc, "invalid-type");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({json::array()});
        expectCode(doc, "invalid-type");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}, {{"id", "a"}}});
        expectCode(doc, "duplicate-id");
    }
    const auto componentDoc = [&base](const json& components) {
        json doc = base;
        doc["entities"] = json::array({{{"id", "a"}, {"components", components}}});
        return doc;
    };
    expectCode(componentDoc(json::parse(R"({"transform": {"position": {"x": 1.5, "y": "0"}}})")),
               "invalid-type");
    expectCode(componentDoc(json::parse(R"({"transform": {"rotation": "abc"}})")), "invalid-value");
    expectCode(componentDoc(json::parse(R"({"transform": {"position": {"x": "2000", "y": "0"}}})")),
               "out-of-range");
    expectCode(componentDoc(json::parse(R"({"transform": {"bogus": "1"}})")), "unknown-field");
    expectCode(componentDoc(json::parse(R"({"quad": {}})")), "missing-required-field");
    expectCode(componentDoc(json::parse(R"({"quad": {"size": {"x": "0", "y": "4"}}})")),
               "out-of-range");
    expectCode(
        componentDoc(json::parse(R"({"quad": {"size": {"x": "4", "y": "4"}, "color": "#12"}})")),
        "invalid-value");
    expectCode(componentDoc(
                   json::parse(R"({"quad": {"size": {"x": "4", "y": "4"}, "material": "glow"}})")),
               "invalid-value");
    expectCode(
        componentDoc(json::parse(R"({"quad": {"size": {"x": "4", "y": "4"}, "layer": -1}})")),
        "out-of-range");
    expectCode(
        componentDoc(json::parse(R"({"quad": {"size": {"x": "4", "y": "4"}, "y_sort": "yes"}})")),
        "invalid-type");
    {
        auto doc = base;
        doc["entities"] = json::parse(R"([{"id": "a", "parent": "ghost"}])");
        expectCode(doc, "unknown-parent");
    }
    {
        auto doc = base;
        doc["entities"] = json::parse(R"([{"id": "a", "parent": "a"}])");
        expectCode(doc, "parent-cycle");
    }
    {
        auto doc = base;
        doc["entities"] =
            json::parse(R"([{"id": "a", "parent": "b"}, {"id": "b", "parent": "a"}])");
        expectCode(doc, "parent-cycle");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}, {"name", std::string(257, 'n')}}});
        expectCode(doc, "out-of-range");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{{"id", "a"}, {"prefab", "crate"}}});
        expectCode(doc, "duplicate-id");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] =
            json::array({{{"id", "crate_1"}, {"prefab", "crate"}, {"parent", "ghost"}}});
        expectCode(doc, "unknown-parent");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides",
             json::array({
                 {{"entity", "root"}, {"path", "/transform/position/x"}, {"value", "1"}},
                 {{"entity", "root"}, {"path", "/transform/position/x"}, {"value", "2"}},
             })},
        }});
        expectCode(doc, "duplicate-override");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides", json::array({
                              {{"entity", "root"}, {"path", "/parent"}, {"value", "a"}},
                          })},
        }});
        expectCode(doc, "invalid-override-path");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides", json::array({
                              {{"entity", "root"}, {"path", "/quad/layer"}, {"value", "high"}},
                          })},
        }});
        expectCode(doc, "invalid-type");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides", json::array({{{"entity", "root"}, {"path", "/quad/color"}}})},
        }});
        expectCode(doc, "missing-required-field");
    }
    {
        json doc = base;
        json entities = json::array();
        for (int i = 0; i < 4097; ++i) {
            entities.push_back({{"id", "e" + std::to_string(i)}});
        }
        doc["entities"] = entities;
        expectCode(doc, "out-of-range");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides",
             json::array({{{"entity", "root"}, {"path", "/quad/color"}, {"value", "#zzzzzz"}}})},
        }});
        expectCode(doc, "invalid-value");
    }
    {
        auto doc = base;
        doc["format_version"] = std::numeric_limits<std::uint64_t>::max();
        expectCode(doc, "out-of-range");
    }
    {
        auto doc = base;
        doc["name"] = std::string("\xFF", 1);
        expectCode(doc, "invalid-value");
    }
    expectCode(
        componentDoc(json::parse(R"({"transform": {"position": {"x": "1024.0001", "y": "0"}}})")),
        "out-of-range");
    expectCode(
        componentDoc(json::parse(R"({"transform": {"position": {"x": "0", "y": "-1024.0001"}}})")),
        "out-of-range");
    expectCode(componentDoc(json::parse(R"({"quad": {"size": {"x": "1024.0001", "y": "1"}}})")),
               "out-of-range");
    expectCode(componentDoc(json::parse(R"({"quad": {"size": {"x": "4", "y": "0"}}})")),
               "out-of-range");
    expectCode(componentDoc(json::parse(
                   R"({"quad": {"size": {"x": "4", "y": "4"}, "layer": 18446744073709551615}})")),
               "out-of-range");
    expectCode(
        componentDoc(json::parse(R"({"quad": {"size": {"x": "4", "y": "4"}, "layer": 1.5}})")),
        "invalid-type");
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides",
             json::array(
                 {{{"entity", "root"}, {"path", "/transform/scale/x"}, {"value", "2000"}}})},
        }});
        expectCode(doc, "out-of-range");
    }
    {
        auto doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        doc["prefab_instances"] = json::array({{
            {"id", "crate_1"},
            {"prefab", "crate"},
            {"overrides",
             json::array({{{"entity", "root"}, {"path", "/quad/layer"}, {"value", 1.5}}})},
        }});
        expectCode(doc, "invalid-type");
    }
    {
        json doc = base;
        doc["entities"] = json::array();
        json instances = json::array();
        for (int i = 0; i < 1025; ++i) {
            instances.push_back(json{{"id", "c" + std::to_string(i)}, {"prefab", "crate"}});
        }
        doc["prefab_instances"] = instances;
        expectCode(doc, "out-of-range");
    }
    {
        json doc = base;
        doc["entities"] = json::array({{{"id", "a"}}});
        json overrides = json::array();
        for (int i = 0; i < 4097; ++i) {
            overrides.push_back(
                json{{"entity", "root"}, {"path", "/quad/color"}, {"value", "#ffffff"}});
        }
        doc["prefab_instances"] =
            json::array({json{{"id", "c1"}, {"prefab", "crate"}, {"overrides", overrides}}});
        expectCode(doc, "out-of-range");
    }
    {
        // Parse-phase errors short-circuit model-level validation; the batch is still
        // deterministic and contains the type/structure error.
        auto doc = base;
        doc["extra"] = true;
        doc["entities"] = json::array({{{"id", "a"}}, {{"id", "a"}}});
        auto first = rt::SceneDocument::fromJSON(doc);
        auto second = rt::SceneDocument::fromJSON(doc);
        ASSERT_FALSE(first.has_value());
        ASSERT_FALSE(second.has_value());
        EXPECT_EQ(codes(first.error()), (std::vector<std::string>{"unknown-field"}));
        EXPECT_EQ(codes(first.error()), codes(second.error()));
    }
    {
        // Boundary values are accepted exactly.
        json doc = base;
        doc["entities"] = json::array({{
            {"id", "a"},
            {"name", std::string(256, 'n')},
            {"components",
             {{"transform",
               {{"position", {{"x", "1024"}, {"y", "-1024"}}},
                {"rotation", "-0.8"},
                {"scale", {{"x", "1024"}, {"y", "-1024"}}}}},
              {"quad",
               {{"size", {{"x", "1024"}, {"y", "1024"}}},
                {"layer", 4294967295ULL},
                {"order", 2147483647LL}}}}},
        }});
        auto parsed = rt::SceneDocument::fromJSON(doc);
        ASSERT_TRUE(parsed.has_value()) << parsed.error()[0].message;
    }
}

TEST(RuntimeScene, PrefabReferenceValidationAndOverrideTargets) {
    const rt::PrefabDocument crate = makeCratePrefab();
    const rt::PrefabLookup lookup = crateLookup(&crate);

    auto buildScene = [](const json& instance) {
        json doc = {
            {"format_version", 1},
            {"id", "main"},
            {"name", "Main"},
            {"entities", json::array({{{"id", "anchor"}}})},
            {"prefab_instances", json::array({instance})},
        };
        return rt::SceneDocument::fromJSON(doc).value();
    };

    {
        auto scene = buildScene({{"id", "c1"}, {"prefab", "crate"}});
        EXPECT_TRUE(rt::validateSceneReferences(scene, lookup).has_value());
    }
    {
        auto scene = buildScene({{"id", "c1"}, {"prefab", "missing"}});
        auto result = rt::validateSceneReferences(scene, lookup);
        ASSERT_FALSE(result.has_value());
        EXPECT_TRUE(hasCode(result.error(), "unknown-prefab"));
    }
    {
        auto scene = buildScene({
            {"id", "c1"},
            {"prefab", "crate"},
            {"overrides", json::array({{
                              {"entity", "ghost"},
                              {"path", "/quad/color"},
                              {"value", "#ffffff"},
                          }})},
        });
        auto result = rt::validateSceneReferences(scene, lookup);
        ASSERT_FALSE(result.has_value());
        EXPECT_TRUE(hasCode(result.error(), "unknown-override-target"));
    }
    {
        // Body has both components, so a transform override succeeds.
        auto scene = buildScene({
            {"id", "c1"},
            {"prefab", "crate"},
            {"overrides", json::array({{
                              {"entity", "body"},
                              {"path", "/transform/position/x"},
                              {"value", "1"},
                          }})},
        });
        EXPECT_TRUE(rt::validateSceneReferences(scene, lookup).has_value());
    }
    {
        // Body quad exists but transform override to nonexistent field is rejected structurally.
        json badPath = {
            {"format_version", 1},
            {"id", "main"},
            {"name", "Main"},
            {"entities", json::array({{{"id", "a"}}})},
            {"prefab_instances", json::array({{
                                     {"id", "c1"},
                                     {"prefab", "crate"},
                                     {"overrides", json::array({{
                                                       {"entity", "body"},
                                                       {"path", "/quad/unknown"},
                                                       {"value", "1"},
                                                   }})},
                                 }})},
        };
        auto parsed = rt::SceneDocument::fromJSON(badPath);
        ASSERT_FALSE(parsed.has_value());
        EXPECT_TRUE(hasCode(parsed.error(), "invalid-override-path"));
    }
    {
        // Prefab without transform on an entity: build one that lacks the target component.
        json prefabJson = {
            {"format_version", 1},
            {"id", "plain"},
            {"name", "Plain"},
            {"entities", json::array({{{"id", "root"}}})},
        };
        auto plain = rt::PrefabDocument::fromJSON(prefabJson);
        ASSERT_TRUE(plain.has_value());
        json sceneJson = {
            {"format_version", 1},
            {"id", "main"},
            {"name", "Main"},
            {"entities", json::array()},
            {"prefab_instances", json::array({{
                                     {"id", "p1"},
                                     {"prefab", "plain"},
                                     {"overrides", json::array({{
                                                       {"entity", "root"},
                                                       {"path", "/transform/position/x"},
                                                       {"value", "1"},
                                                   }})},
                                 }})},
        };
        auto scene = rt::SceneDocument::fromJSON(sceneJson);
        ASSERT_TRUE(scene.has_value());
        auto result = rt::validateSceneReferences(*scene, crateLookup(&*plain));
        ASSERT_FALSE(result.has_value());
        EXPECT_TRUE(hasCode(result.error(), "invalid-override-path"));
    }
}

TEST(RuntimeScene, PrefabLookupIsValidatedAndResolvedOnce) {
    const rt::PrefabDocument crate = makeCratePrefab();
    auto scene = rt::SceneDocument::fromJSON(json::parse(R"({
      "format_version": 1,
      "id": "main",
      "name": "Main",
      "entities": [],
      "prefab_instances": [
        {"id": "c1", "prefab": "crate"},
        {"id": "c2", "prefab": "crate"}
      ]
    })"));
    ASSERT_TRUE(scene.has_value());

    int calls = 0;
    rt::PrefabLookup counting = [&](const std::string& id) -> const rt::PrefabDocument* {
        ++calls;
        return id == "crate" ? &crate : nullptr;
    };
    auto expanded = rt::expandScene(*scene, counting);
    ASSERT_TRUE(expanded.has_value());
    EXPECT_EQ(calls, 1);  // resolved once across validation + expansion

    rt::PrefabDocument malformed = crate;
    malformed.formatVersion = 2;
    int badCalls = 0;
    rt::PrefabLookup badLookup = [&](const std::string& id) -> const rt::PrefabDocument* {
        ++badCalls;
        return id == "crate" ? &malformed : nullptr;
    };
    auto references = rt::validateSceneReferences(*scene, badLookup);
    ASSERT_FALSE(references.has_value());
    EXPECT_TRUE(hasCode(references.error(), "unsupported-format-version"));
    EXPECT_EQ(badCalls, 1);

    badCalls = 0;
    auto badExpansion = rt::expandScene(*scene, badLookup);
    ASSERT_FALSE(badExpansion.has_value());
    EXPECT_TRUE(hasCode(badExpansion.error(), "unsupported-format-version"));
    EXPECT_EQ(badCalls, 1);
}

TEST(RuntimeScene, PrefabExpansionOrderOverridesAndRuntimeBuild) {
    const rt::PrefabDocument crate = makeCratePrefab();
    const rt::PrefabLookup lookup = crateLookup(&crate);

    const char* sceneText = R"({
      "format_version": 1,
      "id": "main",
      "name": "Main Scene",
      "entities": [
        {"id": "b", "components": {"transform": {"position": {"x": "5.0000", "y": "0.0000"}}}},
        {"id": "a", "parent": "b", "components": {"transform": {"position": {"x": "1.0000", "y": "0.0000"}}}}
      ],
      "prefab_instances": [
        {
          "id": "z_crate",
          "prefab": "crate"
        },
        {
          "id": "crate_a",
          "prefab": "crate",
          "parent": "b",
          "overrides": [
            {"entity": "root", "path": "/quad/y_sort", "value": true},
            {"entity": "root", "path": "/quad/color", "value": "#00ff00"},
            {"entity": "body", "path": "/quad/blend", "value": "additive"},
            {"entity": "body", "path": "/quad/layer", "value": 5},
            {"entity": "body", "path": "/quad/material", "value": "masked"},
            {"entity": "body", "path": "/quad/order", "value": 3},
            {"entity": "body", "path": "/quad/size/x", "value": "12.0000"},
            {"entity": "body", "path": "/transform/position/y", "value": "2.0000"},
            {"entity": "root", "path": "/transform/position/x", "value": "24.0000"},
            {"entity": "root", "path": "/transform/rotation", "value": "0.0000"},
            {"entity": "root", "path": "/transform/scale/y", "value": "1.0000"},
            {"entity": "body", "path": "/transform/scale/x", "value": "-1.0000"},
            {"entity": "body", "path": "/transform/rotation", "value": "1.2"}
          ]
        }
      ]
    })";
    auto scene = rt::SceneDocument::fromJSON(json::parse(sceneText));
    ASSERT_TRUE(scene.has_value()) << scene.error()[0].message;

    auto expanded = rt::expandScene(*scene, lookup);
    ASSERT_TRUE(expanded.has_value()) << expanded.error()[0].message;
    const std::vector<std::string> expectedKeys = {
        "a", "b", "crate_a/body", "crate_a/root", "z_crate/body", "z_crate/root"};
    ASSERT_EQ(expanded->entities.size(), expectedKeys.size());
    for (std::size_t i = 0; i < expectedKeys.size(); ++i) {
        EXPECT_EQ(expanded->entities[i].key, expectedKeys[i]);
    }
    EXPECT_EQ(expanded->entities[0].parentKey, "b");
    EXPECT_EQ(expanded->entities[1].parentKey, "");
    EXPECT_EQ(expanded->entities[2].parentKey, "crate_a/root");
    EXPECT_EQ(expanded->entities[3].parentKey, "b");
    EXPECT_EQ(expanded->entities[4].parentKey, "z_crate/root");
    EXPECT_EQ(expanded->entities[5].parentKey, "");

    const auto& crateBody = expanded->entities[2];
    ASSERT_TRUE(crateBody.transform.has_value());
    ASSERT_TRUE(crateBody.quad.has_value());
    EXPECT_EQ(crateBody.transform->position.x.backing(), fx("4.0000").backing());
    EXPECT_EQ(crateBody.transform->position.y.backing(), fx("2.0000").backing());
    EXPECT_EQ(crateBody.transform->scale.x.backing(), fx("-1.0000").backing());
    EXPECT_EQ(crateBody.transform->rotation.backing(), fx("0.2").backing());
    EXPECT_EQ(crateBody.quad->size.x.backing(), fx("12.0000").backing());
    EXPECT_EQ(crateBody.quad->layer, 5u);
    EXPECT_EQ(crateBody.quad->order, 3);
    EXPECT_EQ(crateBody.quad->material, rt::QuadMaterial::Masked);
    EXPECT_EQ(crateBody.quad->blend, rt::QuadBlend::Additive);

    const auto& crateRoot = expanded->entities[3];
    ASSERT_TRUE(crateRoot.transform.has_value());
    ASSERT_TRUE(crateRoot.quad.has_value());
    EXPECT_EQ(crateRoot.transform->position.x.backing(), fx("24.0000").backing());
    EXPECT_EQ(crateRoot.quad->color.r, 0);
    EXPECT_EQ(crateRoot.quad->color.g, 255);
    EXPECT_EQ(crateRoot.quad->color.b, 0);
    EXPECT_TRUE(crateRoot.quad->ySort);

    // Overrides do not mutate the source prefab document.
    ASSERT_EQ(crate.entities.size(), 2u);
    const auto& sourceBody = crate.entities[1];
    ASSERT_TRUE(sourceBody.quad.has_value());
    EXPECT_EQ(sourceBody.quad->size.x.backing(), fint(8).backing());
    EXPECT_EQ(sourceBody.quad->layer, 1u);
    EXPECT_EQ(sourceBody.quad->color.a, 128);

    auto runtimeResult = rt::SceneRuntime::fromScene(*scene, lookup, 99);
    ASSERT_TRUE(runtimeResult.has_value()) << runtimeResult.error()[0].message;
    rt::SceneRuntime runtime = std::move(*runtimeResult);
    EXPECT_EQ(runtime.world().entityCount(), 6u);
    for (std::size_t i = 0; i < expectedKeys.size(); ++i) {
        EXPECT_EQ(runtime.world().entityKey(static_cast<rt::EntityId>(i + 1)), expectedKeys[i]);
    }
    // Parent attachment composes root local position 24 with parent "b" at x=5.
    auto rootWorld = runtime.worldTransform(3 + 1);  // crate_a/root is EntityId 4
    ASSERT_TRUE(rootWorld.has_value());
    EXPECT_EQ(rootWorld->tx.backing(), fx("29.0000").backing());
    auto bodyWorld = runtime.worldTransform(3);  // crate_a/body is EntityId 3
    ASSERT_TRUE(bodyWorld.has_value());
    EXPECT_EQ(bodyWorld->tx.backing(), fx("33.0000").backing());
    EXPECT_EQ(bodyWorld->ty.backing(), fx("2.0000").backing());
    // Body local rotation 0.2 turns with scale x = -1: world a = cos(0.2) * -1.
    EXPECT_EQ(bodyWorld->a.backing(), -rt::cosTurns(fx("0.2")).backing());

    auto snapshot = runtime.snapshot(fx("0.5"));
    ASSERT_TRUE(snapshot.has_value());
    ASSERT_EQ(snapshot->items.size(), 4u);
    EXPECT_EQ(snapshot->interpolationAlpha.backing(), fx("0.5").backing());
    EXPECT_EQ(snapshot->items[0].key, "crate_a/body");
    EXPECT_EQ(snapshot->items[1].key, "crate_a/root");
    EXPECT_EQ(snapshot->items[2].key, "z_crate/body");
    EXPECT_EQ(snapshot->items[3].key, "z_crate/root");
    EXPECT_EQ(snapshot->items[2].quad.color.a, 128);
}

TEST(RuntimeScene, ExpansionRejectsDepthEntityCapAndInvalidOverrides) {
    // A 65-node prefab chain (64 edges, allowed on its own) attached under a scene
    // root exceeds the expanded hierarchy depth bound.
    json prefabJson = {
        {"format_version", 1},
        {"id", "chain"},
        {"name", "Chain"},
        {"entities", json::array()},
    };
    for (int i = 0; i < 65; ++i) {
        json entity = {{"id", "e" + std::to_string(i)}};
        if (i > 0) entity["parent"] = "e" + std::to_string(i - 1);
        prefabJson["entities"].push_back(entity);
    }
    auto chainPrefab = rt::PrefabDocument::fromJSON(prefabJson);
    ASSERT_TRUE(chainPrefab.has_value()) << chainPrefab.error()[0].message;
    json sceneJson = {
        {"format_version", 1},
        {"id", "main"},
        {"name", "Main"},
        {"entities", json::array({{{"id", "anchor"}}})},
        {"prefab_instances",
         json::array({{{"id", "deep"}, {"prefab", "chain"}, {"parent", "anchor"}}})},
    };
    auto scene = rt::SceneDocument::fromJSON(sceneJson);
    ASSERT_TRUE(scene.has_value());
    auto depth = rt::expandScene(*scene, crateLookup(&*chainPrefab));
    ASSERT_FALSE(depth.has_value());
    EXPECT_TRUE(hasCode(depth.error(), "out-of-range"));

    // Expanded entity cap: 2049 scene entities + 1024 instances x 2 entities > 4096.
    rt::SceneDocument large;
    large.id = "large";
    large.name = "Large";
    for (int i = 0; i < 2049; ++i) {
        rt::SceneEntity entity;
        entity.id = "e" + std::to_string(i);
        entity.name = entity.id;
        large.entities.push_back(entity);
    }
    const rt::PrefabDocument crate = makeCratePrefab();
    for (int i = 0; i < 1024; ++i) {
        rt::PrefabInstance instance;
        instance.id = "c" + std::to_string(i);
        instance.prefab = "crate";
        large.prefabInstances.push_back(instance);
    }
    auto expansion = rt::expandScene(large, crateLookup(&crate));
    ASSERT_FALSE(expansion.has_value());
    EXPECT_TRUE(hasCode(expansion.error(), "out-of-range"));

    // A maximum-size prefab referenced by many instances would expand to millions of
    // entities; the cap is checked before materializing and the lookup is called once.
    json bigJson = {
        {"format_version", 1},
        {"id", "big"},
        {"name", "Big"},
        {"entities", json::array()},
    };
    bigJson["entities"].push_back(json{{"id", "e0"}});
    for (int i = 1; i < 4096; ++i) {
        bigJson["entities"].push_back(json{{"id", "e" + std::to_string(i)}, {"parent", "e0"}});
    }
    auto bigPrefab = rt::PrefabDocument::fromJSON(bigJson);
    ASSERT_TRUE(bigPrefab.has_value()) << bigPrefab.error()[0].message;
    json bigSceneJson = {
        {"format_version", 1},
        {"id", "main"},
        {"name", "Main"},
        {"entities", json::array()},
        {"prefab_instances", json::array()},
    };
    for (int i = 0; i < 1024; ++i) {
        bigSceneJson["prefab_instances"].push_back(
            json{{"id", "c" + std::to_string(i)}, {"prefab", "big"}});
    }
    auto bigScene = rt::SceneDocument::fromJSON(bigSceneJson);
    ASSERT_TRUE(bigScene.has_value());
    int bigCalls = 0;
    rt::PrefabLookup bigLookup = [&](const std::string& id) -> const rt::PrefabDocument* {
        ++bigCalls;
        return id == "big" ? &*bigPrefab : nullptr;
    };
    auto bigExpansion = rt::expandScene(*bigScene, bigLookup);
    ASSERT_FALSE(bigExpansion.has_value());
    EXPECT_TRUE(hasCode(bigExpansion.error(), "out-of-range"));
    EXPECT_EQ(bigCalls, 1);
}

// ---------------------------------------------------------------------------
// Input model and action maps
// ---------------------------------------------------------------------------

TEST(RuntimeInput, InputFrameValidationAndNeutralMissingControls) {
    rt::InputFrame frame;
    ASSERT_TRUE(frame.setButton(keyboard(32), true).has_value());
    ASSERT_TRUE(frame.setAxis(gamepadAxis(0), fx("0.5")).has_value());
    EXPECT_TRUE(frame.button(keyboard(32)));
    EXPECT_EQ(frame.value(keyboard(32)).backing(), rt::kFixedOne);
    EXPECT_EQ(frame.value(gamepadAxis(0)).backing(), fx("0.5").backing());
    EXPECT_EQ(frame.value(keyboard(99)).backing(), 0);
    EXPECT_FALSE(frame.button(gamepadButton(1)));

    auto axisOutOfRange = frame.setAxis(gamepadAxis(1), fx("1.5"));
    ASSERT_FALSE(axisOutOfRange.has_value());
    EXPECT_EQ(axisOutOfRange.error().code, "out-of-range");

    auto buttonOnAxis = frame.setButton(mouseAxis(0), true);
    ASSERT_FALSE(buttonOnAxis.has_value());
    EXPECT_EQ(buttonOnAxis.error().code, "invalid-value");

    auto axisOnKeyboard = frame.setAxis(keyboard(1), fx("0.5"));
    ASSERT_FALSE(axisOnKeyboard.has_value());
    EXPECT_EQ(axisOnKeyboard.error().code, "invalid-value");

    auto badDevice =
        frame.setButton(rt::InputControl{static_cast<rt::InputDevice>(99), 0, 0}, true);
    ASSERT_FALSE(badDevice.has_value());
    EXPECT_EQ(badDevice.error().code, "invalid-value");
}

TEST(RuntimeInput, ActionMapValidationAndCanonicalBindingOrder) {
    rt::ActionMap map;
    rt::ActionDefinition definition;
    definition.name = "move";
    definition.kind = rt::ActionKind::Axis;
    rt::ActionBinding b1;
    b1.control = mouseAxis(1);
    b1.scale = fx("-1");
    b1.deadzone = fx("0.5");
    rt::ActionBinding b2;
    b2.control = gamepadAxis(0);
    definition.bindings = {b1, b2};
    ASSERT_TRUE(map.addAction(definition).has_value());
    ASSERT_NE(map.find("move"), nullptr);
    EXPECT_EQ(map.find("move")->bindings.size(), 2u);
    // Canonical order: MouseAxis (device enum 2) sorts before GamepadAxis (4).
    EXPECT_EQ(map.find("move")->bindings[0].control, mouseAxis(1));
    EXPECT_EQ(map.find("move")->bindings[1].control, gamepadAxis(0));

    auto duplicate = map.addAction(definition);
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().code, "duplicate-id");

    rt::ActionDefinition invalidName;
    invalidName.name = "Move";
    EXPECT_EQ(map.addAction(invalidName).error().code, "invalid-id");

    rt::ActionDefinition deadzone;
    deadzone.name = "bad-dz";
    deadzone.deadzone = fx("1");
    EXPECT_EQ(map.addAction(deadzone).error().code, "out-of-range");

    rt::ActionDefinition tooMany;
    tooMany.name = "many";
    for (std::size_t i = 0; i < rt::kMaxBindingsPerAction + 1; ++i) {
        rt::ActionBinding binding;
        binding.control = gamepadButton(static_cast<std::uint16_t>(i));
        tooMany.bindings.push_back(binding);
    }
    EXPECT_EQ(map.addAction(tooMany).error().code, "out-of-range");

    rt::ActionDefinition zeroScale;
    zeroScale.name = "zero";
    rt::ActionBinding zeroBinding;
    zeroBinding.control = gamepadAxis(0);
    zeroBinding.scale = Fixed();
    zeroScale.bindings.push_back(zeroBinding);
    EXPECT_EQ(map.addAction(zeroScale).error().code, "out-of-range");

    rt::ActionDefinition hugeScale;
    hugeScale.name = "huge";
    rt::ActionBinding hugeBinding;
    hugeBinding.control = gamepadAxis(0);
    hugeBinding.scale = fx("9");
    hugeScale.bindings.push_back(hugeBinding);
    EXPECT_EQ(map.addAction(hugeScale).error().code, "out-of-range");

    rt::ActionDefinition badBindingDeadzone;
    badBindingDeadzone.name = "bad-binding-dz";
    rt::ActionBinding badBinding;
    badBinding.control = gamepadAxis(0);
    badBinding.deadzone = fx("1");
    badBindingDeadzone.bindings.push_back(badBinding);
    EXPECT_EQ(map.addAction(badBindingDeadzone).error().code, "out-of-range");

    rt::ActionDefinition badKind;
    badKind.name = "bad-kind";
    badKind.kind = static_cast<rt::ActionKind>(7);
    EXPECT_EQ(map.addAction(badKind).error().code, "invalid-value");

    rt::ActionDefinition badControl;
    badControl.name = "bad-control";
    rt::ActionBinding badControlBinding;
    badControlBinding.control = rt::InputControl{static_cast<rt::InputDevice>(77), 0, 0};
    badControl.bindings.push_back(badControlBinding);
    EXPECT_EQ(map.addAction(badControl).error().code, "invalid-value");

    rt::ActionMap cappedMap;
    for (std::size_t i = 0; i < rt::kMaxActions; ++i) {
        rt::ActionDefinition action;
        action.name = "a" + std::to_string(i);
        ASSERT_TRUE(cappedMap.addAction(action).has_value()) << i;
    }
    rt::ActionDefinition overflow;
    overflow.name = "overflow";
    EXPECT_EQ(cappedMap.addAction(overflow).error().code, "out-of-range");
}

TEST(RuntimeInput, DigitalActionEdgesAcrossTicks) {
    rt::ActionMap map;
    rt::ActionDefinition jump;
    jump.name = "jump";
    jump.kind = rt::ActionKind::Digital;
    rt::ActionBinding key;
    key.control = keyboard(32);
    rt::ActionBinding pad;
    pad.control = gamepadButton(1);
    jump.bindings = {pad, key};
    ASSERT_TRUE(map.addAction(jump).has_value());

    rt::ActionDefinition inverted;
    inverted.name = "inverted";
    rt::ActionBinding inv;
    inv.control = gamepadAxis(0);
    inv.scale = fx("-1");
    inverted.bindings = {inv};
    ASSERT_TRUE(map.addAction(inverted).has_value());

    rt::InputFrame pressed;
    ASSERT_TRUE(pressed.setButton(keyboard(32), true).has_value());
    rt::InputFrame released;
    rt::InputFrame combined;
    ASSERT_TRUE(combined.setButton(gamepadButton(1), true).has_value());
    ASSERT_TRUE(combined.setAxis(gamepadAxis(0), fx("-1")).has_value());

    rt::ActionState state = map.evaluate(pressed).value();
    EXPECT_TRUE(state.pressed("jump"));
    EXPECT_TRUE(state.held("jump"));
    EXPECT_FALSE(state.released("jump"));
    EXPECT_EQ(state.value("jump").backing(), rt::kFixedOne);

    state = map.evaluate(pressed, &state).value();
    EXPECT_FALSE(state.pressed("jump"));
    EXPECT_TRUE(state.held("jump"));
    EXPECT_FALSE(state.released("jump"));

    state = map.evaluate(released, &state).value();
    EXPECT_FALSE(state.pressed("jump"));
    EXPECT_FALSE(state.held("jump"));
    EXPECT_TRUE(state.released("jump"));

    state = map.evaluate(released, &state).value();
    EXPECT_FALSE(state.released("jump"));

    state = map.evaluate(combined, &state).value();
    EXPECT_TRUE(state.pressed("jump"));
    EXPECT_TRUE(state.pressed("inverted"));  // raw -1 * scale -1 => +1

    // Missing device controls are neutral; digital actions with no bindings are held false.
    rt::ActionDefinition idle;
    idle.name = "idle";
    ASSERT_TRUE(map.addAction(idle).has_value());
    rt::ActionState idleState = map.evaluate(rt::InputFrame{}).value();
    EXPECT_FALSE(idleState.held("idle"));
    EXPECT_EQ(idleState.value("idle").backing(), 0);
}

TEST(RuntimeInput, AxisDeadzoneScalingCombinationAndOrderIndependence) {
    rt::ActionDefinition move;
    move.name = "move";
    move.kind = rt::ActionKind::Axis;
    rt::ActionBinding primary;
    primary.control = gamepadAxis(0);
    rt::ActionBinding secondary;
    secondary.control = mouseAxis(1);
    secondary.scale = fx("-1");
    secondary.deadzone = fx("0.5");
    move.bindings = {primary, secondary};

    rt::ActionMap mapForward;
    rt::ActionMap mapReverse;
    ASSERT_TRUE(mapForward.addAction(move).has_value());
    rt::ActionDefinition reversed = move;
    reversed.bindings = {secondary, primary};
    ASSERT_TRUE(mapReverse.addAction(reversed).has_value());

    rt::InputFrame belowDeadzone;
    ASSERT_TRUE(belowDeadzone.setAxis(gamepadAxis(0), fx("0.2")).has_value());
    auto below = mapForward.evaluate(belowDeadzone);
    ASSERT_TRUE(below.has_value());
    EXPECT_EQ(below->value("move").backing(), 0);

    rt::InputFrame partial;
    ASSERT_TRUE(partial.setAxis(gamepadAxis(0), fx("0.6")).has_value());
    auto partialValue = mapForward.evaluate(partial).value().value("move");
    // (0.6 - 0.2) / (1 - 0.2) * 1 = 0.5 exactly in fixed-point math.
    EXPECT_NEAR(partialValue.backing(), 32768, 2);
    EXPECT_EQ(mapForward.evaluate(partial).value().value("move").backing(),
              mapReverse.evaluate(partial).value().value("move").backing());

    rt::InputFrame negative;
    ASSERT_TRUE(negative.setAxis(gamepadAxis(0), fx("-0.6")).has_value());
    EXPECT_NEAR(mapForward.evaluate(negative).value().value("move").backing(), -32768, 2);

    // Binding deadzone override 0.5 rejects raw 0.5 (action default 0.2 would pass).
    rt::InputFrame atOverrideDeadzone;
    ASSERT_TRUE(atOverrideDeadzone.setAxis(mouseAxis(1), fx("0.5")).has_value());
    EXPECT_EQ(mapForward.evaluate(atOverrideDeadzone).value().value("move").backing(), 0);

    rt::InputFrame combined;
    ASSERT_TRUE(combined.setAxis(gamepadAxis(0), fx("0.6")).has_value());
    ASSERT_TRUE(combined.setAxis(mouseAxis(1), fx("0.75")).has_value());
    // Secondary: (0.75 - 0.5) / (1 - 0.5) = 0.5, scaled by -1 -> cancels primary.
    EXPECT_EQ(mapForward.evaluate(combined).value().value("move").backing(), 0);
    EXPECT_EQ(mapForward.evaluate(combined).value().value("move").backing(),
              mapReverse.evaluate(combined).value().value("move").backing());

    rt::InputFrame bothFull;
    ASSERT_TRUE(bothFull.setAxis(gamepadAxis(0), fx("1")).has_value());
    ASSERT_TRUE(bothFull.setAxis(mouseAxis(1), fx("0")).has_value());
    EXPECT_EQ(mapForward.evaluate(bothFull).value().value("move").backing(), rt::kFixedOne);
    rt::ActionMap clamped;
    rt::ActionDefinition doubled;
    doubled.name = "double";
    doubled.kind = rt::ActionKind::Axis;
    rt::ActionBinding a;
    a.control = gamepadAxis(0);
    rt::ActionBinding b;
    b.control = gamepadAxis(1);
    doubled.bindings = {a, b};
    ASSERT_TRUE(clamped.addAction(doubled).has_value());
    rt::InputFrame bothOne;
    ASSERT_TRUE(bothOne.setAxis(gamepadAxis(0), fx("1")).has_value());
    ASSERT_TRUE(bothOne.setAxis(gamepadAxis(1), fx("1")).has_value());
    EXPECT_EQ(clamped.evaluate(bothOne).value().value("double").backing(), rt::kFixedOne);

    rt::InputFrame neutral;
    EXPECT_EQ(mapForward.evaluate(neutral).value().value("move").backing(), 0);
}

// ---------------------------------------------------------------------------
// Runtime stepping, RNG, checksum, accumulator
// ---------------------------------------------------------------------------

TEST(RuntimeStep, AdvanceBatchingInvarianceAndActionEdges) {
    rt::ActionMap map;
    rt::ActionDefinition jump;
    jump.name = "jump";
    jump.kind = rt::ActionKind::Digital;
    rt::ActionBinding binding;
    binding.control = keyboard(32);
    jump.bindings = {binding};
    ASSERT_TRUE(map.addAction(jump).has_value());

    rt::InputFrame frame;
    ASSERT_TRUE(frame.setButton(keyboard(32), true).has_value());

    rt::SceneRuntime batched(11);
    rt::SceneRuntime stepped(11);
    ASSERT_TRUE(batched.setActionMap(map).has_value());
    ASSERT_TRUE(stepped.setActionMap(map).has_value());
    ASSERT_TRUE(batched.advance(10, frame).has_value());
    for (int i = 0; i < 10; ++i)
        ASSERT_TRUE(stepped.step(frame).has_value());

    EXPECT_EQ(batched.tickCount(), 10u);
    EXPECT_EQ(stepped.tickCount(), 10u);
    EXPECT_EQ(batched.stateChecksum(), stepped.stateChecksum());
    EXPECT_EQ(batched.actionState().value("jump").backing(), rt::kFixedOne);
    EXPECT_FALSE(batched.actionState().pressed("jump"));
    EXPECT_TRUE(batched.actionState().held("jump"));

    rt::SceneRuntime initial(11);
    const std::uint64_t before = initial.stateChecksum();
    ASSERT_TRUE(initial.advance(0, frame).has_value());
    EXPECT_EQ(initial.stateChecksum(), before);
    EXPECT_EQ(initial.tickCount(), 0u);
}

TEST(RuntimeStep, SeedDeterminismAndRngStateInChecksum) {
    rt::SceneRuntime a(42);
    rt::SceneRuntime b(42);
    rt::SceneRuntime c(43);
    EXPECT_EQ(a.stateChecksum(), b.stateChecksum());
    EXPECT_NE(a.stateChecksum(), c.stateChecksum());

    // Known SplitMix64 vectors for seed 42.
    EXPECT_EQ(a.nextRandomU64(), 0xbdd732262feb6e95ULL);
    EXPECT_EQ(a.nextRandomU64(), 0x28efe333b266f103ULL);
    EXPECT_EQ(b.nextRandomU64(), 0xbdd732262feb6e95ULL);
    EXPECT_EQ(b.nextRandomU64(), 0x28efe333b266f103ULL);
    EXPECT_EQ(a.stateChecksum(), b.stateChecksum());

    voyabon::core::SplitMix64 reference(7);
    rt::SceneRuntime runtime(7);
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(runtime.nextRandomU32(), reference.nextU32());
    }
    const std::uint64_t afterDraws = runtime.stateChecksum();
    rt::SceneRuntime same(7);
    for (int i = 0; i < 5; ++i)
        same.nextRandomU32();
    EXPECT_EQ(same.stateChecksum(), afterDraws);
    rt::SceneRuntime untouched(7);
    EXPECT_NE(untouched.stateChecksum(), afterDraws);
    EXPECT_NE(a.stateChecksum(), c.stateChecksum());

    auto emptyScene = rt::SceneDocument::fromJSON(json::parse(R"({
      "format_version": 1, "id": "s", "name": "S", "entities": []
    })"));
    ASSERT_TRUE(emptyScene.has_value());
    rt::PrefabLookup noPrefabs = [](const std::string&) -> const rt::PrefabDocument* {
        return nullptr;
    };
    auto runtimeA = rt::SceneRuntime::fromScene(*emptyScene, noPrefabs, 123);
    auto runtimeB = rt::SceneRuntime::fromScene(*emptyScene, noPrefabs, 123);
    ASSERT_TRUE(runtimeA.has_value() && runtimeB.has_value());
    EXPECT_EQ(runtimeA->stateChecksum(), runtimeB->stateChecksum());
}

TEST(RuntimeStep, StateChecksumSensitivityAndStability) {
    rt::SceneRuntime runtime(5);
    rt::ActionMap map;
    rt::ActionDefinition jump;
    jump.name = "jump";
    jump.kind = rt::ActionKind::Digital;
    rt::ActionBinding binding;
    binding.control = keyboard(32);
    jump.bindings = {binding};
    ASSERT_TRUE(map.addAction(jump).has_value());
    ASSERT_TRUE(runtime.setActionMap(map).has_value());

    const std::uint64_t base = runtime.stateChecksum();
    EXPECT_EQ(runtime.stateChecksum(), base);

    const auto entity = runtime.spawnEntity("hero").value();
    const std::uint64_t afterSpawn = runtime.stateChecksum();
    EXPECT_NE(afterSpawn, base);

    ASSERT_TRUE(runtime.setEntityKey(entity, "hero2").has_value());
    const std::uint64_t afterKey = runtime.stateChecksum();
    EXPECT_NE(afterKey, afterSpawn);

    rt::Transform2D transform;
    transform.position = {fint(1), fint(2)};
    ASSERT_TRUE(runtime.setTransform(entity, transform).has_value());
    const std::uint64_t afterTransform = runtime.stateChecksum();
    EXPECT_NE(afterTransform, afterKey);

    rt::Quad2D quad;
    quad.size = {fx("8"), fx("8")};
    ASSERT_TRUE(runtime.setQuad(entity, quad).has_value());
    const std::uint64_t afterQuad = runtime.stateChecksum();
    EXPECT_NE(afterQuad, afterTransform);

    const auto parent = runtime.spawnEntity("parent").value();
    ASSERT_TRUE(runtime.setParent(entity, parent).has_value());
    const std::uint64_t afterParent = runtime.stateChecksum();
    EXPECT_NE(afterParent, afterQuad);

    rt::InputFrame pressed;
    ASSERT_TRUE(pressed.setButton(keyboard(32), true).has_value());
    ASSERT_TRUE(runtime.step(pressed).has_value());
    const std::uint64_t afterStep = runtime.stateChecksum();
    EXPECT_NE(afterStep, afterParent);

    ASSERT_TRUE(runtime.step(pressed).has_value());
    EXPECT_NE(runtime.stateChecksum(), afterStep);  // tick advances even with same input

    const std::uint64_t beforeSnapshot = runtime.stateChecksum();
    const auto snapshot = runtime.snapshot(fx("0.25"));
    ASSERT_TRUE(snapshot.has_value());
    r2d::DrawList untouchedList;
    r2d::Camera2D untouchedCamera;
    rt::buildDrawList(*snapshot, untouchedCamera, untouchedList);
    EXPECT_EQ(runtime.stateChecksum(), beforeSnapshot);

    const std::uint64_t beforeRemove = runtime.stateChecksum();
    EXPECT_TRUE(runtime.removeQuad(entity));
    EXPECT_NE(runtime.stateChecksum(), beforeRemove);
    const std::uint64_t beforeDespawn = runtime.stateChecksum();
    EXPECT_TRUE(runtime.despawnEntity(parent));
    EXPECT_NE(runtime.stateChecksum(), beforeDespawn);

    const std::uint64_t beforeRng = runtime.stateChecksum();
    (void)runtime.nextRandomU64();
    EXPECT_NE(runtime.stateChecksum(), beforeRng);

    // Entity-ID allocator state (non-recycled IDs) is part of the checksum.
    rt::SceneRuntime shorter(5);
    rt::SceneRuntime longer(5);
    ASSERT_TRUE(shorter.spawnEntity("a").has_value());
    ASSERT_TRUE(longer.spawnEntity("a").has_value());
    const auto temporary = longer.spawnEntity("b").value();
    EXPECT_TRUE(longer.despawnEntity(temporary));
    EXPECT_EQ(shorter.world().entityCount(), longer.world().entityCount());
    EXPECT_NE(shorter.stateChecksum(), longer.stateChecksum());

    // Action-map definitions (bindings) are part of the checksum even at tick 0.
    rt::SceneRuntime mapA(5);
    rt::SceneRuntime mapB(5);
    rt::ActionMap other;
    rt::ActionDefinition jumpA;
    jumpA.name = "jump";
    jumpA.kind = rt::ActionKind::Digital;
    rt::ActionBinding bindA;
    bindA.control = keyboard(32);
    jumpA.bindings = {bindA};
    ASSERT_TRUE(other.addAction(jumpA).has_value());
    rt::ActionMap otherB = other;
    ASSERT_TRUE(mapA.setActionMap(other).has_value());
    ASSERT_TRUE(mapB.setActionMap(otherB).has_value());
    EXPECT_EQ(mapA.stateChecksum(), mapB.stateChecksum());
    rt::ActionMap changed;
    rt::ActionDefinition jumpB = jumpA;
    jumpB.bindings[0].control = keyboard(33);
    ASSERT_TRUE(changed.addAction(jumpB).has_value());
    ASSERT_TRUE(mapB.setActionMap(changed).has_value());
    EXPECT_NE(mapA.stateChecksum(), mapB.stateChecksum());
}

TEST(RuntimeStep, AccumulatorRationalFixedStepAndClamp) {
    rt::FixedStepAccumulator accumulator;
    EXPECT_EQ(accumulator.maxStepsPerFrame(), 4u);
    EXPECT_EQ(accumulator.consume(0), 0u);
    EXPECT_EQ(accumulator.alpha().backing(), 0);

    // 16,666,666 ns is just under one 60 Hz tick.
    EXPECT_EQ(accumulator.consume(16666666), 0u);
    EXPECT_NEAR(accumulator.alpha().backing(), 65535, 1);
    // 34 more ns crosses exactly 1e9 scaled units: 1 tick, zero remainder.
    EXPECT_EQ(accumulator.consume(34), 1u);
    EXPECT_EQ(accumulator.alpha().backing(), 0);

    // 60 frames of 16,666,667 ns yield 60 ticks total (remainder preserved).
    rt::FixedStepAccumulator clock;
    std::uint32_t totalSteps = 0;
    for (int i = 0; i < 60; ++i)
        totalSteps += clock.consume(16666667);
    EXPECT_EQ(totalSteps, 60u);
    EXPECT_EQ(clock.consume(0), 0u);

    // Spiral-of-death clamp: a 1-second frame would be 60 ticks, clamped to 4.
    rt::FixedStepAccumulator clamped;
    EXPECT_EQ(clamped.consume(1000000000ULL), 4u);
    EXPECT_EQ(clamped.alpha().backing(), 0);

    rt::FixedStepAccumulator clamped8(8);
    EXPECT_EQ(clamped8.consume(1000000000ULL), 8u);

    // Backlog is dropped but the fractional remainder of the last tick is kept.
    rt::FixedStepAccumulator fractional;
    const std::uint64_t fourAndHalfTicks = 75000000ULL;
    EXPECT_EQ(fractional.consume(fourAndHalfTicks), 4u);
    EXPECT_NEAR(fractional.alpha().backing(), 32768, 2);

    // Saturation on extreme elapsed values stays deterministic and bounded.
    rt::FixedStepAccumulator huge;
    EXPECT_EQ(huge.consume(std::numeric_limits<std::uint64_t>::max()), 4u);
    EXPECT_GE(huge.alpha().backing(), 0);
    EXPECT_LT(huge.alpha().backing(), rt::kFixedOne);

    rt::FixedStepAccumulator reset;
    EXPECT_EQ(reset.consume(500000000ULL), 4u);
    reset.reset();
    EXPECT_EQ(reset.alpha().backing(), 0);
}

// ---------------------------------------------------------------------------
// Snapshot, render2d bridge, NullDevice determinism
// ---------------------------------------------------------------------------

TEST(RuntimeSnapshot, ImmutabilityOrderingAndRender2dBridgeHashes) {
    const char* sceneText = R"({
      "format_version": 1,
      "id": "main",
      "name": "Main",
      "entities": [
        {
          "id": "panel",
          "components": {
            "transform": {"position": {"x": "10.0000", "y": "20.0000"}, "scale": {"x": "2.0000", "y": "3.0000"}},
            "quad": {"size": {"x": "8.0000", "y": "4.0000"}, "color": "#336699cc", "layer": 2, "order": -1, "y_sort": true, "material": "masked", "blend": "additive"}
          }
        },
        {
          "id": "flipped",
          "components": {
            "transform": {"position": {"x": "10.0000", "y": "50.0000"}, "scale": {"x": "-2.0000", "y": "1.0000"}},
            "quad": {"size": {"x": "8.0000", "y": "4.0000"}, "material": "translucent", "blend": "opaque"}
          }
        },
        {
          "id": "rotated",
          "components": {
            "transform": {"position": {"x": "100.0000", "y": "100.0000"}, "rotation": "0.2500"},
            "quad": {"size": {"x": "4.0000", "y": "4.0000"}}
          }
        },
        {
          "id": "third",
          "parent": "panel",
          "components": {
            "transform": {"position": {"x": "1.0000", "y": "0.0000"}},
            "quad": {"size": {"x": "2.0000", "y": "2.0000"}}
          }
        }
      ]
    })";
    auto scene = rt::SceneDocument::fromJSON(json::parse(sceneText));
    ASSERT_TRUE(scene.has_value()) << scene.error()[0].message;
    rt::PrefabLookup noPrefabs = [](const std::string&) -> const rt::PrefabDocument* {
        return nullptr;
    };
    auto runtimeResult = rt::SceneRuntime::fromScene(*scene, noPrefabs, 3);
    ASSERT_TRUE(runtimeResult.has_value());
    rt::SceneRuntime runtime = std::move(*runtimeResult);

    const std::uint64_t checksumBefore = runtime.stateChecksum();
    auto snapshot = runtime.snapshot(fx("0.25"));
    ASSERT_TRUE(snapshot.has_value());
    EXPECT_EQ(snapshot->tickCount, 0u);
    EXPECT_EQ(snapshot->interpolationAlpha.backing(), fx("0.25").backing());
    ASSERT_EQ(snapshot->items.size(), 4u);
    // Expansion sorts scene entities by id: flipped(1), panel(2), rotated(3), third(4).
    EXPECT_EQ(snapshot->items[0].key, "flipped");
    EXPECT_EQ(snapshot->items[1].key, "panel");
    EXPECT_EQ(snapshot->items[2].key, "rotated");
    EXPECT_EQ(snapshot->items[3].key, "third");
    EXPECT_EQ(snapshot->items[2].rotationTurns.backing(), 16384);
    EXPECT_NE(snapshot->items[2].world.b.backing(), 0);
    // Nested child world position = panel (10,20) + (1,0)*scale(2,3) = (12,20).
    EXPECT_EQ(snapshot->items[3].world.tx.backing(), fint(12).backing());
    EXPECT_EQ(snapshot->items[3].world.ty.backing(), fint(20).backing());

    // Mutating the snapshot copy must not affect the runtime.
    snapshot->items[0].quad.size.x = fx("999");
    EXPECT_EQ(runtime.world().findQuad(2)->size.x.backing(), fint(8).backing());
    EXPECT_EQ(runtime.stateChecksum(), checksumBefore);

    auto freshSnapshot = runtime.snapshot(fx("0.25"));
    ASSERT_TRUE(freshSnapshot.has_value());

    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    r2d::DrawList list;
    rt::buildDrawList(*freshSnapshot, camera, list);
    // Rotated "rotated" item is skipped (M8b.0 QuadDraw is axis-aligned).
    ASSERT_EQ(list.size(), 3u);
    EXPECT_FLOAT_EQ(list.camera().position.x, 240.0f);
    {
        // flipped: negative scale normalizes into a positive-width rect at x=10-16=-6.
        const auto& draw = std::get<r2d::QuadDraw>(list.items()[0].draw);
        EXPECT_FLOAT_EQ(draw.rect.x, -6.0f);
        EXPECT_FLOAT_EQ(draw.rect.y, 50.0f);
        EXPECT_FLOAT_EQ(draw.rect.width, 16.0f);
        EXPECT_FLOAT_EQ(draw.rect.height, 4.0f);
        EXPECT_EQ(draw.color.r, 255);
        EXPECT_EQ(draw.material, r2d::MaterialId::Translucent);
        EXPECT_EQ(draw.blend, r2d::BlendMode::Opaque);
    }
    {
        const auto& draw = std::get<r2d::QuadDraw>(list.items()[1].draw);
        EXPECT_FLOAT_EQ(draw.rect.x, 10.0f);
        EXPECT_FLOAT_EQ(draw.rect.y, 20.0f);
        EXPECT_FLOAT_EQ(draw.rect.width, 16.0f);
        EXPECT_FLOAT_EQ(draw.rect.height, 12.0f);
        EXPECT_EQ(draw.color.r, 0x33);
        EXPECT_EQ(draw.color.g, 0x66);
        EXPECT_EQ(draw.color.b, 0x99);
        EXPECT_EQ(draw.color.a, 0xCC);
        EXPECT_EQ(draw.layer, 2u);
        EXPECT_EQ(draw.order, -1);
        EXPECT_TRUE(draw.ySort);
        EXPECT_EQ(draw.material, r2d::MaterialId::Masked);
        EXPECT_EQ(draw.blend, r2d::BlendMode::Additive);
    }
    {
        const auto& draw = std::get<r2d::QuadDraw>(list.items()[2].draw);
        EXPECT_FLOAT_EQ(draw.rect.x, 12.0f);
        EXPECT_FLOAT_EQ(draw.rect.y, 20.0f);
        EXPECT_FLOAT_EQ(draw.rect.width, 4.0f);
        EXPECT_FLOAT_EQ(draw.rect.height, 6.0f);
    }

    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    const r2d::FrameDesc frame{480, 270, r2d::kNoTexture};
    const auto stats = renderer.render(list, frame);
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(device.frameCount(), 1u);
    EXPECT_EQ(stats.batches.batchCount, 3u);  // opaque, masked/additive, unlit/alpha
    const std::uint64_t vertexHash = device.lastFrame().vertexHash;
    const std::uint64_t indexHash = device.lastFrame().indexHash;
    EXPECT_EQ(vertexHash, r2d::hashVertexData(renderer.batcher().data().vertices));
    EXPECT_EQ(indexHash, r2d::hashIndexData(renderer.batcher().data().indices));

    // Second independent render yields identical hashes and leaves state untouched.
    r2d::DrawList secondList;
    auto secondSnapshot = runtime.snapshot(fx("0.25"));
    ASSERT_TRUE(secondSnapshot.has_value());
    rt::buildDrawList(*secondSnapshot, camera, secondList);
    r2d::NullDevice secondDevice;
    r2d::Renderer2D secondRenderer(secondDevice);
    secondRenderer.render(secondList, frame);
    EXPECT_EQ(secondDevice.lastFrame().vertexHash, vertexHash);
    EXPECT_EQ(secondDevice.lastFrame().indexHash, indexHash);
    EXPECT_EQ(runtime.stateChecksum(), checksumBefore);

    // Step updates snapshot tick count; state checksum changed accordingly.
    rt::InputFrame frameInput;
    ASSERT_TRUE(runtime.step(frameInput).has_value());
    auto steppedSnapshot = runtime.snapshot();
    ASSERT_TRUE(steppedSnapshot.has_value());
    EXPECT_EQ(steppedSnapshot->tickCount, 1u);
    EXPECT_NE(runtime.stateChecksum(), checksumBefore);

    // Runtime with no quads produces an empty snapshot/list.
    rt::SceneRuntime bare;
    const auto emptySnapshot = bare.snapshot();
    ASSERT_TRUE(emptySnapshot.has_value());
    EXPECT_TRUE(emptySnapshot->items.empty());

    // Zero-scale quads remain in the snapshot but are skipped by the bridge.
    rt::SceneRuntime zeroRuntime;
    const auto zeroEntity = zeroRuntime.spawnEntity("zero").value();
    rt::Transform2D zeroTransform;
    zeroTransform.scale = {Fixed(), fint(1)};
    ASSERT_TRUE(zeroRuntime.setTransform(zeroEntity, zeroTransform).has_value());
    rt::Quad2D zeroQuad;
    zeroQuad.size = {fint(4), fint(4)};
    ASSERT_TRUE(zeroRuntime.setQuad(zeroEntity, zeroQuad).has_value());
    auto zeroSnapshot = zeroRuntime.snapshot();
    ASSERT_TRUE(zeroSnapshot.has_value());
    ASSERT_EQ(zeroSnapshot->items.size(), 1u);
    r2d::DrawList zeroList;
    rt::buildDrawList(*zeroSnapshot, camera, zeroList);
    EXPECT_TRUE(zeroList.empty());
}

TEST(RuntimeGolden, PinnedStateChecksumAndNullDeviceHashes) {
    rt::SceneRuntime runtime(42);
    rt::ActionMap map;
    rt::ActionDefinition jump;
    jump.name = "jump";
    jump.kind = rt::ActionKind::Digital;
    rt::ActionBinding binding;
    binding.control = keyboard(32);
    jump.bindings = {binding};
    ASSERT_TRUE(map.addAction(jump).has_value());
    ASSERT_TRUE(runtime.setActionMap(map).has_value());

    const auto root = runtime.spawnEntity("root").value();
    rt::Transform2D rootTransform;
    rootTransform.position = {fint(10), fint(20)};
    rootTransform.rotation = fx("0.25");
    rootTransform.scale = {fint(2), fint(3)};
    ASSERT_TRUE(runtime.setTransform(root, rootTransform).has_value());
    rt::Quad2D rootQuad;
    rootQuad.size = {fint(8), fint(4)};
    rootQuad.color = {51, 102, 153, 204};
    rootQuad.material = rt::QuadMaterial::Masked;
    rootQuad.blend = rt::QuadBlend::Additive;
    rootQuad.layer = 2;
    rootQuad.order = -1;
    rootQuad.ySort = true;
    ASSERT_TRUE(runtime.setQuad(root, rootQuad).has_value());

    const auto panel = runtime.spawnEntity("panel").value();
    rt::Transform2D panelTransform;
    panelTransform.position = {fint(10), fint(20)};
    panelTransform.scale = {fint(2), fint(3)};
    ASSERT_TRUE(runtime.setTransform(panel, panelTransform).has_value());
    rt::Quad2D panelQuad;
    panelQuad.size = {fint(8), fint(4)};
    ASSERT_TRUE(runtime.setQuad(panel, panelQuad).has_value());

    rt::InputFrame frame;
    ASSERT_TRUE(frame.setButton(keyboard(32), true).has_value());
    ASSERT_TRUE(runtime.step(frame).has_value());
    ASSERT_TRUE(runtime.advance(2, frame).has_value());
    EXPECT_EQ(runtime.nextRandomU64(), 0xbdd732262feb6e95ULL);
    const std::uint64_t checksum = runtime.stateChecksum();
    EXPECT_EQ(checksum, 1422696713768536897ULL);

    auto snapshot = runtime.snapshot(fx("0.5"));
    ASSERT_TRUE(snapshot.has_value());
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    r2d::DrawList list;
    rt::buildDrawList(*snapshot, camera, list);
    ASSERT_EQ(list.size(), 1u);  // rotated root skipped; unrotated panel drawn
    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    renderer.render(list, r2d::FrameDesc{480, 270, r2d::kNoTexture});
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(device.lastFrame().vertexHash, 4716517571242527909ULL);
    EXPECT_EQ(device.lastFrame().indexHash, 16112794849697168423ULL);
}

// ---------------------------------------------------------------------------
// Programmatic mutations, large scenes, malformed input mutation loop
// ---------------------------------------------------------------------------

TEST(RuntimeScene, FromSceneReportsPrefabErrorsAndMutatorsWork) {
    auto scene = rt::SceneDocument::fromJSON(json::parse(R"({
      "format_version": 1,
      "id": "main",
      "name": "Main",
      "entities": [],
      "prefab_instances": [{"id": "c1", "prefab": "missing"}]
    })"));
    ASSERT_TRUE(scene.has_value());
    rt::PrefabLookup noPrefabs = [](const std::string&) -> const rt::PrefabDocument* {
        return nullptr;
    };
    auto result = rt::SceneRuntime::fromScene(*scene, noPrefabs, 1);
    ASSERT_FALSE(result.has_value());
    EXPECT_TRUE(hasCode(result.error(), "unknown-prefab"));

    rt::SceneRuntime runtime(1);
    const auto entity = runtime.spawnEntity("hero").value();
    EXPECT_EQ(runtime.setEntityKey(entity, "").has_value(), true);
    EXPECT_EQ(runtime.world().entityKey(entity), "");
    auto badKey = runtime.spawnEntity("bad key");
    ASSERT_FALSE(badKey.has_value());
    EXPECT_EQ(badKey.error().code, "invalid-value");
    EXPECT_EQ(runtime.world().entityCount(), 1u);  // failed spawn rolled back

    rt::Quad2D quad;
    quad.size = {fx("4"), fx("4")};
    ASSERT_TRUE(runtime.setQuad(entity, quad).has_value());
    EXPECT_EQ(runtime.world().entitiesWithQuad().size(), 1u);
    EXPECT_TRUE(runtime.removeQuad(entity));
    EXPECT_FALSE(runtime.removeQuad(entity));

    EXPECT_EQ(runtime.worldTransform(999).error().code, "unknown-entity");
    rt::InputFrame input;
    ASSERT_TRUE(runtime.step(input).has_value());
    EXPECT_EQ(runtime.tickCount(), 1u);
}

TEST(RuntimeScene, LargeSceneIterationAndSnapshotGuardrail) {
    rt::SceneRuntime runtime(17);
    constexpr int kCount = 2000;
    for (int i = 0; i < kCount; ++i) {
        const auto id = runtime.spawnEntity("e" + std::to_string(i)).value();
        rt::Transform2D transform;
        transform.position = {fint(i % 100), fint(i / 100)};
        ASSERT_TRUE(runtime.setTransform(id, transform).has_value());
        rt::Quad2D quad;
        quad.size = {fint(1), fint(1)};
        quad.layer = static_cast<std::uint32_t>(i % 4);
        quad.order = i % 7;
        ASSERT_TRUE(runtime.setQuad(id, quad).has_value());
    }
    rt::InputFrame frame;
    for (int tick = 0; tick < 10; ++tick) {
        ASSERT_TRUE(runtime.step(frame).has_value());
    }
    auto snapshot = runtime.snapshot();
    ASSERT_TRUE(snapshot.has_value());
    ASSERT_EQ(snapshot->items.size(), static_cast<std::size_t>(kCount));
    for (int i = 0; i < kCount; ++i) {
        EXPECT_EQ(snapshot->items[static_cast<std::size_t>(i)].entityId,
                  static_cast<rt::EntityId>(i + 1));
    }
    const auto lastWorld = runtime.worldTransform(static_cast<rt::EntityId>(kCount));
    ASSERT_TRUE(lastWorld.has_value());
    EXPECT_EQ(lastWorld->tx.backing(), fint((kCount - 1) % 100).backing());
    EXPECT_EQ(lastWorld->ty.backing(), fint((kCount - 1) / 100).backing());

    // Snapshot -> DrawList -> NullDevice works for 2000 quads.
    r2d::Camera2D camera;
    camera.viewport = {480.0f, 270.0f};
    r2d::DrawList list;
    rt::buildDrawList(*snapshot, camera, list);
    EXPECT_EQ(list.size(), static_cast<std::size_t>(kCount));
    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    const auto stats = renderer.render(list, r2d::FrameDesc{480, 270, r2d::kNoTexture});
    EXPECT_TRUE(device.valid());
    EXPECT_GT(stats.batches.batchCount, 0u);
}

TEST(RuntimeScene, MalformedDocumentMutationLoopNeverThrows) {
    const std::string seed = R"({
      "format_version": 1,
      "id": "main",
      "name": "Main Scene",
      "entities": [
        {
          "id": "root",
          "components": {
            "transform": {"position": {"x": "1.0000", "y": "2.0000"}, "rotation": "0.2500", "scale": {"x": "1.0000", "y": "1.0000"}},
            "quad": {"size": {"x": "16.0000", "y": "16.0000"}, "color": "#ffffff", "layer": 1}
          }
        }
      ],
      "prefab_instances": [
        {"id": "c1", "prefab": "crate", "parent": "root", "overrides": [{"entity": "root", "path": "/quad/color", "value": "#00ff00"}]}
      ]
    })";
    const std::vector<std::string> tokens = {
        "{",    "}",         "[",    "]",       "\"",
        ":",    ",",         "null", "true",    "false",
        "0",    "-1",        "1.5",  "#zzzzzz", "\"/quad/color\"",
        "4097", "\"bad id\""};
    voyabon::core::SplitMix64 rng(0x52756e74696d65ULL);
    for (int iteration = 0; iteration < 300; ++iteration) {
        std::string mutated = seed;
        const std::uint64_t action = rng.next() % 4;
        if (action == 0 && !mutated.empty()) {
            mutated.resize(static_cast<std::size_t>(rng.next() % mutated.size()));
        } else if (action == 1 && !mutated.empty()) {
            const std::size_t at = static_cast<std::size_t>(rng.next() % mutated.size());
            mutated.erase(at, 1);
        } else if (action == 2) {
            const std::size_t at = static_cast<std::size_t>(rng.next() % (mutated.size() + 1));
            mutated.insert(at, tokens[static_cast<std::size_t>(rng.next() % tokens.size())]);
        } else if (action == 3 && !mutated.empty()) {
            const std::size_t at = static_cast<std::size_t>(rng.next() % mutated.size());
            mutated[at] = static_cast<char>(0x20 + (rng.next() % 0x5F));
        } else {
            const std::string& token = tokens[static_cast<std::size_t>(rng.next() % tokens.size())];
            mutated.insert(0, token);
        }
        SCOPED_TRACE("iteration " + std::to_string(iteration) + " input=" + mutated.substr(0, 200));
        try {
            const json parsed = json::parse(mutated);
            auto document = rt::SceneDocument::fromJSON(parsed);
            if (document.has_value()) {
                EXPECT_NO_THROW({
                    const std::string dumped = document->dump();
                    auto again = rt::SceneDocument::fromJSON(json::parse(dumped));
                    ASSERT_TRUE(again.has_value());
                    EXPECT_EQ(again->dump(), dumped);
                });
            } else {
                EXPECT_FALSE(document.error().empty());
                for (const auto& error : document.error())
                    EXPECT_FALSE(error.code.empty());
            }
        } catch (const json::parse_error&) {
            // Malformed JSON text is an expected mutation outcome.
        }
    }
}

}  // namespace
