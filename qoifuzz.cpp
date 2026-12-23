#include "tests/qoi_tests.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    return qoi::tests::DoAll({data, size}) > 0 ? 0 : -1;
}
