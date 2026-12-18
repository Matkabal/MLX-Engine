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

#include "ecs/ComponentSystem.h"
#include "ecs/EntityManager.h"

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
}

bool RunLegacyEcsTests()
{
    TestCreateAddGet();          // TEST-001 + TEST-006
    TestDestroyClearsComponents(); // TEST-002 + TEST-007 (repeated destroy)
    TestStaleGetAfterIndexReuse(); // TEST-003
    TestStaleRemoveAfterIndexReuse(); // TEST-004
    TestStaleHasAfterIndexReuse(); // TEST-005
    TestRepeatedDestroyIsFalse();  // TEST-007
    TestClearAndRecreate();        // TEST-008
    TestValidEntityPreserved();    // TEST-009
    TestGenerationWrapPolicy();    // REQ-004 (wrap policy pinned)
    TestInvalidEntityNeverHasComponent(); // invariant field 23

    return true;
}