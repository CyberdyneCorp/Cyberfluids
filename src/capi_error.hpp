#pragma once

#include <exception>
#include <string>
#include <utility>

namespace cyberfluids::capi {

/// The message behind cf_last_error(), one per thread.
inline thread_local std::string lastError;

/// Run `body`, converting any exception into `failure` plus cf_last_error().
template <class R, class Body>
R guarded(R failure, Body&& body) noexcept {
    try {
        return std::forward<Body>(body)();
    } catch (const std::exception& e) {
        lastError = e.what();
    } catch (...) {
        lastError = "unknown error";
    }
    return failure;
}

}  // namespace cyberfluids::capi
