#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "engine/ecs/ComponentMask.h"

namespace engine::ecs
{
    class ComponentTypeRegistry
    {
    public:
        template <typename T>
        static std::size_t TypeId()
        {
            static_assert(!std::is_reference_v<T>);
            static const std::size_t id = NextTypeId();
            return id;
        }

    private:
        static std::size_t NextTypeId()
        {
            static std::size_t next = 0;
            return next++;
        }
    };
}
