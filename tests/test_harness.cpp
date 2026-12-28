/// The test harness itself: a value that is not a number must fail a comparison.

#include <cmath>

#include "testing.hpp"

int main() {
    std::printf("The next FAIL line is expected.\n");
    CF_CHECK_CLOSE(std::nan(""), 0.0, 1.0);
    const bool caught = cftest::failures == 1;
    std::printf(caught ? "harness: all checks passed\n" : "harness: a NaN passed a comparison\n");
    return caught ? 0 : 1;
}
