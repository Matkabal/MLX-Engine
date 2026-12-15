#pragma once

#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <random>
#include <sstream>
#include <string>
#include <system_error>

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

        static bool TryParse(const std::string& text, Guid& outValue)
        {
            if (text.size() != 32)
            {
                return false;
            }

            for (const char character : text)
            {
                if (std::isxdigit(static_cast<unsigned char>(character)) == 0)
                {
                    return false;
                }
            }

            uint64_t high = 0;
            uint64_t low = 0;
            const auto highResult = std::from_chars(text.data(), text.data() + 16, high, 16);
            if (highResult.ec != std::errc{} || highResult.ptr != text.data() + 16)
            {
                return false;
            }

            const auto lowResult = std::from_chars(text.data() + 16, text.data() + 32, low, 16);
            if (lowResult.ec != std::errc{} || lowResult.ptr != text.data() + 32)
            {
                return false;
            }

            outValue = Guid{high, low};
            return true;
        }
    };
}
