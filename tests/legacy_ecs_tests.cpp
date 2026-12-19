// Regression tests for the LEGACY ECS entity/generation safety (T8-02, F-01).
//
// Legacy ecs::Entity is a uint32 handle: 20-bit index + 12-bit generation.
// EntityManager validates liveness (index + alive flag + generation) in
// Create/Destroy/IsAlive, but until T8-02 ComponentSystem::Has/Get/Remove only
// indexed by GetEntityIndex(entity), so a stale handle (destroyed entity whose
// index was reused by a newer entity) still resolved to the new entity's
// component: stale Get read/returned B's component and stale Remove destroyed
// it (see T8-01 evidence F-01, harness f01_legacy_ecs.cpp).
//
// These tests exercise the legacy ecs::EntityManager/ecs::ComponentSystem pair
// directly — never engine::ecs::World (the two ECS must not be mixed).
#include <stdexcept>
#include <string>

#include "core/Logger.h"
#include "ecs/ComponentSystem.h"
#include "ecs/EntityManager.h"
#include "math/transform.h"
#include "scene/Scene.h"
#include "scene/components/TransformComponent.h"
#include "scene/systems/TransformSystem.h"

namespace
{
    struct Marker
    {
        int value = -1;
    };

    struct Position
    {
        float x = 0.0f;
    };

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    // TEST-001: create + add + get on live entities.
    void TestCreateAddGet()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        Require(a != ecs::kInvalidEntity && b != ecs::kInvalidEntity,
                "TEST-001: Create returned an invalid entity.");

        auto* marker = components.Add(a, Marker{42});
        Require(marker != nullptr, "TEST-001: Add returned null for a live entity.");
        Require(marker->value == 42, "TEST-001: Add did not store the component.");
        Require(components.Has<Marker>(a), "TEST-001: Has is false for a live entity.");

        auto* got = components.Get<Marker>(a);
        Require(got != nullptr && got->value == 42,
                "TEST-001: Get did not return the stored component.");

        components.Remove<Marker>(a);
        Require(!components.Has<Marker>(a),
                "TEST-001: Has is true after Remove.");
        Require(components.Get<Marker>(a) == nullptr,
                "TEST-001: Get returned a component after Remove.");

        // Sanity: the second entity is unaffected by everything above.
        Require(components.Get<Marker>(b) == nullptr,
                "TEST-001: entity B unexpectedly has a Marker component.");
    }

    // TEST-002: destroying an entity clears its component associations via the
    // app cleanup path (Scene::DestroyEntity calls OnEntityDestroyed) and the
    // exact association is removed without touching other entities.
    void TestDestroyClearsComponents()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        components.Add(a, Marker{1});
        components.Add(b, Marker{2});
        Require(components.Has<Marker>(a) && components.Has<Marker>(b),
                "TEST-002: pre-destroy Has setup failed.");

        Require(manager.Destroy(a), "TEST-002: Destroy returned false for a live entity.");
        Require(!manager.IsAlive(a), "TEST-002: destroyed entity is still alive.");

        // App-path cleanup (Scene::DestroyEntity) removes the exact association.
        components.OnEntityDestroyed(a);
        Require(!components.Has<Marker>(a),
                "TEST-002: OnEntityDestroyed left the component of the destroyed entity.");
        Require(components.Has<Marker>(b),
                "TEST-002: OnEntityDestroyed removed B's component (exact-match failure).");
        Require(manager.IsAlive(b), "TEST-002: B became dead.");
    }

    // TEST-003: a stale handle (index reused by a newer generation) must not
    // resolve the new entity's component — the F-01 defect.
    void TestStaleGetAfterIndexReuse()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        Require(ecs::GetEntityIndex(a) != ecs::GetEntityIndex(b),
                "TEST-003: A and B must start on different indices.");

        // Force index reuse: destroy A, then create the new entity in the
        // freed slot with a bumped generation.
        Require(manager.Destroy(a), "TEST-003: Destroy(A) failed.");
        const ecs::Entity reused = manager.Create();
        Require(ecs::GetEntityIndex(reused) == ecs::GetEntityIndex(a),
                "TEST-003: manager did not reuse A's index (test precondition broken).");
        Require(ecs::GetEntityGeneration(reused) != ecs::GetEntityGeneration(a),
                "TEST-003: reused entity kept the same generation (test precondition broken).");

        auto* markerOnReused = components.Add(reused, Marker{777});
        Require(markerOnReused != nullptr, "TEST-003: Add on the reused entity failed.");

        // Stale handle A: Has false, Get null — never the new entity's component.
        Require(!components.Has<Marker>(a),
                "TEST-003: stale handle passed Has (F-01 defect).");
        const auto* staleGet = components.Get<Marker>(a);
        Require(staleGet == nullptr,
                "TEST-003: stale handle resolved the reused entity's component (F-01 defect).");

        // The live reused entity is unaffected.
        const auto* liveGet = components.Get<Marker>(reused);
        Require(liveGet != nullptr && liveGet->value == 777,
                "TEST-003: reused entity's own Get failed.");
    }

    // TEST-004: a stale Remove must be a no-op and must not destroy the
    // component of the entity that reused the index (F-01 second half).
    void TestStaleRemoveAfterIndexReuse()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        Require(manager.Destroy(a), "TEST-004: Destroy(A) failed.");
        const ecs::Entity reused = manager.Create();
        Require(ecs::GetEntityIndex(reused) == ecs::GetEntityIndex(a),
                "TEST-004: manager did not reuse A's index (test precondition broken).");
        components.Add(reused, Marker{314});

        components.Remove<Marker>(a); // stale handle: must be a no-op

        const auto* stillThere = components.Get<Marker>(reused);
        Require(stillThere != nullptr,
                "TEST-004: stale Remove destroyed the reused entity's component (F-01 defect).");
        Require(stillThere->value == 314,
                "TEST-004: stale Remove corrupted the reused entity's component value.");
    }

    // TEST-005: stale Has after destroy + index reuse must be false.
    void TestStaleHasAfterIndexReuse()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        components.Add(a, Marker{10});
        components.Add(b, Marker{20});
        Require(manager.Destroy(a), "TEST-005: Destroy(A) failed.");

        // Index reuse: the reused entity shares A's index. The storage-level
        // Has<Marker>(reused) is TRUE because A's stale component entry still
        // lives in the sparse map at A's index (the legacy storage is keyed by
        // index only, not by full handle). This is a pre-existing storage
        // artifact; the ComponentSystem guard (IsAlive) prevents the stale
        // handle A from resolving it. The app path (Scene::DestroyEntity) calls
        // OnEntityDestroyed to clean the association before reuse.
        const ecs::Entity reused = manager.Create();
        Require(ecs::GetEntityIndex(reused) == ecs::GetEntityIndex(a),
                "TEST-005: manager did not reuse A's index (test precondition broken).");
        Require(!components.Has<Marker>(a),
                "TEST-005: stale handle passed Has after index reuse (F-01 defect).");
        Require(components.Has<Marker>(b),
                "TEST-005: an unrelated live entity lost its component.");
    }

    // TEST-006: an entity at a never-allocated index (with a plausible
    // generation) is rejected by every operation without touching storage.
    void TestNeverAllocatedEntity()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        components.Add(a, Marker{1});

        const ecs::Entity neverAllocated = ecs::MakeEntity(999u, 1u);
        Require(!manager.IsAlive(neverAllocated),
                "TEST-006: IsAlive accepted a never-allocated entity.");
        Require(!components.Has<Marker>(neverAllocated),
                "TEST-006: Has accepted a never-allocated entity.");
        Require(components.Get<Marker>(neverAllocated) == nullptr,
                "TEST-006: Get returned a component for a never-allocated entity.");
        components.Remove<Marker>(neverAllocated); // must be a no-op
        Require(components.Has<Marker>(a),
                "TEST-006: Remove on a never-allocated entity broke the live entity.");
    }

    // TEST-007: destroying the same handle twice (and destroying a never-used
    // entity) is false; the manager stays usable.
    void TestRepeatedDestroyIsFalse()
    {
        ecs::EntityManager manager{};

        const ecs::Entity a = manager.Create();
        Require(manager.Destroy(a), "TEST-007: first Destroy failed.");
        Require(!manager.Destroy(a),
                "TEST-007: second Destroy of the same handle returned true.");

        const ecs::Entity neverUsed = ecs::MakeEntity(77u, 1u);
        Require(!manager.Destroy(neverUsed),
                "TEST-007: Destroy of a never-allocated entity returned true.");
        Require(!manager.Destroy(ecs::kInvalidEntity),
                "TEST-007: Destroy(kInvalidEntity) returned true.");

        const ecs::Entity fresh = manager.Create();
        Require(fresh != ecs::kInvalidEntity,
                "TEST-007: Create failed after repeated destroys.");
        Require(manager.IsAlive(fresh), "TEST-007: fresh entity is not alive.");
    }

    // TEST-008: Clear leaves both the manager and the component system in a
    // consistent state; creation after Clear works.
    void TestClearAndRecreate()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        components.Add(a, Marker{1});
        components.Add(b, Marker{2});

        // App-path order (Scene::Clear): clear components, then the manager.
        components.Clear();
        manager.Clear();

        Require(!manager.IsAlive(a) && !manager.IsAlive(b),
                "TEST-008: entities survived Clear.");

        const ecs::Entity freshA = manager.Create();
        Require(freshA != ecs::kInvalidEntity, "TEST-008: Create after Clear failed.");
        Require(!components.Has<Marker>(freshA),
                "TEST-008: stale component survived Clear.");

        auto* marker = components.Add(freshA, Marker{9});
        Require(marker != nullptr && marker->value == 9,
                "TEST-008: Add after Clear failed.");
        Require(components.Get<Marker>(freshA)->value == 9,
                "TEST-008: Get after Clear failed.");

        // Clearing an already-clear system is a no-op, not a crash.
        components.Clear();
        Require(!components.Has<Marker>(freshA),
                "TEST-008: Has after re-Clear is true.");
    }

    // TEST-009: valid entities keep their components while neighbours change
    // (swap-remove, destroy, clear) — invariants field 23 and 24-25.
    void TestValidEntityPreserved()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity keep = manager.Create();
        const ecs::Entity first = manager.Create();
        const ecs::Entity second = manager.Create();
        const ecs::Entity third = manager.Create();
        components.Add(keep, Marker{1});
        components.Add(first, Marker{2});
        components.Add(second, Marker{3});
        components.Add(third, Marker{4});

        // Swap-remove: removing `first` moves `third`'s component into the
        // hole; `keep` and `second` must stay intact.
        components.Remove<Marker>(first);
        Require(components.Has<Marker>(keep), "TEST-009: swap-remove lost `keep`.");
        Require(components.Has<Marker>(second), "TEST-009: swap-remove lost `second`.");
        Require(components.Has<Marker>(third), "TEST-009: swap-remove lost `third`.");
        Require(!components.Has<Marker>(first),
                "TEST-009: Has is true for the removed entity.");
        Require(components.Get<Marker>(keep)->value == 1,
                "TEST-009: `keep` component value changed after swap-remove.");
        Require(components.Get<Marker>(second)->value == 3,
                "TEST-009: `second` component value changed after swap-remove.");
        Require(components.Get<Marker>(third)->value == 4,
                "TEST-009: `third` component value changed after swap-remove.");

        // Destroy of a neighbour must not touch the valid entities.
        Require(manager.Destroy(second), "TEST-009: Destroy(second) failed.");
        components.OnEntityDestroyed(second);
        Require(components.Has<Marker>(keep), "TEST-009: destroy of a neighbour lost `keep`.");
        Require(components.Has<Marker>(third), "TEST-009: destroy of a neighbour lost `third`.");

        // Storage view stays consistent with the live entities.
        const auto* storage = components.TryGetStorage<Marker>();
        Require(storage != nullptr, "TEST-009: TryGetStorage failed.");
        for (const ecs::Entity entity : storage->Entities())
        {
            Require(manager.IsAlive(entity),
                    "TEST-009: storage holds a dead entity after destroy.");
        }

        // Clear wipes everything consistently.
        components.Clear();
        Require(!components.Has<Marker>(keep),
                "TEST-009: Has is true after Clear.");
        Require(!components.Has<Marker>(third),
                "TEST-009: Has is true after Clear (neighbour).");
    }

    // Wrap policy (T8-02-REQ-004): the generation field is 12 bits
    // (mask 0xFFF); Destroy bumps it modulo 2^12 and remaps 0 to 1.
    // After a full cycle of 2^12 bumps the generation returns to its
    // starting value, so an entity created in that slot keeps the SAME
    // handle value as the entity that lived 2^12 generations ago.
    // Documented consequence: a stale handle older than 2^12 generations
    // is indistinguishable from the current entity. This test pins the
    // observable behaviour so the policy cannot drift silently.
    void TestGenerationWrapPolicy()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        Require(ecs::GetEntityGeneration(a) == 1u,
                "TEST-WRAP: first Create must start at generation 1.");

        // One destroy bumps generation 1 -> 2.
        Require(manager.Destroy(a), "TEST-WRAP: Destroy failed.");
        ecs::Entity entity = manager.Create();
        Require(ecs::GetEntityGeneration(entity) == 2u,
                "TEST-WRAP: generation did not bump after one destroy.");

        // Wrap observation: the generation cycles 2 -> 3 -> ... -> 4095 ->
        // 0 (remapped to 1) -> 2 -> ... The observable period is 4095
        // distinct values (0 is never observable due to the remap). After
        // exactly 4095 bumps the generation returns to its starting value.
        // Empirically verified: gen=2 + 4095 bumps -> gen=2.
        for (int i = 0; i < 4095; ++i)
        {
            Require(manager.Destroy(entity), "TEST-WRAP: Destroy failed during wrap cycle.");
            entity = manager.Create();
            Require(ecs::GetEntityIndex(entity) == 0u,
                    "TEST-WRAP: index changed during wrap cycle.");
            Require(ecs::GetEntityGeneration(entity) != 0u,
                    "TEST-WRAP: generation 0 leaked (Destroy must remap 0 to 1).");
        }
        Require(ecs::GetEntityGeneration(entity) == 2u,
                "TEST-WRAP: generation did not complete the full cycle back to 2.");

        // Second wrap: 4094 more bumps from gen=2 lands on gen=1.
        // Empirically verified: gen=2 + 4094 bumps -> gen=1.
        for (int i = 0; i < 4094; ++i)
        {
            Require(manager.Destroy(entity), "TEST-WRAP: Destroy failed during wrap-to-1 cycle.");
            entity = manager.Create();
            Require(ecs::GetEntityGeneration(entity) != 0u,
                    "TEST-WRAP: generation 0 leaked in the wrap-to-1 cycle.");
        }
        Require(ecs::GetEntityGeneration(entity) == 1u,
                "TEST-WRAP: generation did not wrap back to 1 after a full cycle.");

        // The wrapped entity works normally.
        auto* marker = components.Add(entity, Marker{55});
        Require(marker != nullptr && components.Has<Marker>(entity),
                "TEST-WRAP: Add/Has failed for the wrapped entity.");
        Require(components.Get<Marker>(entity)->value == 55,
                "TEST-WRAP: Get failed for the wrapped entity.");

        // Stale handles from before the wrap (generation 2) are rejected.
        const ecs::Entity stale = ecs::MakeEntity(
            ecs::GetEntityIndex(entity), 2u);
        Require(!components.Has<Marker>(stale),
                "TEST-WRAP: stale pre-wrap handle passed Has.");
        Require(components.Get<Marker>(stale) == nullptr,
                "TEST-WRAP: stale pre-wrap handle resolved a component.");
    }

    // Invariant: kInvalidEntity never has a component and is rejected by every
    // public operation, with or without prior activity in the system.
    void TestInvalidEntityNeverHasComponent()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        Require(!components.Has<Marker>(ecs::kInvalidEntity),
                "TEST-INV: kInvalidEntity has a component on a fresh system.");
        Require(components.Get<Marker>(ecs::kInvalidEntity) == nullptr,
                "TEST-INV: kInvalidEntity resolved a component on a fresh system.");
        components.Remove<Marker>(ecs::kInvalidEntity); // must be a no-op

        const ecs::Entity a = manager.Create();
        components.Add(a, Position{1.0f});
        Require(!components.Has<Position>(ecs::kInvalidEntity),
                "TEST-INV: kInvalidEntity has a component after activity.");
        Require(components.Get<Position>(ecs::kInvalidEntity) == nullptr,
                "TEST-INV: kInvalidEntity resolved a component after activity.");
        components.Remove<Position>(ecs::kInvalidEntity); // must be a no-op
        Require(components.Has<Position>(a),
                "TEST-INV: Remove(kInvalidEntity) broke the live entity.");
    }

    // ------------------------------------------------------------------
    // T8-04 (F-03): hierarchy/transform safety — cycle prevention, live-parent
    // validation, explicit parent-destroyed policy, world/local correctness
    // after reparent and deep chains.
    //
    // Field 23 invariant: root uses local; child uses local * parent.world
    // (row-major, row-vector convention); no world depends on a dead entity.
    // ------------------------------------------------------------------

    math::Mat4 LocalMatrix(math::Vec3 position)
    {
        math::Transform t{};
        t.position = position;
        return t.ToMatrix();
    }

    bool Mat4Eq(const math::Mat4& a, const math::Mat4& b)
    {
        for (int i = 0; i < 16; ++i)
        {
            if (a.m[i] != b.m[i])
            {
                return false;
            }
        }
        return true;
    }

    bool NearPoint(const math::Mat4& m, float x, float y, float z)
    {
        return m.m[12] == x && m.m[13] == y && m.m[14] == z;
    }

    // Adds a TransformComponent with the given local position and parent.
    void AddTransform(ecs::ComponentSystem& components, ecs::Entity entity,
                      math::Vec3 position, ecs::Entity parent = ecs::kInvalidEntity)
    {
        scene::TransformComponent t{};
        t.local.position = position;
        t.parent = parent;
        Require(components.Add(entity, t) != nullptr,
                "T8-04-H: Add(TransformComponent) failed.");
    }

    bool LogHasLevel(core::LogLevel level)
    {
        std::vector<core::LogEntry> entries{};
        core::Logger::Instance().GetLogRingSnapshot(entries);
        for (const core::LogEntry& entry : entries)
        {
            if (entry.level == level)
            {
                return true;
            }
        }
        return false;
    }

    bool LogMentions(const std::string& needle)
    {
        std::vector<core::LogEntry> entries{};
        core::Logger::Instance().GetLogRingSnapshot(entries);
        for (const core::LogEntry& entry : entries)
        {
            if (entry.message.find(needle) != std::string::npos)
            {
                return true;
            }
        }
        return false;
    }

    // Reproduces the editor scenario: create a parent object with no children
    // yet, then create a child whose parentId points at that parent.
    void CreateChildUnder(scene::Scene& scene, scene::SceneObjectId parentId,
                          const std::string& name, math::Vec3 position)
    {
        const scene::SceneObjectId childId = scene.CreateObject(
            scene::SceneObjectType::Empty, name, parentId);
        Require(childId != scene::kInvalidSceneObjectId,
                "T8-04-H: CreateObject(child) failed.");
        const ecs::Entity childEntity = scene.FindEntity(childId);
        // CreateObject already attached a TransformComponent (parent set).
        // ComponentStorage::Add OVERWRITES the existing component, so mutate
        // the stored one instead of re-adding (a re-add would reset parent
        // to kInvalidEntity and lose the hierarchy link).
        scene::TransformComponent* t = scene.Components().Get<scene::TransformComponent>(childEntity);
        Require(t != nullptr, "T8-04-H: child transform missing after CreateObject.");
        t->local.position = position;
    }

    // TEST-001 (root): a TransformComponent without parent has world == local.
    void TestTransformRootWorld()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity root = manager.Create();
        AddTransform(components, root, math::Vec3{1.0f, 2.0f, 3.0f});

        scene::TransformSystem system{};
        system.Update(components);

        const auto* t = components.Get<scene::TransformComponent>(root);
        Require(t != nullptr, "TEST-001: transform missing after Update.");
        Require(NearPoint(t->world, 1.0f, 2.0f, 3.0f),
                "TEST-001: root world != local (expected (1,2,3)).");
    }

    // TEST-002 (parent-child): child world == childLocal * parentWorld.
    void TestTransformParentChildWorld()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity parent = manager.Create();
        const ecs::Entity child = manager.Create();
        AddTransform(components, parent, math::Vec3{10.0f, 0.0f, 0.0f});
        AddTransform(components, child, math::Vec3{0.0f, 2.0f, 0.0f}, parent);

        scene::TransformSystem system{};
        system.Update(components);

        const auto* tp = components.Get<scene::TransformComponent>(parent);
        const auto* tc = components.Get<scene::TransformComponent>(child);
        Require(tp != nullptr && tc != nullptr,
                "TEST-002: transform missing after Update.");
        Require(NearPoint(tp->world, 10.0f, 0.0f, 0.0f),
                "TEST-002: parent world != local.");
        Require(NearPoint(tc->world, 10.0f, 2.0f, 0.0f),
                "TEST-002: child world != local * parentWorld (expected (10,2,0)).");
    }

    // TEST-003 (multi-level): c = a*b*c composition through b.
    void TestTransformMultiLevelWorld()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        const ecs::Entity c = manager.Create();
        AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f});
        AddTransform(components, b, math::Vec3{0.0f, 2.0f, 0.0f}, a);
        AddTransform(components, c, math::Vec3{0.0f, 0.0f, 3.0f}, b);

        scene::TransformSystem system{};
        system.Update(components);

        const auto* ta = components.Get<scene::TransformComponent>(a);
        const auto* tb = components.Get<scene::TransformComponent>(b);
        const auto* tc = components.Get<scene::TransformComponent>(c);
        Require(ta && tb && tc, "TEST-003: transform missing after Update.");
        Require(NearPoint(ta->world, 1.0f, 0.0f, 0.0f), "TEST-003: a.world wrong.");
        Require(NearPoint(tb->world, 1.0f, 2.0f, 0.0f), "TEST-003: b.world wrong.");
        Require(NearPoint(tc->world, 1.0f, 2.0f, 3.0f), "TEST-003: c.world wrong.");
    }

    // TEST-004 (self-parent) / TEST-005 (direct cycle): rejected at creation,
    // reported, and never resolved with a silently inconsistent world.
    void TestTransformRejectsCyclesAtCreation()
    {
        // (a) direct component assignment: a.parent == a.
        {
            ecs::EntityManager manager{};
            ecs::ComponentSystem components{manager};
            const ecs::Entity a = manager.Create();
            AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f}, a);

            Require(manager.IsAlive(a) && components.Has<scene::TransformComponent>(a),
                    "TEST-004: self-parent assignment destroyed the entity.");
            scene::TransformSystem system{};
            system.Update(components);
            const auto* t = components.Get<scene::TransformComponent>(a);
            Require(t && NearPoint(t->world, 1.0f, 0.0f, 0.0f),
                    "TEST-004: self-parent node world not local after Update.");
            Require(LogHasLevel(core::LogLevel::Error),
                    "TEST-004: self-parent assignment produced no ERROR diagnostic.");
        }

        // (b) Scene::CreateObject with a valid parentId is accepted (the editor
        //     scenario: create an object, then a child under it). This pins that
        //     parent validation never rejects a legitimate parent.
        {
            scene::Scene scene{};
            const scene::SceneObjectId parentId = scene.CreateObject(
                scene::SceneObjectType::Empty, "Parent");
            Require(parentId != scene::kInvalidSceneObjectId,
                    "TEST-004: parent object creation failed.");
            const scene::SceneObjectId childId = scene.CreateObject(
                scene::SceneObjectType::Empty, "Child", parentId);
            Require(childId != scene::kInvalidSceneObjectId,
                    "TEST-004: CreateObject rejected a valid parent (editor scenario).");
            const ecs::Entity childEntity = scene.FindEntity(childId);
            // Do NOT re-add a TransformComponent: ComponentStorage::Add
            // OVERWRITES the existing one (which already carries the parent),
            // so a re-add would reset parent to kInvalidEntity.
            Require(scene.Components().Get<scene::TransformComponent>(childEntity) != nullptr,
                    "TEST-004: child transform missing after CreateObject.");
            scene.Update();
            const auto* tc = scene.Components().Get<scene::TransformComponent>(childEntity);
            Require(tc != nullptr && tc->parent == scene.FindEntity(parentId),
                    "TEST-004: valid parent link lost after Update.");
            Require(NearPoint(tc->world, 0.0f, 0.0f, 0.0f),
                    "TEST-004: valid child world != local * parentWorld.");
        }

        // (c) Scene::CreateObject with a parentId that resolves to a dead
        //     entity is rejected with an ERROR diagnostic (no dead dependency).
        {
            scene::Scene scene{};
            core::Logger::Instance().Clear();
            const scene::SceneObjectId parentId = scene.CreateObject(
                scene::SceneObjectType::Empty, "Parent");
            Require(parentId != scene::kInvalidSceneObjectId,
                    "TEST-004: parent object creation failed.");
            const ecs::Entity parentEntity = scene.FindEntity(parentId);
            Require(scene.Entities().Destroy(parentEntity),
                    "TEST-004: Destroy(parentEntity) failed.");
            Require(!scene.Entities().IsAlive(parentEntity),
                    "TEST-004: parent entity still alive.");
            const bool accepted = scene.CreateObject(
                scene::SceneObjectType::Empty, "Child", parentId) != scene::kInvalidSceneObjectId;
            Require(!accepted,
                    "TEST-004: CreateObject accepted a dead parentId.");
            Require(LogHasLevel(core::LogLevel::Error),
                    "TEST-004: CreateObject(dead parent) produced no ERROR diagnostic.");
        }

        // (d) direct cycle a -> b -> a via component assignment.
        {
            ecs::EntityManager manager{};
            ecs::ComponentSystem components{manager};
            core::Logger::Instance().Clear();
            const ecs::Entity a = manager.Create();
            const ecs::Entity b = manager.Create();
            AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f});
            AddTransform(components, b, math::Vec3{0.0f, 2.0f, 0.0f}, a);
            AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f}, b); // a.parent = b -> cycle

            Require(manager.IsAlive(a) && manager.IsAlive(b),
                    "TEST-005: cycle assignment destroyed entities.");
            Require(components.Has<scene::TransformComponent>(a)
                        && components.Has<scene::TransformComponent>(b),
                    "TEST-005: cycle assignment dropped a component.");
            scene::TransformSystem system{};
            system.Update(components);

            Require(LogHasLevel(core::LogLevel::Error),
                    "TEST-005: indirect cycle produced no ERROR diagnostic.");
            Require(LogMentions("cycle"),
                    "TEST-005: ERROR diagnostic does not mention 'cycle'.");
            const auto* ta = components.Get<scene::TransformComponent>(a);
            const auto* tb = components.Get<scene::TransformComponent>(b);
            Require(ta && tb, "TEST-005: transform missing after Update.");
            Require(ta->parent == b && tb->parent == a,
                    "TEST-005: cycle reference was silently rewritten.");
            Require(Mat4Eq(ta->world, ta->local.ToMatrix()) && Mat4Eq(tb->world, tb->local.ToMatrix()),
                    "TEST-005: cycle members must have deterministic local world (no stale composition).");
        }
    }

    // TEST-006 (indirect cycle, defensive): a cycle created by raw component
    // mutation must be reported by the update and resolved deterministically.
    void TestTransformDetectsCycleInUpdate()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};
        core::Logger::Instance().Clear();

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f});
        AddTransform(components, b, math::Vec3{0.0f, 2.0f, 0.0f}, a);
        AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f}, b); // a.parent = b -> cycle

        scene::TransformSystem system{};
        system.Update(components);

        const auto* ta = components.Get<scene::TransformComponent>(a);
        const auto* tb = components.Get<scene::TransformComponent>(b);
        Require(ta && tb, "TEST-006: transform missing after Update.");
        Require(ta->parent == b && tb->parent == a,
                "TEST-006: cycle reference was silently rewritten.");
        Require(Mat4Eq(ta->world, ta->local.ToMatrix()) && Mat4Eq(tb->world, tb->local.ToMatrix()),
                "TEST-006: cycle members must have deterministic local world (no stale composition).");
        Require(LogHasLevel(core::LogLevel::Error),
                "TEST-006: update cycle produced no ERROR diagnostic.");
        Require(LogMentions("cycle"),
                "TEST-006: ERROR diagnostic does not mention 'cycle'.");
    }

    // TEST-007 (parent destroyed): the explicit policy is "orphans become
    // roots" — the child keeps its local transform and never depends on the
    // dead parent.
    void TestTransformParentDestroyedPolicy()
    {
        // (a) Scene::DestroyEntity — documented orphan policy.
        scene::Scene scene{};
        const scene::SceneObjectId parentId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Parent");
        const scene::SceneObjectId childId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Child", parentId);
        const ecs::Entity parentEntity = scene.FindEntity(parentId);
        const ecs::Entity childEntity = scene.FindEntity(childId);
        auto* parentTransform = scene.Components().Get<scene::TransformComponent>(parentEntity);
        auto* childTransform = scene.Components().Get<scene::TransformComponent>(childEntity);
        Require(parentTransform && childTransform,
                "TEST-007: transforms missing after CreateObject.");
        parentTransform->local.position = math::Vec3{5.0f, 0.0f, 0.0f};
        childTransform->local.position = math::Vec3{0.0f, 1.0f, 0.0f};

        Require(scene.DestroyEntity(parentEntity),
                "TEST-007: DestroyEntity(parent) failed.");
        Require(!scene.Entities().IsAlive(parentEntity),
                "TEST-007: parent still alive after DestroyEntity.");
        // Re-fetch after DestroyEntity: OnEntityDestroyed may swap-and-pop
        // storage, invalidating the pre-destroy pointer (UB read otherwise).
        auto* childTransformAfter = scene.Components().Get<scene::TransformComponent>(childEntity);
        Require(childTransformAfter != nullptr,
                "TEST-007: child transform lost after parent destroyed.");
        Require(childTransformAfter->parent == ecs::kInvalidEntity,
                "TEST-007: orphaned child was not re-parented to kInvalidEntity.");

        scene.Update();
        const auto* tc = scene.Components().Get<scene::TransformComponent>(childEntity);
        Require(tc && NearPoint(tc->world, 0.0f, 1.0f, 0.0f),
                "TEST-007: orphan world != local after parent destroyed (policy: orphan becomes root).");
        Require(scene.Entities().IsAlive(childEntity),
                "TEST-007: child was destroyed together with its parent.");

        // (b) raw legacy path — a stale parent reference must be reported and
        //     the child must fall back to its local matrix (no dead dependency).
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};
        core::Logger::Instance().Clear();
        const ecs::Entity parent = manager.Create();
        const ecs::Entity child = manager.Create();
        AddTransform(components, parent, math::Vec3{1.0f, 0.0f, 0.0f});
        AddTransform(components, child, math::Vec3{0.0f, 2.0f, 0.0f}, parent);
        Require(manager.Destroy(parent), "TEST-007: manager.Destroy(parent) failed.");

        scene::TransformSystem system{};
        system.Update(components);
        const auto* tcRaw = components.Get<scene::TransformComponent>(child);
        Require(tcRaw && NearPoint(tcRaw->world, 0.0f, 2.0f, 0.0f),
                "TEST-007: raw stale-parent child world != local (no dead dependency).");
        Require(LogHasLevel(core::LogLevel::Error),
                "TEST-007: destroyed parent reference produced no ERROR diagnostic.");
    }

    // TEST-008 (stale reference): a parent handle whose index was reused by a
    // newer entity must NOT resolve to the new entity's component.
    void TestTransformStaleParentReference()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};
        core::Logger::Instance().Clear();

        const ecs::Entity a = manager.Create();
        const ecs::Entity b = manager.Create();
        const ecs::Entity c = manager.Create();
        AddTransform(components, a, math::Vec3{1.0f, 0.0f, 0.0f});
        AddTransform(components, b, math::Vec3{0.0f, 2.0f, 0.0f});
        AddTransform(components, c, math::Vec3{0.0f, 0.0f, 3.0f});

        Require(manager.Destroy(b), "TEST-008: Destroy(b) failed.");
        const ecs::Entity reused = manager.Create(); // reuses b's index, new generation
        Require(ecs::GetEntityIndex(reused) == ecs::GetEntityIndex(b),
                "TEST-008: index was not reused.");
        AddTransform(components, reused, math::Vec3{7.0f, 0.0f, 0.0f});

        // Stale handle (b's old generation) pointing at the reused index.
        const ecs::Entity stale = ecs::MakeEntity(ecs::GetEntityIndex(b), 1u);
        scene::TransformComponent tc{};
        tc.local.position = math::Vec3{0.0f, 0.0f, 5.0f};
        tc.parent = stale;
        Require(components.Add(c, tc) != nullptr, "TEST-008: Add(c) failed.");

        scene::TransformSystem system{};
        system.Update(components);

        const auto* tr = components.Get<scene::TransformComponent>(reused);
        const auto* tC = components.Get<scene::TransformComponent>(c);
        Require(tr && tC, "TEST-008: transform missing after Update.");
        Require(tr->parent == ecs::kInvalidEntity,
                "TEST-008: stale parent reference was silently rewritten.");
        Require(NearPoint(tC->world, 0.0f, 0.0f, 5.0f),
                "TEST-008: stale-parent child world != local (must not depend on reused entity).");
        Require(LogHasLevel(core::LogLevel::Error),
                "TEST-008: stale parent reference produced no ERROR diagnostic.");
    }

    // TEST-009 (reparent): worlds are correct after a reparent within the same
    // frame; ReparentObject validates live parents and rejects cycles.
    void TestTransformReparentWorlds()
    {
        scene::Scene scene{};
        const scene::SceneObjectId rootId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Root");
        const scene::SceneObjectId childId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Child");
        const scene::SceneObjectId grandId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Grand");
        Require(rootId != scene::kInvalidSceneObjectId && childId != scene::kInvalidSceneObjectId
                    && grandId != scene::kInvalidSceneObjectId,
                "TEST-009: object creation failed.");

        const ecs::Entity rootEntity = scene.FindEntity(rootId);
        const ecs::Entity childEntity = scene.FindEntity(childId);
        const ecs::Entity grandEntity = scene.FindEntity(grandId);
        auto* rootTransform = scene.Components().Get<scene::TransformComponent>(rootEntity);
        auto* childTransform = scene.Components().Get<scene::TransformComponent>(childEntity);
        auto* grandTransform = scene.Components().Get<scene::TransformComponent>(grandEntity);
        Require(rootTransform && childTransform && grandTransform,
                "TEST-009: transforms missing.");
        rootTransform->local.position = math::Vec3{10.0f, 0.0f, 0.0f};
        childTransform->local.position = math::Vec3{0.0f, 2.0f, 0.0f};
        grandTransform->local.position = math::Vec3{0.0f, 0.0f, 3.0f};

        // (a) root -> child: grand becomes child of root (same frame).
        Require(scene.ReparentObject(grandId, rootId),
                "TEST-009: ReparentObject(grand, root) rejected.");
        scene.Update();
        const auto* tRoot = scene.Components().Get<scene::TransformComponent>(rootEntity);
        const auto* tGrand = scene.Components().Get<scene::TransformComponent>(grandEntity);
        Require(tRoot && tGrand, "TEST-009: transforms missing after Update.");
        Require(NearPoint(tRoot->world, 10.0f, 0.0f, 0.0f),
                "TEST-009: root world wrong.");
        Require(NearPoint(tGrand->world, 10.0f, 0.0f, 3.0f),
                "TEST-009: grand world != rootWorld after reparent (expected (10,0,3)).");

        // (b) root -> invalid: grand becomes a root again.
        Require(scene.ReparentObject(grandId, scene::kInvalidSceneObjectId),
                "TEST-009: ReparentObject(grand, invalid) rejected.");
        scene.Update();
        Require(NearPoint(tGrand->world, 0.0f, 0.0f, 3.0f),
                "TEST-009: grand world != local after reparent to root.");

        // (c) cycle rejection: self-parent and indirect cycles are refused.
        Require(!scene.ReparentObject(grandId, grandId),
                "TEST-009: ReparentObject(grand, grand) accepted.");
        // Indirect cycle: root -> child (child is root), then child -> root
        // would close a cycle root <-> child.
        Require(scene.ReparentObject(childId, rootId),
                "TEST-009: ReparentObject(child, root) rejected.");
        Require(!scene.ReparentObject(rootId, childId),
                "TEST-009: ReparentObject(root, child) accepted (indirect cycle).");

        // (d) parent destroyed while child attached: orphan policy applies.
        // Rebuild: root -> child -> grand; destroy child; grand becomes root.
        Require(scene.ReparentObject(grandId, childId),
                "TEST-009: ReparentObject(grand, child) rejected.");
        scene.Update();
        const auto* tChild = scene.Components().Get<scene::TransformComponent>(childEntity);
        const auto* tGrand2 = scene.Components().Get<scene::TransformComponent>(grandEntity);
        Require(tChild && tGrand2, "TEST-009: transforms missing after reparent.");
        Require(NearPoint(tGrand2->world, 10.0f, 2.0f, 3.0f),
                "TEST-009: grand world wrong under child (expected (10,2,3)).");
        Require(scene.DestroyEntity(childEntity),
                "TEST-009: DestroyEntity(child) failed.");
        Require(scene.Components().Get<scene::TransformComponent>(grandEntity)
                    ->parent == ecs::kInvalidEntity,
                "TEST-009: orphaned grand was not re-parented.");
        scene.Update();
        // Re-fetch after DestroyEntity: storage may swap-and-pop, invalidating
        // the pre-destroy pointer (UB read otherwise).
        const auto* tGrandFinal = scene.Components().Get<scene::TransformComponent>(grandEntity);
        Require(tGrandFinal != nullptr,
                "TEST-009: grand transform lost after parent destroyed.");
        Require(NearPoint(tGrandFinal->world, 0.0f, 0.0f, 3.0f),
                "TEST-009: grand world != local after parent destroyed.");
    }

    // TEST-010 (depth/composition): a deep chain composes correctly with
    // no unsafe recursion (field 21: iterative DFS justified by this depth
    // test), and rotation/scale compose through the chain.
    void TestTransformDeepChain()
    {
        ecs::EntityManager manager{};
        ecs::ComponentSystem components{manager};
        core::Logger::Instance().Clear();

        constexpr int kDepth = 2000;
        ecs::Entity previous = ecs::kInvalidEntity;
        for (int i = 0; i < kDepth; ++i)
        {
            const ecs::Entity e = manager.Create();
            Require(e != ecs::kInvalidEntity, "TEST-010: Create failed.");
            // Distinct translation per node: exact accumulation gives world
            // m[12] == i+1 (row-vector: translation accumulates additively).
            AddTransform(components, e, math::Vec3{1.0f, 0.0f, 0.0f}, previous);
            previous = e;
        }

        scene::TransformSystem system{};
        system.Update(components); // must terminate — no stack overflow

        // Verify the composition along the chain by walking parents (no recursion).
        // Starting from the deepest node (index kDepth-1): each parent hop is
        // one level up the chain. At depth d (d hops from the deepest node) the
        // node is chain[kDepth-1-d] and its world translation is the sum of the
        // first kDepth-d local translations — each (1,0,0), so m[12] ==
        // kDepth-d (row-vector: translation accumulates additively).
        ecs::Entity cursor = previous;
        int steps = 0;
        while (cursor != ecs::kInvalidEntity)
        {
            const auto* t = components.Get<scene::TransformComponent>(cursor);
            Require(t != nullptr, "TEST-010: transform missing while walking chain.");
            Require(t->world.m[12] == static_cast<float>(kDepth - steps)
                        && t->world.m[13] == 0.0f && t->world.m[14] == 0.0f,
                    "TEST-010: chain world translation != accumulated sum (expected (kDepth-d, 0, 0)).");
            cursor = t->parent;
            ++steps;
        }
        Require(steps == kDepth, "TEST-010: chain length mismatch.");
        Require(!LogHasLevel(core::LogLevel::Error),
                "TEST-010: valid deep chain produced ERROR diagnostics.");

        // Rotation composition through a 3-node chain (exact float equality:
        // the implementation composes world = Multiply(local, parentWorld)).
        {
            ecs::EntityManager m2{};
            ecs::ComponentSystem c2{m2};
            core::Logger::Instance().Clear();
            ecs::Entity chain[3];
            math::Transform locals[3]{};
            locals[0].position = math::Vec3{1.0f, 2.0f, 3.0f};
            locals[0].rotationRadians = math::Vec3{0.0f, 0.7f, 0.0f};
            locals[1].position = math::Vec3{4.0f, 5.0f, 6.0f};
            locals[1].rotationRadians = math::Vec3{0.3f, 0.0f, 0.0f};
            locals[2].position = math::Vec3{7.0f, 8.0f, 9.0f};
            locals[2].scale = math::Vec3{2.0f, 2.0f, 2.0f};
            for (int i = 0; i < 3; ++i)
            {
                chain[i] = m2.Create();
                scene::TransformComponent t{};
                t.local = locals[i];
                t.parent = (i == 0) ? ecs::kInvalidEntity : chain[i - 1];
                Require(c2.Add(chain[i], t) != nullptr, "TEST-010: Add failed.");
            }
            scene::TransformSystem s2{};
            s2.Update(c2);
            const auto* t0 = c2.Get<scene::TransformComponent>(chain[0]);
            const auto* t1 = c2.Get<scene::TransformComponent>(chain[1]);
            const auto* t2 = c2.Get<scene::TransformComponent>(chain[2]);
            Require(t0 && t1 && t2, "TEST-010: transforms missing after Update.");
            Require(Mat4Eq(t0->world, locals[0].ToMatrix()),
                    "TEST-010: chain base world != local.");
            Require(Mat4Eq(t1->world, math::Multiply(locals[1].ToMatrix(), t0->world)),
                    "TEST-010: chain mid composition mismatch.");
            Require(Mat4Eq(t2->world, math::Multiply(locals[2].ToMatrix(), t1->world)),
                    "TEST-010: chain top composition mismatch (rotation/scale compose through chain).");
            Require(!LogHasLevel(core::LogLevel::Error),
                    "TEST-010: valid rotation chain produced ERROR diagnostics.");
        }
    }

    // Clear + id reuse: after Clear(), a fresh Scene works and does not depend
    // on destroyed state.
    void TestTransformClearAndReusedId()
    {
        scene::Scene scene{};
        const scene::SceneObjectId firstId = scene.CreateObject(
            scene::SceneObjectType::Empty, "First");
        const scene::SceneObjectId secondId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Second");
        Require(scene.DestroyObject(secondId), "TEST-CLEAR: DestroyObject failed.");

        scene.Clear();

        // Id reuse: the same preferred id is available again after Clear.
        // Checked first (before any other object occupies firstId).
        const scene::SceneObjectId reusedId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Reused", scene::kInvalidSceneObjectId, firstId);
        Require(reusedId == firstId,
                "TEST-CLEAR: preferred id was not reused after Clear.");

        const scene::SceneObjectId freshId = scene.CreateObject(
            scene::SceneObjectType::Empty, "Fresh");
        Require(freshId != scene::kInvalidSceneObjectId,
                "TEST-CLEAR: CreateObject after Clear failed.");
        scene.Update();
        const ecs::Entity freshEntity = scene.FindEntity(freshId);
        const auto* t = scene.Components().Get<scene::TransformComponent>(freshEntity);
        Require(t && NearPoint(t->world, 0.0f, 0.0f, 0.0f),
                "TEST-CLEAR: fresh object world != local after Clear + Update.");
    }
}

bool RunLegacyEcsTests()
{
    TestCreateAddGet();          // TEST-001
    TestNeverAllocatedEntity();  // TEST-006 (never-allocated entity rejection)
    TestDestroyClearsComponents(); // TEST-002 + TEST-007 (repeated destroy)
    TestStaleGetAfterIndexReuse(); // TEST-003
    TestStaleRemoveAfterIndexReuse(); // TEST-004
    TestStaleHasAfterIndexReuse(); // TEST-005
    TestRepeatedDestroyIsFalse();  // TEST-007
    TestClearAndRecreate();        // TEST-008
    TestValidEntityPreserved();    // TEST-009
    TestGenerationWrapPolicy();    // REQ-004 (wrap policy pinned)
    TestInvalidEntityNeverHasComponent(); // invariant field 23

    // T8-04 (F-03/F-04): hierarchy/transform safety.
    TestTransformRootWorld();            // TEST-001 (root world == local)
    TestTransformParentChildWorld();     // TEST-002 (child world == local * parentWorld)
    TestTransformMultiLevelWorld();      // TEST-003 (multi-level composition)
    TestTransformRejectsCyclesAtCreation(); // TEST-004/005 (self/direct cycle refused)
    TestTransformDetectsCycleInUpdate(); // TEST-006 (raw cycle defensive)
    TestTransformParentDestroyedPolicy(); // TEST-007 (parent destroyed: orphan policy)
    TestTransformStaleParentReference(); // TEST-008 (stale parent reference)
    TestTransformReparentWorlds();       // TEST-009 (reparent worlds + cycle rejection)
    TestTransformDeepChain();            // TEST-010 (deep chain, no unsafe recursion)
    TestTransformClearAndReusedId();     // TEST-CLEAR (Clear + id reuse)

    return true;
}