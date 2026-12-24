#pragma once
#include <cstdio>
#include <cstdlib>

// CHECK(condition) or CHECK(condition, "printf text", values...)
#define CHECK(condition, ...) \
    ((condition) ? (void)0 : monad_test::Fail(__FILE__, __LINE__, #condition, ##__VA_ARGS__))

namespace monad_test {

template <typename... Args>
[[noreturn]] void Fail(const char* file, int line, const char* condition, const char* format = "%s", Args... args) {
    std::printf("FAILED %s:%d: %s  ", file, line, condition);
    if constexpr (sizeof...(args) == 0)
        std::printf("%s", format[0] == '%' ? "" : format);
    else
        std::printf(format, args...);
    std::printf("\n");
    std::fflush(stdout);  // threads that still run can crash the exit, which would lose the message
    std::exit(1);
}

}  // namespace monad_test
