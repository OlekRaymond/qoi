#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>
#include <array>
#include <bit>
#include <algorithm>
#include <span>
#include <version>

#ifndef QOI_HAS_EXCEPTIONS
// Standard
#   if defined(__cpp_exceptions) && __cpp_exceptions
#       define QOI_HAS_EXCEPTIONS 1
// gcc
#   elif defined(__EXCEPTIONS) && __EXCEPTIONS
#       define QOI_HAS_EXCEPTIONS 1
// msvc
#   elif defined(_HAS_EXCEPTIONS) && _HAS_EXCEPTIONS
#       define QOI_HAS_EXCEPTIONS 1
// unknown or doesn't have any
#   else
#       define QOI_HAS_EXCEPTIONS 0
#   endif
#endif

#if QOI_HAS_EXCEPTIONS
#   define QOI_IF_HAS_EXCEPTIONS(...) __VA_ARGS__
#   include <stdexcept>
#else
#   define QOI_IF_HAS_EXCEPTIONS(...)
#endif

#ifndef QOI_HAS_EXPECTED
#   if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202202L
#       define QOI_HAS_EXPECTED 1
#   else
#       define QOI_HAS_EXPECTED 0
#   endif
#endif

#if QOI_HAS_EXPECTED
#   define QOI_IF_HAS_EXPECTED(...) __VA_ARGS__
#   include <expected>
#else
#   define QOI_IF_HAS_EXPECTED(...)
#endif


#if !defined(QOI_HAS_OPTIONAL)
#   if __cpp_lib_optional >= 201606L
#       define QOI_HAS_OPTIONAL 1
#   else
#       define QOI_HAS_OPTIONAL 0
#   endif
#endif

#if QOI_HAS_OPTIONAL
#   define QOI_IF_HAS_OPTIONAL(...) __VA_ARGS__
#   include <optional>
#else
#   define QOI_IF_HAS_OPTIONAL(...)
#endif

#if defined(QOI_CUSTOM_ERROR_TYPE)
#   define QOI_IF_CUSTOM_ERROR_TYPE(...) __VA_ARGS__
#else
#   define QOI_IF_CUSTOM_ERROR_TYPE(...)
#endif

#if __has_include(<inplace_vector>)
#   include <inplace_vector>
namespace qoi::types {
    template<typename T, size_t S>
    using inplace_vector = std::inplace_vector<T, S>;
}
#else
#include <cstddef>
#include <iterator>
namespace qoi::types {
    template <typename T, std::size_t N>
    struct StackAllocator {
        using value_type = T;
        using size_type  = std::size_t;
        using difference_type = std::ptrdiff_t;

        template <typename U>
        struct rebind { using other = StackAllocator<U, N>; };

        T buf[N]{};
        std::size_t offset = 0;

        constexpr StackAllocator() noexcept = default;
        constexpr StackAllocator(const StackAllocator&) noexcept = default;

        template <typename U>
        explicit constexpr StackAllocator(const StackAllocator<U, N>&) noexcept {}

        [[nodiscard]] constexpr T* allocate(const std::size_t n) [[clang::lifetimebound]] {
            T* p = std::next(buf, static_cast<std::ptrdiff_t>(offset));
            offset += n;
            return p;
        }

        constexpr static void deallocate(T*, std::size_t) noexcept {}

        [[nodiscard]] constexpr bool operator==(const StackAllocator<T,N>& o) noexcept
        { return this == &o; }
    };
    template<typename T, size_t S>
    using inplace_vector = std::vector<T, StackAllocator<T, S>>;
}
#endif

namespace qoi
{
    /* A qoi_desc struct has to be supplied to all of qoi's functions.
It describes either the input format (for qoi_write and qoi_encode), or is
filled with the description read from the file header (for qoi_read and
qoi_decode).

The colorspace in this qoi_desc is an enum where
    0 = sRGB, i.e. gamma scaled RGB channels and a linear alpha channel
    1 = all channels are linear
You may use the constants QOI_SRGB or QOI_LINEAR. The colorspace is purely
informative. It will be saved to the file header, but does not affect
how chunks are en-/decoded. */

    enum struct ColorSpace {
        QOI_SRGB = 0,
        QOI_LINEAR = 1
    };

    struct Description {
        unsigned int width;
        unsigned int height;
        unsigned char channels;
        unsigned char colorspace;
        constexpr auto operator<=>(const Description&) const noexcept = default;
    };
namespace details {
    constexpr uint8_t QOI_OP_INDEX = 0x00; /* 00xxxxxx */
    constexpr uint8_t QOI_OP_DIFF  = 0x40; /* 01xxxxxx */
    constexpr uint8_t QOI_OP_LUMA  = 0x80; /* 10xxxxxx */
    constexpr uint8_t QOI_OP_RUN   = 0xc0; /* 11xxxxxx */
    constexpr uint8_t QOI_OP_RGB   = 0xfe; /* 11111110 */
    constexpr uint8_t QOI_OP_RGBA  = 0xff; /* 11111111 */
    constexpr uint8_t QOI_MASK_2   = 0xc0; /* 11000000 */

    constexpr unsigned int QOI_MAGIC = []() -> unsigned int {
        const auto ui = [](const char c) -> unsigned int { return static_cast<unsigned int>(c); };
        return
            ui('q') << 24 |
            ui('o') << 16 |
            ui('i') <<  8 |
            ui('f');
    }();
    constexpr size_t QOI_HEADER_SIZE = 14;

    /* 2GB is the max file size that this implementation can safely handle. We guard
    against anything larger than that, assuming the worst case with 5 bytes per
    pixel, rounded down to a nice clean value. 400 million pixels ought to be
    enough for anybody. */
    constexpr size_t QOI_PIXELS_MAX = 400000000;

    struct qoi_rgba_t {
        uint8_t r;
        uint8_t g;
        uint8_t b;
        uint8_t a;
        constexpr auto operator<=>(const qoi_rgba_t&) const noexcept = default;
    };

    constexpr int64_t QOI_COLOR_HASH(const qoi_rgba_t& color) {
        return color.r * 3 + color.g * 5 + color.b * 7 + color.a * 11;
    }

    constexpr unsigned char qoi_padding[8] = {0,0,0,0,0,0,0,1};

    template<typename T>
    concept ConstByteBuffer = requires(T& t)
    {
        { t[0] } -> std::convertible_to<uint8_t>;
    };
    template<typename T>
    concept ByteBuffer = ConstByteBuffer<T> && requires(T& t)
    {
        { t[0] = 0 } -> std::convertible_to<uint8_t>;
    };

    constexpr void qoi_write_32(ByteBuffer auto& bytes, size_t& p, const uint32_t v) {
        bytes[p++] = (0xff000000 & v) >> 24;
        bytes[p++] = (0x00ff0000 & v) >> 16;
        bytes[p++] = (0x0000ff00 & v) >> 8;
        bytes[p++] = (0x000000ff & v);
    }

    constexpr uint32_t qoi_read_32(const ConstByteBuffer auto& bytes, size_t& p) {
        const uint8_t b0 = bytes[p++];
        const uint8_t b1 = bytes[p++];
        const uint8_t b2 = bytes[p++];
        const uint8_t b3 = bytes[p++];
        const auto val = b0 << 24 | b1 << 16 | b2 << 8 | b3;
        return std::bit_cast<uint32_t>(val);
    }
template<typename T>
concept HasDescription = requires(T& t)
{
    { t.description } -> std::convertible_to<Description>;
    { t.description.width } -> std::convertible_to<size_t>;
    { t.description.height } -> std::convertible_to<size_t>;
    { t.description.channels } -> std::convertible_to<size_t>;
};
template<Description desc_t>
constexpr void AssertValidDescription() {
    static_assert(desc_t.width > 0, "width must be greater than 0");
    static_assert(desc_t.height > 0, "height must be greater than 0");
    static_assert(desc_t.channels > 0, "channels must be greater than 0");
}
}


enum struct ErrorHandling {
    QOI_IF_HAS_EXCEPTIONS(Exceptions,)
    QOI_IF_HAS_EXPECTED(Expected,)
    QOI_IF_HAS_OPTIONAL(Optional,)
    QOI_IF_CUSTOM_ERROR_TYPE(CustomType,)
    TreatAsMonadic // e.g. returning a 0 length vector
};

QOI_IF_HAS_EXCEPTIONS(struct QoiException : std::runtime_error {
    explicit QoiException(const std::string_view sv)
        : std::runtime_error(sv.data())
    {}
}; )

struct DefaultQoiConfig {
    using vector_type = std::vector<uint8_t>;
    ErrorHandling error_handling = ErrorHandling::Exceptions;
};
template<typename T>
concept QoiConfig = requires(T t) {
    // always requires error handling method
    static_cast<ErrorHandling>(t.error_handling);
    // Requires a container OR a fixed size
    { requires {typename T::vector_type; } || requires { t.description; } };
};
static_assert(QoiConfig<DefaultQoiConfig>);

template<QoiConfig auto config_t = DefaultQoiConfig{}>
class Qoi {
    template<bool error_t = false>
    static constexpr auto MakeResultType(auto... args) {
        constexpr auto errorHandling_t = config_t.error_handling;
        if constexpr (errorHandling_t == ErrorHandling::TreatAsMonadic) {
            if constexpr (error_t) { return vector_type{}; } else return vector_type{args...};
        }
        QOI_IF_HAS_EXCEPTIONS(if constexpr (errorHandling_t == ErrorHandling::Exceptions) {
            if constexpr (error_t) { throw QoiException(args...); return vector_type{}; } else
            return vector_type(args...);
        })
        QOI_IF_HAS_OPTIONAL(if constexpr (errorHandling_t == ErrorHandling::Optional) {
            if constexpr (error_t) { return std::nullopt; } else
            return std::optional<vector_type>(args...);
        })
        QOI_IF_HAS_EXPECTED(if constexpr (errorHandling_t == ErrorHandling::Expected) {
            using E = std::expected<vector_type, std::string_view>;
            if constexpr (error_t) { return E(std::unexpect_t{}, std::string_view{args...}); } else
            return E(args...);
        })
        QOI_IF_CUSTOM_ERROR_TYPE(if constexpr (errorHandling_t == ErrorHandling::CustomType) {
            if constexpr (error_t) { return QOI_CUSTOM_ERR_TYPE::Error(args..); } else
            return QOI_CUSTOM_ERR_TYPE(args...);
        })
    }
    using config_type = decltype(config_t);
    static constexpr bool has_vector_type = requires(config_type t) { !std::is_pointer_v<typename config_type::vector_type>; };
    static constexpr bool has_known_description = requires()
    {
        config_t.description.width;
        config_t.description.height;
        config_t.description.channels;
    };
    static_assert(has_vector_type || has_known_description,
        "User must supply a vector type for qoi to use or a fixed size so it can use an array");
    static constexpr auto GetVectorType()
    {
        if constexpr (has_vector_type) { return typename config_type::vector_type{}; }
        else if constexpr (has_known_description)
        {
            details::AssertValidDescription<config_t.description>();
            constexpr auto d = config_t.description;
            constexpr size_t vec_size = d.width * d.height * d.channels;
            return qoi::types::inplace_vector<uint8_t,vec_size>{};
        }
    }
    using vector_type = decltype(GetVectorType());
    using Result_t = decltype(MakeResultType<false>());
public:
    /* Encode raw RGB or RGBA pixels into a QOI image in memory.
       - Error handling is dependent on class template parameter
       - Type is returned as an array
    */
    constexpr static Result_t encode(const std::span<const uint8_t> data) requires(has_known_description)
    {
        return encode(data, config_t.description);
    }

    /* Encode raw RGB or RGBA pixels into a QOI image in memory.
       - Error handling is dependent on class template parameter
       - If custom allocation is required user can provide any vector type
    */
    constexpr static Result_t encode(const std::span<const uint8_t> data, const Description& desc) {
        constexpr auto MakeError = [](auto sv) {
            return MakeResultType<true>(sv);
        };
        using namespace details;
        std::array<qoi_rgba_t, 64> index{};
        qoi_rgba_t px_prev{};

        if (data.size() <= 3) {
            return MakeError("Invalid amount of data, must be >1 pixel with 3|4 channels");
        }
        if (
            desc.width == 0 || desc.height == 0 ||
            desc.channels < 3 || desc.channels > 4 ||
            desc.colorspace > 1 ||
            desc.height >= QOI_PIXELS_MAX / desc.width
        ) {
            return MakeError("Invalid input dimensions, must be >1 pixel with 3|4 channels");
        }

        const auto expected_size = desc.width * desc.height * desc.channels;
        if (data.size() != expected_size)
        {
            return MakeError("Invalid input, buffer did not contain enough pixels");
        }
        constexpr auto qoi_header_size = has_known_description ? 0 : QOI_HEADER_SIZE + sizeof(qoi_padding);
        const size_t max_size = desc.width * desc.height * (desc.channels + 1) +
                    qoi_header_size;

        size_t p = 0;
        vector_type result {};
        result.resize(max_size);
        if constexpr (!has_known_description) {
            qoi_write_32(result, p, QOI_MAGIC);
            qoi_write_32(result, p, desc.width);
            qoi_write_32(result, p, desc.height);
            result[p++] = desc.channels;
            result[p++] = desc.colorspace;
        }

        const auto& pixels = data;

        uint8_t run = 0;
        px_prev.r = 0;
        px_prev.g = 0;
        px_prev.b = 0;
        px_prev.a = 255;
        qoi_rgba_t px = px_prev;

        const unsigned int px_len = desc.width * desc.height * desc.channels;
        const unsigned int px_end = px_len - desc.channels;
        const unsigned int channels = desc.channels;

        for (size_t px_pos = 0; px_pos < px_len; px_pos += channels) {
            px.r = pixels[px_pos + 0];
            px.g = pixels[px_pos + 1];
            px.b = pixels[px_pos + 2];

            if (channels == 4) {
                px.a = pixels[px_pos + 3];
            }

            if (px == px_prev) {
                run++;
                if (run == 62 || px_pos == px_end) {
                    result[p++] = QOI_OP_RUN | (run - 1);
                    run = 0;
                }
            }
            else {
                if (run > 0) {
                    result[p++] = QOI_OP_RUN | (run - 1);
                    run = 0;
                }

                const size_t index_pos = QOI_COLOR_HASH(px) & (64 - 1);

                if (index[index_pos] == px) {
                    result[p++] = QOI_OP_INDEX | static_cast<uint8_t>(index_pos);
                }
                else {
                    index[index_pos] = px;

                    if (px.a == px_prev.a) {
                        const int vr = px.r - px_prev.r;
                        const int vg = px.g - px_prev.g;
                        const int vb = px.b - px_prev.b;

                        const int vg_r = vr - vg;
                        const int vg_b = vb - vg;

                        if (
                            vr > -3 && vr < 2 &&
                            vg > -3 && vg < 2 &&
                            vb > -3 && vb < 2
                        ) {
                            result[p++] = static_cast<uint8_t>(QOI_OP_DIFF | (vr + 2) << 4 | (vg + 2) << 2 | (vb + 2));
                        }
                        else if (
                            vg_r >  -9 && vg_r <  8 &&
                            vg   > -33 && vg   < 32 &&
                            vg_b >  -9 && vg_b <  8
                        ) {
                            result[p++] = static_cast<uint8_t>(QOI_OP_LUMA | (vg   + 32));
                            result[p++] = static_cast<uint8_t>((vg_r + 8) << 4 | (vg_b +  8));
                        }
                        else {
                            result[p++] = QOI_OP_RGB;
                            result[p++] = px.r;
                            result[p++] = px.g;
                            result[p++] = px.b;
                        }
                    }
                    else {
                        result[p++] = QOI_OP_RGBA;
                        result[p++] = px.r;
                        result[p++] = px.g;
                        result[p++] = px.b;
                        result[p++] = px.a;
                    }
                }
            }
            px_prev = px;
        }
        // Avoid writing useless data
        if (!has_known_description) {
            for (const unsigned char i: qoi_padding) {
                result[p++] = i;
            }
        }
        if constexpr (requires {result.resize(p); } ) {
            result.resize(p);
        }

        return result;
    }

    /* Decode a QOI image from memory.
        Description is not returned as it is known at compile time
    */
    static constexpr Result_t decode(const std::span<const uint8_t> data) requires(has_known_description)
    {
        return std::get<0>(decode_internal(data));
    }

    /* Decode a QOI image from memory.
        Description is returned with the description from the file header.
    */
    static constexpr std::tuple<Result_t, Description> decode(const std::span<const uint8_t> data)
        requires(!has_known_description)
    {
        return decode_internal(data);
    }
private:
    static constexpr std::tuple<Result_t, Description> decode_internal(const std::span<const uint8_t> data) {
        Description desc{};
        if constexpr(has_known_description) {
            desc = config_t.description;
        }
        constexpr auto MakeError = [](auto sv) {
            return MakeResultType<true>(sv);
        };
        using namespace details;
        using namespace std::string_view_literals;
        std::array<qoi_rgba_t, 64> index{};
        qoi_rgba_t px{};
        size_t p = 0;
        int run = 0;
        constexpr auto qoi_header_size = has_known_description ? 0
            : QOI_HEADER_SIZE + sizeof(qoi_padding);
        if (
            data.size() < qoi_header_size
        ) {
            return {MakeError("Input data was not valid, must have positive size"sv), desc};
        }

        const auto& bytes = data;

        uint32_t header_magic_holder{};
        if constexpr (has_known_description) {
            header_magic_holder = QOI_MAGIC;
        } else {
            header_magic_holder = qoi_read_32(bytes, p);
            desc.width = qoi_read_32(bytes, p);
            desc.height = qoi_read_32(bytes, p);
            desc.channels = bytes[p++];
            desc.colorspace = bytes[p++];
        }
        const auto& header_magic = header_magic_holder;

        if (desc.width == 0 || desc.height == 0)
        {
            return {MakeError("Input data contained zero sized axis"sv), desc};
        }

        if (
            desc.channels < 3 || desc.channels > 4 ||
            desc.colorspace > 1 ||
            header_magic != QOI_MAGIC ||
            desc.height >= QOI_PIXELS_MAX / desc.width
        ) {
            return {MakeError("Header data was not valid, size must be positive"sv), desc};
        }

        const size_t px_len = desc.width * desc.height * desc.channels;
        vector_type pixels{};
        pixels.resize(px_len);

        px.r = 0;
        px.g = 0;
        px.b = 0;
        px.a = 255;

        const size_t chunks_len = has_known_description ? bytes.size() : bytes.size() - sizeof(qoi_padding);
        for (size_t px_pos = 0; px_pos < px_len; px_pos += desc.channels) {
            if (run > 0) {
                run--;
            }
            else if (p < chunks_len) {
                const size_t b1 = bytes[p++];

                if (b1 == QOI_OP_RGB) {
                    px.r = bytes[p++];
                    px.g = bytes[p++];
                    px.b = bytes[p++];
                }
                else if (b1 == QOI_OP_RGBA) {
                    px.r = bytes[p++];
                    px.g = bytes[p++];
                    px.b = bytes[p++];
                    px.a = bytes[p++];
                }
                else if ((b1 & QOI_MASK_2) == QOI_OP_INDEX) {
                    px = index[b1];
                }
                else if ((b1 & QOI_MASK_2) == QOI_OP_DIFF) {
                    px.r += ((b1 >> 4) & 0x03) - 2;
                    px.g += ((b1 >> 2) & 0x03) - 2;
                    px.b += ( b1       & 0x03) - 2;
                }
                else if ((b1 & QOI_MASK_2) == QOI_OP_LUMA) {
                    const int b2 = bytes[p++];
                    const int vg = (b1 & 0x3f) - 32;
                    px.r += vg - 8 + ((b2 >> 4) & 0x0f);
                    px.g += vg;
                    px.b += vg - 8 +  (b2       & 0x0f);
                }
                else if ((b1 & QOI_MASK_2) == QOI_OP_RUN) {
                    run = (b1 & 0x3f);
                }

                index[QOI_COLOR_HASH(px) & (64 - 1)] = px;
            }

            pixels[px_pos + 0] = px.r;
            pixels[px_pos + 1] = px.g;
            pixels[px_pos + 2] = px.b;

            if (desc.channels == 4) {
                pixels[px_pos + 3] = px.a;
            }
        }

        return {pixels, desc};
    }
};
}
