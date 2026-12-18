// Regression tests for engine::ecs::World component operations.
//
// F-02: World::AddComponent validates IsAlive(entity), but
// RemoveComponent/GetComponent/HasComponent did NOT. SparseSetStorage is keyed
// by entity.index only (no version check), so a stale handle {index,
// old_version} — after DestroyEntity + index reuse by CreateEntity — resolved
// to the NEW entity's component slot: stale Get read the new entity's
// component, stale Has answered true, and stale Remove destroyed the new
// entity's component (same defect class as F-01 in the legacy ECS).
//
// The tests below exercise the diverging behaviour directly. They are the RED
// proof required by the T8-03 contract (field 21: guard only if a test
// demonstrates divergence); they stay as regression pins after the fix.
#include <stdexcept>

#include "engine/ecs/World.h"

namespace
{
    struct Position
    {
        float x = 0.0f;
    };

    struct Velocity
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

    // TEST-002: stale handle operations after DestroyEntity + index reuse.
    //
    // Destroy(A) frees A's index and bumps its version; Create() reuses the
    // freed index with the bumped version. A stale handle {index,
    // old_version} must NOT resolve to the reused entity's component.
    // F-02: the stale operations below are the divergence proof.
    void TestStaleHandleOperations()
    {
        engine::ecs::World world{};

        const auto entityA = world.CreateEntity();
        world.AddComponent(entityA, Position{10.0f});

        // Destroy A, then reuse its index with a new entity.
        Require(world.DestroyEntity(entityA), "TEST-002: Destroy(A) failed.");

        const auto entityReused = world.CreateEntity();
        Require(entityReused.index == entityA.index,
                "TEST-002: Create did not reuse A's index (test precondition broken).");
        Require(entityReused.version != entityA.version,
                "TEST-002: reused entity kept the same version (test precondition broken).");

        // Attach a component to the reused entity.
        auto* componentOnReused = world.AddComponent(entityReused, Position{999.0f});
        Require(componentOnReused != nullptr,
                "TEST-002: AddComponent on the reused entity failed.");

        // Stale handle A: all operations must reject it.
        Require(!world.IsAlive(entityA),
                "TEST-002: IsAlive accepted a stale handle.");
        Require(!world.HasComponent<Position>(entityA),
                "TEST-002: stale handle passed HasComponent (F-02 defect).");
        Require(world.GetComponent<Position>(entityA) == nullptr,
                "TEST-002: stale handle resolved the reused entity's component (F-02 defect).");

        // Stale Remove must be a no-op and must not destroy the reused entity's component.
        world.RemoveComponent<Position>(entityA);
        const auto* stillThere = world.GetComponent<Position>(entityReused);
        Require(stillThere != nullptr,
                "TEST-002: stale Remove destroyed the reused entity's component (F-02 defect).");
        Require(stillThere->x == 999.0f,
                "TEST-002: stale Remove corrupted the reused entity's component value.");
    }

    // TEST-003: Query after DestroyEntity + index reuse.
    //
    // Destroy(A) removes A from the archetype bucket and pushes its index to
    // the free list. Create() reuses the index and adds it to a new bucket.
    // Query must return only the live entity (reused), never the dead one.
    // F-02: World::Query already filters via IsAlive; this test pins the
    // invariant the fix must preserve (and exercises ForEach on the reused
    // entity to confirm the view does not dereference the stale handle).
    void TestQueryAfterDestroyAndReuse()
    {
        engine::ecs::World world{};

        const auto entityA = world.CreateEntity();
        const auto entityB = world.CreateEntity();
        world.AddComponent(entityA, Position{1.0f});
        world.AddComponent(entityB, Position{2.0f});

        Require(world.Query<Position>().size() == 2,
                "TEST-003: initial Query count is not 2.");

        // Destroy A, then reuse its index.
        Require(world.DestroyEntity(entityA), "TEST-003: Destroy(A) failed.");
        const auto entityReused = world.CreateEntity();
        Require(entityReused.index == entityA.index,
                "TEST-003: Create did not reuse A's index (test precondition broken).");
        Require(entityReused.version != entityA.version,
                "TEST-003: reused entity kept the same version (test precondition broken).");

        // Add a component to the reused entity.
        world.AddComponent(entityReused, Position{777.0f});

        // Query must return only live entities: reused yes, dead A no.
        const auto query = world.Query<Position>();
        Require(query.size() == 2,
                "TEST-003: Query returned the wrong count after destroy + reuse.");
        bool foundReused = false;
        bool foundDead = false;
        for (const auto entity : query)
        {
            if (entity == entityReused)
            {
                foundReused = true;
            }
            if (entity == entityA)
            {
                foundDead = true;
            }
        }
        Require(foundReused,
                "TEST-003: Query did not return the reused entity.");
        Require(!foundDead,
                "TEST-003: Query returned the dead entity (F-02 defect).");

        // ForEach must visit only live entities and see the reused entity's value.
        bool visitedDead = false;
        bool visitedReused = false;
        world.ForEach<Position>([&](engine::ecs::EntityHandle entity, Position& position) {
            if (entity == entityA)
            {
                visitedDead = true;
            }
            if (entity == entityReused)
            {
                visitedReused = true;
                if (position.x != 777.0f)
                {
                    throw std::runtime_error(
                            "TEST-003: ForEach read the wrong value for the reused entity.");
                }
            }
        });
        Require(!visitedDead,
                "TEST-003: ForEach visited the dead entity (F-02 defect).");
        Require(visitedReused,
                "TEST-003: ForEach did not visit the reused entity.");
    }
}

bool RunEcsWorldTests()
{
    engine::ecs::World world{};
    const auto entityA = world.CreateEntity();
    const auto entityB = world.CreateEntity();

    world.AddComponent(entityA, Position{1.0f});
    world.AddComponent(entityA, Velocity{2.0f});
    world.AddComponent(entityB, Position{3.0f});

    const auto query = world.Query<Position>();
    if (query.size() != 2)
    {
        throw std::runtime_error("ECS query returned unexpected entity count.");
    }

    bool iteratedA = false;
    world.ForEach<Position, Velocity>([&](engine::ecs::EntityHandle entity, Position& position, Velocity& velocity) {
        if (entity == entityA)
        {
            iteratedA = true;
            position.x += velocity.x;
        }
    });

    if (!iteratedA)
    {
        throw std::runtime_error("ECS ForEach failed to iterate the expected archetype bucket.");
    }

    const auto* updated = world.GetComponent<Position>(entityA);
    if (!updated || updated->x != 3.0f)
    {
        throw std::runtime_error("ECS component mutation through view failed.");
    }

    world.RemoveComponent<Velocity>(entityA);
    if (world.GetComponent<Velocity>(entityA) != nullptr)
    {
        throw std::runtime_error("ECS component removal failed.");
    }

    if (!world.DestroyEntity(entityB))
    {
        throw std::runtime_error("ECS entity destroy failed.");
    }
    if (world.IsAlive(entityB))
    {
        throw std::runtime_error("Destroyed ECS entity is still reported as alive.");
    }

    // NEW (T8-03): RED tests for F-02 — stale handle operations and query
    // after destroy + index reuse.
    TestStaleHandleOperations();
    TestQueryAfterDestroyAndReuse();

    return true;
}
