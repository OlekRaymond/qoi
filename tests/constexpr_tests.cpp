#include <iostream>
#include <vector>
#include <qoi.hpp>

namespace {
    using namespace qoi;
    template<ErrorHandling eh>
    constexpr auto InvalidEncode()
    {
        std::vector<uint8_t> example_data{0,1,2,3,4,5,5,6,7,7,8,8,9};
        Description desc{};
        return qoi::Qoi<DefaultQoiConfig, DefaultQoiConfig{eh}>::encode(example_data, desc);
    }
    static_assert(InvalidEncode<ErrorHandling::TreatAsMonadic>().empty());
    static_assert(!InvalidEncode<ErrorHandling::Optional>().has_value());
    static_assert(!InvalidEncode<ErrorHandling::Optional>().has_value());

    template<ErrorHandling eh>
    constexpr auto ValidEncode()
    {
        std::vector<uint8_t> example_data{0,1,2,3,4,5,5,6,7,7,8,8};
        constexpr qoi::Description desc{
            .width=2,
            .height=2,
            .channels=3,
            .colorspace=0
        };
        return qoi::Qoi<DefaultQoiConfig, DefaultQoiConfig{eh}>::encode(example_data, desc);
    }
    static_assert(!ValidEncode<ErrorHandling::TreatAsMonadic>().empty());
    static_assert(ValidEncode<ErrorHandling::Optional>().has_value());
#if QOI_HAS_EXPECTED
    static_assert(ValidEncode<ErrorHandling::Expected>().has_value());
#endif
    constexpr int ConstexprTest(const std::vector<uint8_t>& example_data)
    {
        constexpr auto eh = qoi::ErrorHandling::Optional;
        using Q = qoi::Qoi<qoi::DefaultQoiConfig, qoi::DefaultQoiConfig{eh}>;
        constexpr qoi::Description desc{
            .width=2,
            .height=2,
            .channels=3,
            .colorspace=0
        };
        // Just check for UB
        {
            const auto [a, b] = Q::decode(example_data);
            if (a.has_value())
            {
                if (a->size() == 0)
                {
                    return 4;
                }
                if (b.width * b.height * b.channels != (*a).size())
                {
                    return 5;
                }
            }
        }
        auto encoded = Q::encode(example_data, desc);
        if (!encoded.has_value()) {
            return 1;
        }
        const auto [decoded, desc_out] = Q::decode(*encoded);
        if (!decoded.has_value())
        {
            return 2;
        }
        if (decoded != example_data)
        {
            return 3;
        }
        return 0;
    }

    inline void RuntimeTest(const std::vector<uint8_t>& example_data)
    {
        constexpr auto eh = qoi::ErrorHandling::Optional;
        using Q = qoi::Qoi<qoi::DefaultQoiConfig, qoi::DefaultQoiConfig{eh}>;
        constexpr qoi::Description desc{
            .width=2,
            .height=2,
            .channels=3,
            .colorspace=0
        };
        auto encoded = Q::encode(example_data, desc);
        if (!encoded.has_value()) {
            std::cout << "encode did not create valid value\n";
        }
        else {
            std::cout << "Encoded size: " << (*encoded).size() << "\n";
        }

        const auto [decoded, desc_out] = Q::decode(*encoded);
        if (!decoded.has_value())
        {
            std::cout << "Decode was unsuccessful \n";
        }
        if (decoded != example_data)
        {
            std::cout << "round trip was not successful\n";
        }
    }
} // namespace

int main()
{
#define Both( ... ) RuntimeTest( __VA_ARGS__ ); static_assert(ConstexprTest( __VA_ARGS__ ) == 0)

    Both({0,1,2,3,4,5,5,6,7,7,8,8});
    Both({128,128,128,3,4,5,5,6,7,7,8,8});
    Both({128,128,128,255,255,255,5,6,7,7,8,8});
    static_assert(ConstexprTest({0x32,0x32,0x32,0xf0,0x41,0xf0}) == 1);
    static_assert(ConstexprTest({
        0x71,0x6f,0x69,0x66,0x00,0x05,0x00,0x00,0x0,
        0x00,0x00,0xe1,0x03,0x00,0x00,0xe1,0x03,0x0
    }) == 1);
}
