// The tests' one tool: CHECK, which counts what fails and says where.
#pragma once
#include <iostream>

inline int failures = 0;

#define CHECK(condition)                                                                    \
    do {                                                                                    \
        if (!(condition)) {                                                                 \
            ++failures;                                                                     \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " << #condition << " is false\n"; \
        }                                                                                   \
    } while (0)

inline int result(const char* name) {
    std::cout << name << ": " << (failures ? "FAILED" : "ok") << "\n";
    return failures ? 1 : 0;
}
