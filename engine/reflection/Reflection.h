#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace engine::reflection
{
    enum class PropertyKind : uint8_t
    {
        Bool,
        Int32,
        UInt64,
        Float,
        String,
        Vec3,
        Enum,
        Object,
    };

    struct PropertyInfo
    {
        const char* name = "";
        std::size_t offset = 0;
        PropertyKind kind = PropertyKind::Object;
    };

    struct TypeInfo
    {
        const char* name = "";
        std::span<const PropertyInfo> properties{};
    };
}

#define ENGINE_REFLECT_TYPE_BEGIN(TYPE) \
    namespace { \
        static const engine::reflection::PropertyInfo TYPE##_Properties[] = {

#define ENGINE_REFLECT_PROPERTY(TYPE, FIELD, KIND) \
    {#FIELD, offsetof(TYPE, FIELD), engine::reflection::PropertyKind::KIND},

#define ENGINE_REFLECT_TYPE_END(TYPE) \
        }; \
    } \
    inline const engine::reflection::TypeInfo& GetReflectionTypeInfo(const TYPE*) \
    { \
        static const engine::reflection::TypeInfo kTypeInfo{#TYPE, TYPE##_Properties}; \
        return kTypeInfo; \
    }
