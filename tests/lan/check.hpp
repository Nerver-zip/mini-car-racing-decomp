#pragma once

#include <cstdlib>
#include <iostream>

#define REQUIRE(...)                                                                               \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::cerr << __FILE__ << ':' << __LINE__ << " failed " << #__VA_ARGS__ << '\n';        \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)
