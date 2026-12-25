#pragma once

#include <iostream>
#include <stdexcept>
#include <string>

#define CHECK(condition) \
    do { \
        if (!(condition)) \
            throw std::runtime_error(std::to_string(__LINE__) + ": " #condition); \
    } while (false)

template <typename Call> bool throws(Call &&call) {
    try {
        call();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}

template <typename Run> int run_checks(Run &&run) {
    try {
        run();
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
