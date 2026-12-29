#pragma once

#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

/** A deliberately small test runner, so the core has no third-party dependency. */
namespace mmtest
{

struct Case
{
    std::string suite, name;
    std::function<void()> body;
};

inline std::vector<Case>& cases()
{
    static std::vector<Case> all;
    return all;
}

inline int& failures()
{
    static int count = 0;
    return count;
}

struct Registrar
{
    Registrar (const char* suite, const char* name, std::function<void()> body)
    {
        cases().push_back ({ suite, name, std::move (body) });
    }
};

inline void report (bool ok, const std::string& what, const char* file, int line)
{
    if (! ok)
    {
        ++failures();
        std::cout << "    FAILED " << file << ':' << line << "  " << what << '\n';
    }
}

} // namespace mmtest

#define MM_CONCAT2(a, b) a##b
#define MM_CONCAT(a, b) MM_CONCAT2 (a, b)
#define MM_TEST(suite, name)                                                                      \
    static void MM_CONCAT (testBody, __LINE__)();                                                 \
    static const mmtest::Registrar MM_CONCAT (testReg, __LINE__) (suite, name, &MM_CONCAT (testBody, __LINE__)); \
    static void MM_CONCAT (testBody, __LINE__)()

#define CHECK(condition) mmtest::report (static_cast<bool> (condition), #condition, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, tolerance)                                                               \
    do {                                                                                          \
        const double va = static_cast<double> (a), vb = static_cast<double> (b);                  \
        mmtest::report (std::abs (va - vb) <= (tolerance),                                        \
                        std::string (#a " ~ " #b ": ") + std::to_string (va) + " vs " + std::to_string (vb), \
                        __FILE__, __LINE__);                                                      \
    } while (false)
