#include "Pure/TestSupport.hpp"

#include <exception>
#include <iostream>
#include <vector>

namespace PureTest
{
    void RunRigTests(Checks& checks);
    void RunAnimationTests(Checks& checks);
    void RunSkeletonProfileTests(Checks& checks);
}

int main(int argc, char** argv)
{
    // Optional negative-propagation check: --force-fail makes the runner return failure.
    // Used only for controlled CTest propagation verification; not a default test case.
    bool forceFail = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::string(argv[i]) == "--force-fail")
            forceFail = true;
    }

    PureTest::Checks checks;
    std::cout << "KomaEnginePureTests\n";

    struct Group
    {
        const char* Name;
        void (*Fn)(PureTest::Checks&);
    };

    const std::vector<Group> groups = {
        {"Rig", PureTest::RunRigTests},
        {"Animation", PureTest::RunAnimationTests},
        {"RigData", PureTest::RunSkeletonProfileTests},
    };

    for (const Group& g : groups)
    {
        checks.Section(g.Name);
        try
        {
            g.Fn(checks);
        }
        catch (const std::exception& ex)
        {
            checks.Check(false, std::string(g.Name) + " threw std::exception: " + ex.what());
        }
        catch (...)
        {
            checks.Check(false, std::string(g.Name) + " threw unknown exception");
        }
    }

    if (forceFail)
    {
        checks.Section("ForcedFailure");
        checks.Check(false, "Forced failure for CTest propagation verification");
    }

    std::cout << "\nSummary: " << checks.Passed << " passed, " << checks.Failed << " failed, "
              << checks.Total() << " total\n";

    if (checks.Failed != 0)
    {
        std::cout << "RESULT: FAIL\n";
        return 1;
    }

    std::cout << "RESULT: PASS\n";
    return 0;
}
