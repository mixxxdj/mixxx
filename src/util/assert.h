#pragma once

#include <QtDebug>

static constexpr const char* kDebugAssertPrefix = "DEBUG ASSERT";

#ifdef MUXXX_DEBUG_ASSERTIONS_ENABLED
inline void muxxx_debug_assert(const char* assertion, const char* file, int line, const char* function) {
    qCritical("%s: \"%s\" in function %s at %s:%d", kDebugAssertPrefix, assertion, function, file, line);
}
#endif

#ifdef MUXXX_DEBUG_ASSERTIONS_ENABLED
inline bool muxxx_debug_assert_return_true(const char* assertion,
        const char* file,
        int line,
        const char* function) {
    muxxx_debug_assert(assertion, file, line, function);
    return true;
}
#endif

inline void muxxx_release_assert(const char* assertion, const char* file, int line, const char* function) {
    qFatal("ASSERT: \"%s\" in function %s at %s:%d", assertion, function, file, line);
}

// These macros provide the demangled function name (including helpful template
// type information) and are supported on every version of GCC, Clang, and MSVC
// that Muxxx supports.
#if defined(_MSC_VER)
#define ASSERT_FUNCTION __FUNCSIG__
#else
#define ASSERT_FUNCTION __PRETTY_FUNCTION__
#endif

/// If cond is false, produces a fatal assertion and quits ungracefully. Think
/// very hard before using this -- this should only be for the most dire of
/// situations where we know Muxxx cannot take any action without potentially
/// corrupting user data. Handle errors gracefully whenever possible.
#define RELEASE_ASSERT(cond)                                                  \
    do                                                                        \
        if (!static_cast<bool>(cond)) [[unlikely]] {                          \
            muxxx_release_assert(#cond, __FILE__, __LINE__, ASSERT_FUNCTION); \
        }                                                                     \
    while (0)

/// Verifies that `cond` evaluates to `true` in debug builds. If not, a
/// critical error message is printed. If Muxxx is built with
/// `MUXXX_DEBUG_ASSERTIONS_FATAL`, the process is terminated or
/// it breaks with SIGINT under gdb with command line option
/// --debug-assert-break
///
/// This macro expands to no runtime code in release builds. At compile time
/// `cond` is however verified to be convertible to `bool`.
/// Be careful of the common mistake with assertions:
///   `DEBUG_ASSERT(doSomething());`
/// `doSomething()` is never called, in In release builds.
#ifdef MUXXX_DEBUG_ASSERTIONS_ENABLED
#define DEBUG_ASSERT(cond)                                                  \
    do                                                                      \
        if (!static_cast<bool>(cond)) [[unlikely]] {                        \
            muxxx_debug_assert(#cond, __FILE__, __LINE__, ASSERT_FUNCTION); \
        }                                                                   \
    while (0)
#else
#define DEBUG_ASSERT(cond)                                                \
    do {                                                                  \
        [[maybe_unused]] std::size_t s = sizeof(static_cast<bool>(cond)); \
    } while (0)
#endif

/// Same as DEBUG_ASSERT, but if MUXXX_DEBUG_ASSERTIONS_FATAL is disabled run
/// the specified fallback function. In most cases you should probably use
/// this rather than DEBUG_ASSERT. Only use DEBUG_ASSERT if there is no
/// appropriate fallback.
///
/// Use it like:
///   VERIFY_OR_DEBUG_ASSERT(value.is_valid()) { value = some_default; }
///
/// Note that the check and fallback will be included in release builds.
#ifdef MUXXX_DEBUG_ASSERTIONS_ENABLED
#define VERIFY_OR_DEBUG_ASSERT(cond)            \
    if (Q_UNLIKELY(!static_cast<bool>(cond)) && \
            muxxx_debug_assert_return_true(#cond, __FILE__, __LINE__, ASSERT_FUNCTION))
#else
#define VERIFY_OR_DEBUG_ASSERT(cond) if (!static_cast<bool>(cond)) [[unlikely]]
#endif
