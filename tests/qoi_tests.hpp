#pragma once
#include <qoi.hpp>
#include <cstdint>
#include <vector>
#include <span>

#if defined __has_builtin
#    define QOI_HAS_BUILTIN(x) __has_builtin(x)
#else
#    define QOI_HAS_BUILTIN(x) 0
#endif

#if QOI_HAS_BUILTIN(__builtin_trap)
#   define EXIT_IN_ERROR() __builtin_trap()
#elif defined(_MSC_BUILD)
#   define EXIT_IN_ERROR() __fastfail(7)
#else
#   define EXIT_IN_ERROR() abort()
#endif

namespace qoi::tests {
    using Q1 = qoi::Qoi<
        qoi::DefaultQoiConfig{qoi::ErrorHandling::TreatAsMonadic}
    >;
    struct Config {
        qoi::ErrorHandling error_handling = qoi::ErrorHandling::TreatAsMonadic;
        qoi::Description description = qoi::Description{
            .width = 50,
            .height = 50,
            .channels = 3,
            .colorspace = 0
        };
    };

    constexpr auto q2_config = Config{};
    constexpr size_t q2_size =
        q2_config.description.width
      * q2_config.description.height
      * q2_config.description.channels;
    using Q2 = qoi::Qoi<q2_config>;

    /// decode: feed raw fuzzer bytes directly
    constexpr auto Q1Decode(const std::span<const uint8_t> span)
    {
        auto [decoded, desc] = Q1::decode(span);
        // If decode succeeded, verify output size matches description
        if (!decoded.empty()) {
            const size_t expected = static_cast<size_t>(desc.width) *
                                    desc.height * desc.channels;
            if (decoded.size() != expected) {
                EXIT_IN_ERROR();
            }
        }
        return std::make_pair(std::move(decoded), std::move(desc));
    }

    /// decode with constexpr description
    constexpr auto Q2Decode(const std::span<const uint8_t> span) {
        auto decoded = Q2::decode(span);
        if (!decoded.empty()) {
            if (decoded.size() != q2_size) {
                EXIT_IN_ERROR();
            }
        }
        return decoded;
    }

    /// Runtime Encode
    constexpr auto Q1Encode(const std::span<const uint8_t> span) {
        qoi::Description desc{
            .width = span[0],
            .height = span[1],
            .channels = span[2],
            .colorspace = span[3]
        };

        const auto pixels = std::span(&span[4], span.size() - 4);

        auto encoded = Q1::encode(pixels, desc);

        return std::make_pair(std::move(encoded), std::move(desc));
    }

    template<typename T>
    struct Zip {
        constexpr Zip(const std::span<T> first_, const std::span<T> second_)
            : first(first_), second(second_)
        {
            if (first.size() != second.size()) throw std::runtime_error("First and second size mismatch");
        }

        struct iterator {
            typename std::span<T>::const_iterator first;
            typename std::span<T>::const_iterator second;

            constexpr std::pair<T, T> operator*() const {
                return std::make_pair(*first, *second);
            }
            constexpr iterator& operator++() {
                ++first;
                ++second;
                return *this;
            }
            constexpr auto operator<=>(const iterator& other) const = default;
        };
        iterator begin() const {
            return {first.begin(), second.begin()};
        }
        iterator end() const {
            return {first.end(), second.end()};
        }

        std::span<T> first;
        std::span<T> second;
    };

    /// Round-trip with runtime description
    constexpr auto Q1RoundTrip(const std::span<const uint8_t> span) {
        if (span.size() <= 4) {
            return -1;
        }
        const auto [encoded, encode_desc] = Q1Encode(span);
        if (encoded.empty()) {
            return -1;
        }
        const auto [decoded, desc_out] = Q1::decode(encoded);
        if (decoded.empty()) {
            EXIT_IN_ERROR(); // encode succeeded but decode failed
        }
        if (desc_out != encode_desc) {
            EXIT_IN_ERROR(); // description was not identical
        }
        if (decoded.size() != (span.size() -4)) {
            EXIT_IN_ERROR();
        }
        // Verify pixel data matches
        for (auto [decoded_pixel, original_pixel] : Zip<const uint8_t>{
            decoded,
            std::span{&span[4], span.size() - 4}}
        )
        {
            if (decoded_pixel != original_pixel) {
                EXIT_IN_ERROR();
            }
        }
        return 10;
    }

    /// Round-trip with constexpr description
    constexpr auto Q2RoundTrip(const std::span<const uint8_t> span) {
        auto encoded = Q2::encode(span);
        if (encoded.empty()) {
            return -1; // valid rejection
        }

        auto decoded = Q2Decode(encoded);
        if (decoded.empty()) {
            EXIT_IN_ERROR(); // encode succeeded but decode failed
        }
        // Verify pixel data matches
        for (size_t i = 0; i < q2_size; ++i) {
            if (decoded[i] != span[i]) {
                EXIT_IN_ERROR();
            }
        }
        return 10;
    }

    constexpr int DoAll(const std::span<const uint8_t> span) {
        int is_interesting = 0;
        // Q1Decode(span);
        is_interesting += Q1RoundTrip(span);
        // Q2Decode(span);
        is_interesting += Q2RoundTrip(span);

        return is_interesting;
    }
    // For ease of use
    constexpr int DoAll(const std::vector<uint8_t>& vec) {
        return DoAll(std::span{vec});
    }
    static_assert(DoAll(std::vector<uint8_t>{}) == -2);
    static_assert(DoAll({0xf6,0xa,0xa,0xf6,0xa,0xa}) == -2);
} // namespace
