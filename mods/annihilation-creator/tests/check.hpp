// The tests' one tool: CHECK, which counts what fails and says where.
#pragma once
#include <iostream>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
// What the debug library finds is written down and ends the test, where it would wait in a box to be pressed.
inline const bool kNoBoxes = [] {
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG);
    return true;
}();
#endif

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
