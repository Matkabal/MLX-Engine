#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace engine::ecs
{
    class ComponentMask
    {
    public:
        static constexpr std::size_t kWordCount = 4;
        static constexpr std::size_t kMaxComponents = kWordCount * 64;

        void Set(std::size_t bit)
        {
            words_[bit / 64] |= (1ull << (bit % 64));
        }

        void Clear(std::size_t bit)
        {
            words_[bit / 64] &= ~(1ull << (bit % 64));
        }

        bool Test(std::size_t bit) const
        {
            return (words_[bit / 64] & (1ull << (bit % 64))) != 0ull;
        }

        bool ContainsAll(const ComponentMask& other) const
        {
            for (std::size_t i = 0; i < kWordCount; ++i)
            {
                if ((words_[i] & other.words_[i]) != other.words_[i])
                {
                    return false;
                }
            }
            return true;
        }

        bool IntersectsAny(const ComponentMask& other) const
        {
            for (std::size_t i = 0; i < kWordCount; ++i)
            {
                if ((words_[i] & other.words_[i]) != 0ull)
                {
                    return true;
                }
            }
            return false;
        }

        bool operator==(const ComponentMask& other) const { return words_ == other.words_; }

        const std::array<uint64_t, kWordCount>& Words() const { return words_; }

    private:
        std::array<uint64_t, kWordCount> words_{};
    };

    struct ComponentMaskHash
    {
        std::size_t operator()(const ComponentMask& mask) const noexcept
        {
            std::size_t seed = 0;
            for (uint64_t word : mask.Words())
            {
                seed ^= static_cast<std::size_t>(word + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2));
            }
            return seed;
        }
    };
}
