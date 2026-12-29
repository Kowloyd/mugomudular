#include "TestFramework.h"

/** Usage: mm_tests [suite]. Without an argument every suite runs. */
int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    int run = 0;

    for (const auto& test : mmtest::cases())
    {
        if (! only.empty() && test.suite != only)
            continue;

        const auto before = mmtest::failures();
        test.body();
        ++run;
        std::cout << (mmtest::failures() == before ? "  ok    " : "  FAIL  ") << test.suite << ": " << test.name << std::endl;
    }

    std::cout << run << " tests, " << mmtest::failures() << " failed checks\n";
    return run > 0 && mmtest::failures() == 0 ? 0 : 1;
}
