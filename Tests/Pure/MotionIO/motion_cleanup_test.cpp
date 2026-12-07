#include "Pure/TestSupport.hpp"

#include "MotionIO/MotionNormalization.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/constants.hpp>

#include <cmath>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Rig;

static MotionJointId JHip() { return SemanticRoleKey(SemanticRoles::Hip, Laterality::Center, 0); }
static MotionJointId JHand() { return SemanticRoleKey(SemanticRoles::Wrist, Laterality::Left, std::nullopt); }

static MotionClip MakeBaseClip(size_t n=60, double fps=30.0)
{
    MotionClip c; c.Name="base";
    c.Units.Unit=DistanceUnit::Meters; c.Units.MetersPerUnit=1.0; c.Units.NormalizedToMeters=true;
    c.Capabilities.HasTimestamps=true; c.Capabilities.HasJointPositions=true; c.Capabilities.HasRootPosition=true; c.Capabilities.HasConfidence=true; c.Capabilities.HasUnitMetadata=true;
    for (size_t i=0;i<n;++i) {
        double t = i / fps;
        float x = static_cast<float>(0.5 * std::sin(2.0 * 3.141592653589793 * 0.5 * t)); // smooth 0.5Hz motion
        MotionFrame f; f.TimestampSeconds=t;
        MotionRootSample r; r.Position=glm::vec3(x,1.0f,0.0f); f.Root=r;
        MotionJointSample j; j.Joint=JHip(); j.Position=glm::vec3(x,1.0f,0.1f); j.Confidence=1.0f; f.Joints.push_back(j);
        c.Frames.push_back(std::move(f));
    }
    return c;
}

static MotionClip AddJitter(const MotionClip& in, float amp, uint32_t seed=123)
{
    MotionClip c=in; std::mt19937 rng(seed); std::uniform_real_distribution<float> d(-amp, amp);
    for (auto& f: c.Frames) {
        for (auto& j: f.Joints) if (j.Position) { j.Position->x += d(rng); j.Position->y += d(rng)*0.2f; j.Position->z += d(rng)*0.2f; }
        if (f.Root && f.Root->Position) { f.Root->Position->x += d(rng); }
    }
    return c;
}

int main()
{
    PureTest::Checks c;

    c.Section("08-147 smoothing reduces jitter");
    {
        MotionClip base = MakeBaseClip(90,30.0);
        MotionClip noisy = AddJitter(base, 0.03f);
        auto before = ComputeMotionQualityMetrics(noisy, &base);
        MotionSmoothOptions opt; opt.Filter=MotionSmoothFilter::OneEuro; opt.MinCutoff=1.0; opt.Beta=0.05; opt.DerivativeCutoff=1.0;
        auto sr = SmoothMotionClip(noisy, opt);
        c.Check(sr.Ok(), "smooth ok");
        auto after = ComputeMotionQualityMetrics(sr.Value.Clip, &base);
        double reduction = before.AccelerationStdDev > 1e-12 ? (before.AccelerationStdDev - after.AccelerationStdDev) / before.AccelerationStdDev : 0.0;
        const double maxDisplacementThreshold = 0.25; // configurable acceptance threshold
        c.Check(reduction >= 0.50, "jitter reduced >=50%");
        c.Check(after.MaxDisplacement <= maxDisplacementThreshold, "max displacement within configurable threshold");
        c.Check(sr.Value.FilteredSamples > 0, "filtered samples reported");
        std::cout << "jitter reduction=" << reduction << " maxDisp=" << after.MaxDisplacement << " threshold=" << maxDisplacementThreshold << "\n";
    }

    c.Section("08-147 conservative smoothing preserves valid motion");
    {
        MotionClip base = MakeBaseClip(60,30.0);
        auto before = ComputeMotionQualityMetrics(base, &base);
        MotionSmoothOptions opt; opt.MinCutoff=2.0; opt.Beta=0.01;
        auto sr = SmoothMotionClip(base, opt);
        c.Check(sr.Ok(), "smooth clean ok");
        auto after = ComputeMotionQualityMetrics(sr.Value.Clip, &base);
        std::cout << "clean maxDisp=" << after.MaxDisplacement << "\n"; c.Check(after.MaxDisplacement < 0.15, "clean motion preserved");
        c.Check(after.AccelerationStdDev <= before.AccelerationStdDev * 1.5 + 1e-6, "no major jitter inflation");
    }

    c.Section("08-147 Butterworth optional");
    {
        MotionClip base = MakeBaseClip(90,30.0);
        MotionClip noisy = AddJitter(base, 0.02f, 7);
        MotionSmoothOptions opt; opt.Filter=MotionSmoothFilter::ButterworthLowPass2; opt.CutoffHz=2.0; opt.SampleRateHz=30.0;
        auto sr = SmoothMotionClip(noisy, opt);
        c.Check(sr.Ok(), "butterworth ok");
        auto before = ComputeMotionQualityMetrics(noisy, &base);
        auto after = ComputeMotionQualityMetrics(sr.Value.Clip, &base);
        double reduction = before.AccelerationStdDev > 1e-12 ? (before.AccelerationStdDev - after.AccelerationStdDev) / before.AccelerationStdDev : 0.0;
        c.Check(reduction >= 0.30, "butterworth reduces jitter");
        // irregular timestamps rejected
        MotionClip irr = base;
        irr.Frames[5].TimestampSeconds += 0.01; // makes dt irregular beyond 5%
        auto bad = SmoothMotionClip(irr, opt);
        c.Check(!bad.Ok(), "butterworth rejects irregular timestamps");
    }

    c.Section("08-147 gap filling");
    {
        MotionClip clip = MakeBaseClip(30,30.0);
        clip.Capabilities.HasJointRotations=true;
        for (size_t i=10;i<=12;++i) {
            for (auto& j: clip.Frames[i].Joints) if (j.Joint==JHip()) { j.Confidence = 0.1f; }
        }
        MotionGapFillOptions opt; opt.MinConfidence=0.5f; opt.MaxGapDurationSeconds=0.2;
        auto gr = FillLowConfidenceGaps(clip, opt);
        c.Check(gr.Ok(), "gap fill ok");
        c.Check(gr.Value.ReconstructedSamples > 0, "reconstructed samples");
        c.Check(gr.Value.Filled, "filled flag");
        // should have interpolated confidence/position
        bool midHasPos=false; for (auto& j: gr.Value.Clip.Frames[11].Joints) if (j.Joint==JHip() && j.Position) midHasPos=true;
        c.Check(midHasPos, "gap frame has position");

        // long gap not filled
        MotionClip longGap = MakeBaseClip(60,30.0);
        for (size_t i=10;i<=30;++i) for (auto& j: longGap.Frames[i].Joints) if (j.Joint==JHip()) j.Confidence=0.0f;
        MotionGapFillOptions opt2; opt2.MinConfidence=0.5f; opt2.MaxGapDurationSeconds=0.1;
        auto gr2 = FillLowConfidenceGaps(longGap, opt2);
        c.Check(gr2.Ok(), "long gap processed");
        c.Check(gr2.Value.UnfilledGaps > 0, "long gap unfilled");
    }

    c.Section("08-147 outlier rejection");
    {
        MotionClip clip = MakeBaseClip(60,30.0);
        // inject outlier
        for (auto& j: clip.Frames[20].Joints) if (j.Joint==JHip() && j.Position) j.Position->x += 2.0f;
        MotionOutlierOptions opt; opt.MaxPositionVelocity=5.0; opt.MaxPositionAcceleration=200.0; opt.Policy=MotionOutlierPolicy::InterpolateIfPossible;
        auto orr = RejectMotionOutliers(clip, opt);
        c.Check(orr.Ok(), "outlier ok");
        c.Check(orr.Value.OutliersDetected > 0, "outlier detected");
        c.Check(orr.Value.OutliersTreated > 0, "outlier treated");
        // treated value should be close to neighbors
        for (auto& j: orr.Value.Clip.Frames[20].Joints) if (j.Joint==JHip() && j.Position) c.Check(std::abs(j.Position->x) < 0.6f, "outlier corrected");

        // detect only
        MotionOutlierOptions det; det.MaxPositionVelocity=5.0; det.Policy=MotionOutlierPolicy::DetectOnly;
        auto dr = RejectMotionOutliers(clip, det);
        c.Check(dr.Ok() && dr.Value.OutliersDetected>0 && dr.Value.OutliersTreated==0, "detect only");

        // angular velocity outlier
        MotionClip rc = MakeBaseClip(60,30.0);
        rc.Capabilities.HasJointRotations=true;
        for (auto& f: rc.Frames) for (auto& j: f.Joints) j.Rotation = glm::quat(1,0,0,0);
        for (auto& j: rc.Frames[20].Joints) if (j.Joint==JHip()) j.Rotation = glm::angleAxis(2.5f, glm::vec3(0,1,0));
        MotionOutlierOptions aopt; aopt.MaxAngularVelocityRadPerSec=10.0; aopt.Policy=MotionOutlierPolicy::InterpolateIfPossible;
        auto ar = RejectMotionOutliers(rc, aopt);
        c.Check(ar.Ok() && ar.Value.OutliersDetected>0, "angular outlier detected");
    }

    c.Section("08-147 no mutation on failure");
    {
        MotionClip bad; // empty
        auto s = SmoothMotionClip(bad, {});
        c.Check(!s.Ok(), "smooth empty fails");
        auto g = FillLowConfidenceGaps(bad, {});
        c.Check(!g.Ok(), "gap fill empty fails");
        auto o = RejectMotionOutliers(bad, {});
        c.Check(!o.Ok(), "outlier empty fails");
    }

    c.Section("08-147 capabilities preserved");
    {
        MotionClip clip = MakeBaseClip(30,30.0);
        clip.Capabilities.HasJointRotations=true;
        for (auto& f: clip.Frames) for (auto& j: f.Joints) j.Rotation = glm::quat(1,0,0,0);
        auto sr = SmoothMotionClip(clip, {});
        c.Check(sr.Ok(), "smooth caps ok");
        c.Check(sr.Value.Clip.Capabilities.HasJointPositions == clip.Capabilities.HasJointPositions, "pos cap preserved");
        c.Check(sr.Value.Clip.Capabilities.HasTimestamps, "ts cap preserved");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
