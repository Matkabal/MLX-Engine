#pragma once

#include <array>
#include <cstdint>
#include <iomanip>
#include <random>
#include <sstream>
#include <string>

namespace engine::scene
{
    struct Guid
    {
        uint64_t high = 0;
        uint64_t low = 0;

        bool IsValid() const { return high != 0 || low != 0; }
        friend bool operator==(const Guid&, const Guid&) = default;

        std::string ToString() const
        {
            std::ostringstream stream;
            stream << std::hex << std::setfill('0')
                   << std::setw(16) << high
                   << std::setw(16) << low;
            return stream.str();
        }

        static Guid Generate()
        {
            static std::mt19937_64 rng{std::random_device{}()};
            return Guid{rng(), rng()};
        }
    };
}
