// Must stay the first include: the parallel path must not depend on what the including
// file happened to include before.
#include "cyberfluids/backend/cpu.hpp"

#include <version>

#include "testing.hpp"

#if defined(__cpp_lib_parallel_algorithm) && !defined(CYBERFLUIDS_FORCE_SERIAL)
constexpr bool expectParallel = true;
#else
constexpr bool expectParallel = false;
#endif

int main() {
    CF_CHECK(cyberfluids::backend::Cpu::parallel == expectParallel);
    return cftest::failures;
}
