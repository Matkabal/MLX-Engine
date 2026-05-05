#pragma once

#include <cstdint>

namespace engine::ecs
{
    struct EntityHandle
    {
        uint32_t index = 0xFFFFFFFFu;
        uint32_t version = 0;

        bool IsValid() const { return index != 0xFFFFFFFFu; }
        friend bool operator==(const EntityHandle&, const EntityHandle&) = default;
    };
}
