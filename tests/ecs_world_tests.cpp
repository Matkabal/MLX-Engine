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

    return true;
}
