#include "Pure/TestSupport.hpp"

#include "Animation/AnimationCurve.hpp"

#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace
{
    bool NearlyEqual(float a, float b, float eps = 1e-5f)
    {
        return std::fabs(a - b) <= eps;
    }
}

namespace PureTest
{
    void RunAnimationTests(Checks& checks)
    {
        checks.Section("Animation - AnimationCurve");

        AnimationCurve curve;
        checks.Check(curve.IsEmpty(), "anim: curve starts empty");
        checks.Check(curve.Evaluate(0.0).has_value() == false, "anim: empty curve evaluate returns no value");

        checks.Check(curve.AddPoint(0.0, 0.0f), "anim: add point t=0");
        checks.Check(curve.AddPoint(1.0, 10.0f), "anim: add point t=1");
        checks.Check(curve.AddPoint(2.0, 20.0f), "anim: add point t=2");
        checks.Check(curve.GetPointCount() == 3, "anim: point count is 3");

        // Exact points
        auto v0 = curve.Evaluate(0.0);
        auto v1 = curve.Evaluate(1.0);
        auto v2 = curve.Evaluate(2.0);
        checks.Check(v0.has_value() && NearlyEqual(*v0, 0.0f), "anim: evaluate t=0 == 0");
        checks.Check(v1.has_value() && NearlyEqual(*v1, 10.0f), "anim: evaluate t=1 == 10");
        checks.Check(v2.has_value() && NearlyEqual(*v2, 20.0f), "anim: evaluate t=2 == 20");

        // Linear interpolation
        auto vm = curve.Evaluate(0.5);
        checks.Check(vm.has_value() && NearlyEqual(*vm, 5.0f), "anim: interpolate t=0.5 == 5");
        auto vm2 = curve.Evaluate(1.25);
        checks.Check(vm2.has_value() && NearlyEqual(*vm2, 12.5f), "anim: interpolate t=1.25 == 12.5");

        // Clamping
        auto vBefore = curve.Evaluate(-10.0);
        auto vAfter = curve.Evaluate(10.0);
        checks.Check(vBefore.has_value() && NearlyEqual(*vBefore, 0.0f), "anim: clamp before first key");
        checks.Check(vAfter.has_value() && NearlyEqual(*vAfter, 20.0f), "anim: clamp after last key");

        // Duplicate time at last point overwrites value (AddPoint contract)
        AnimationCurve dupCurve;
        checks.Check(dupCurve.AddPoint(0.0, 1.0f), "anim: dup setup t=0");
        checks.Check(dupCurve.AddPoint(1.0, 2.0f), "anim: dup setup t=1");
        checks.Check(dupCurve.AddPoint(1.0, 5.0f), "anim: duplicate last time overwrites");
        checks.Check(dupCurve.GetPointCount() == 2, "anim: duplicate last time does not grow");
        auto vDup = dupCurve.Evaluate(1.0);
        checks.Check(vDup.has_value() && NearlyEqual(*vDup, 5.0f), "anim: overwritten value at t=1 == 5");

        // Invalid inputs rejected
        checks.Check(!curve.AddPoint(std::numeric_limits<double>::quiet_NaN(), 1.0f), "anim: NaN time rejected");
        checks.Check(!curve.AddPoint(3.0, std::numeric_limits<float>::infinity()), "anim: Inf value rejected");

        // SetPoints sorts and dedups by time
        AnimationCurve sorted;
        const std::vector<AnimationCurvePoint> pts = {
            {2.0, 2.0f}, {0.0, 0.0f}, {1.0, 1.0f}, {1.0, 100.0f}
        };
        checks.Check(sorted.SetPoints(pts), "anim: SetPoints accepts valid points");
        checks.Check(sorted.GetPointCount() == 3, "anim: SetPoints sorts and dedups");
        AnimationCurvePoint p1;
        checks.Check(sorted.GetPoint(1, p1) && NearlyEqual(p1.Value, 100.0f), "anim: duplicate time keeps last value");
        auto vs = sorted.Evaluate(0.5);
        checks.Check(vs.has_value() && NearlyEqual(*vs, 50.0f), "anim: evaluate on sorted/deduped curve");
    }
}
