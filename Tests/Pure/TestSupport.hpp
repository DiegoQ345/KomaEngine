#pragma once

#include <cmath>
#include <iostream>
#include <string>

namespace PureTest
{
    struct Checks
    {
        int Passed = 0;
        int Failed = 0;

        bool Check(bool condition, const std::string& name)
        {
            if (condition)
            {
                ++Passed;
                std::cout << "[PASS] " << name << "\n";
            }
            else
            {
                ++Failed;
                std::cerr << "[FAIL] " << name << "\n";
            }
            return condition;
        }

        void Section(const std::string& name) const
        {
            std::cout << "\n== " << name << " ==\n";
        }

        int Total() const { return Passed + Failed; }
    };

    using TestFn = void (*)(Checks&);

    struct TestCase
    {
        const char* Name;
        TestFn Fn;
    };
}
