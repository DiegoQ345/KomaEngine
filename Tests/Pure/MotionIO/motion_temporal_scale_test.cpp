#include "Pure/TestSupport.hpp"

#include "MotionIO/MotionNormalization.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Rig;

static bool Near(double a, double b, double eps=1e-6) { return std::abs(a-b) <= eps; }
static bool NearF(float a, float b, float eps=1e-4f) { return std::abs(a-b) <= eps; }
static bool VecNear(const glm::vec3& a, const glm::vec3& b, float eps=1e-4f) { return NearF(a.x,b.x,eps)&&NearF(a.y,b.y,eps)&&NearF(a.z,b.z,eps); }
static bool QuatNear(const glm::quat& a, const glm::quat& b, float eps=1e-4f) {
    glm::quat na=glm::normalize(a), nb=glm::normalize(b);
    return std::abs(glm::dot(na,nb)) >= 1.0f - eps;
}

static MotionJointId JHip() { return SemanticRoleKey(SemanticRoles::Hip, Laterality::Center, 0); }
static MotionJointId JHead() { return SemanticRoleKey(SemanticRoles::Head, Laterality::Center, std::nullopt); }

static MotionClip MakeBaseClipMeters()
{
    MotionClip c;
    c.Name = "base";
    c.Units.Unit = DistanceUnit::Meters;
    c.Units.MetersPerUnit = 1.0;
    c.Units.NormalizedToMeters = true;
    c.Capabilities.HasTimestamps = true;
    c.Capabilities.HasJointPositions = true;
    c.Capabilities.HasJointRotations = true;
    c.Capabilities.HasRootPosition = true;
    c.Capabilities.HasRootRotation = true;
    c.Capabilities.HasConfidence = true;
    c.Capabilities.HasUnitMetadata = true;
    for (int i=0;i<5;++i) {
        MotionFrame f; f.TimestampSeconds = i * 0.1;
        MotionRootSample r; r.Position = glm::vec3(0.0f, 1.0f + i*0.01f, 0.0f); r.Rotation = glm::quat(1,0,0,0);
        f.Root = r;
        MotionJointSample hip; hip.Joint = JHip(); hip.Position = glm::vec3(0,1.0f,0); hip.Rotation = glm::quat(1,0,0,0); hip.Confidence = 1.0f;
        MotionJointSample head; head.Joint = JHead(); head.Position = glm::vec3(0,1.8f,0); head.Rotation = glm::quat(1,0,0,0); head.Confidence = 0.9f;
        f.Joints = {hip, head};
        c.Frames.push_back(f);
    }
    return c;
}

int main()
{
    PureTest::Checks c;

    // --- Units ---
    c.Section("08-146 units");
    {
        MotionClip cm = MakeBaseClipMeters();
        cm.Units.Unit = DistanceUnit::Centimeters; cm.Units.MetersPerUnit = 0.01; cm.Units.NormalizedToMeters = false;
        for (auto& f: cm.Frames) { if (f.Root && f.Root->Position) *f.Root->Position *= 100.0f; for (auto& j: f.Joints) if (j.Position) *j.Position *= 100.0f; }
        auto r = NormalizeMotionUnits(cm, {});
        c.Check(r.Ok(), "cm->m ok");
        c.Check(r.Value.UnitsNormalized, "cm normalized");
        c.Check(NearF(r.Value.Clip.Frames[0].Joints[1].Position->y, 1.8f, 1e-3f), "cm head height");
        c.Check(r.Value.Clip.Units.Unit == DistanceUnit::Meters, "unit meters");
        c.Check(r.Value.Clip.Units.NormalizedToMeters, "normalized flag");

        MotionClip mm = MakeBaseClipMeters();
        mm.Units.Unit = DistanceUnit::Millimeters; mm.Units.MetersPerUnit = 0.001; mm.Units.NormalizedToMeters = false;
        for (auto& f: mm.Frames) { if (f.Root && f.Root->Position) *f.Root->Position *= 1000.0f; for (auto& j: f.Joints) if (j.Position) *j.Position *= 1000.0f; }
        auto rmm = NormalizeMotionUnits(mm, {});
        c.Check(rmm.Ok() && NearF(rmm.Value.Clip.Frames[0].Joints[1].Position->y, 1.8f, 1e-3f), "mm->m");

        MotionClip m = MakeBaseClipMeters();
        auto rm = NormalizeMotionUnits(m, {});
        c.Check(rm.Ok(), "m->m ok");
        c.Check(rm.Value.WasAlreadyNormalized || !rm.Value.UnitsNormalized, "m no double conversion");

        // unknown
        MotionClip unk = MakeBaseClipMeters(); unk.Units.Unit = DistanceUnit::Unknown; unk.Units.MetersPerUnit.reset(); unk.Units.NormalizedToMeters = false;
        auto ru = NormalizeMotionUnits(unk, {});
        c.Check(!ru.Ok(), "unknown units rejected");

        // invalid
        MotionClip bad = MakeBaseClipMeters(); bad.Units.MetersPerUnit = -1.0; bad.Units.NormalizedToMeters = false;
        auto rb = NormalizeMotionUnits(bad, {});
        c.Check(!rb.Ok(), "invalid MetersPerUnit rejected");

        // double conversion guard
        auto r2 = NormalizeMotionUnits(r.Value.Clip, {});
        c.Check(r2.Ok() && r2.Value.WasAlreadyNormalized, "double conversion guarded");

        // rotations/confidence unchanged
        auto r3 = NormalizeMotionUnits(cm, {});
        c.Check(QuatNear(*r3.Value.Clip.Frames[0].Joints[0].Rotation, *cm.Frames[0].Joints[0].Rotation,1e-6f), "unit rot unchanged");
        c.Check(NearF(*r3.Value.Clip.Frames[0].Joints[0].Confidence, *cm.Frames[0].Joints[0].Confidence,1e-6f), "unit conf unchanged");
    }

    // --- Body scale ---
    c.Section("08-146 body scale");
    {
        MotionClip clip = MakeBaseClipMeters();
        // known height: 1.8 -> 1.6
        MotionBodyScaleOptions opt; opt.Mode = MotionBodyScaleMode::KnownHeight; opt.SourceHeight = 1.8; opt.TargetHeight = 1.6;
        auto r = NormalizeMotionBodyScale(clip, opt);
        c.Check(r.Ok(), "height scale ok");
        c.Check(Near(r.Value.AppliedScale, 1.6/1.8, 1e-12), "height factor");
        c.Check(NearF(r.Value.Clip.Frames[0].Joints[1].Position->y, 1.6f, 1e-4f), "height applied");
        c.Check(NearF(r.Value.Clip.Frames[0].Root->Position->y, 1.0f * (1.6f/1.8f), 1e-4f), "root scaled");
        c.Check(QuatNear(*r.Value.Clip.Frames[0].Joints[0].Rotation, *clip.Frames[0].Joints[0].Rotation,1e-6f), "scale rot unchanged");
        c.Check(NearF(*r.Value.Clip.Frames[0].Joints[0].Confidence, *clip.Frames[0].Joints[0].Confidence,1e-6f), "scale conf unchanged");
        c.Check(r.Value.Clip.Units.BodyScaleApplied, "body scale flag");

        // segment length
        MotionBodyScaleOptions sopt; sopt.Mode = MotionBodyScaleMode::SegmentLength; sopt.SourceLength = 0.5; sopt.TargetLength = 0.25;
        auto rs = NormalizeMotionBodyScale(clip, sopt);
        c.Check(rs.Ok() && NearF(rs.Value.Clip.Frames[0].Joints[1].Position->y, 0.9f, 1e-4f), "segment scale");

        // invalid
        MotionBodyScaleOptions bad; bad.SourceHeight = 0; bad.TargetHeight = 1.6;
        c.Check(!NormalizeMotionBodyScale(clip, bad).Ok(), "zero source rejected");
        bad.SourceHeight = NAN; bad.TargetHeight = 1.6;
        c.Check(!NormalizeMotionBodyScale(clip, bad).Ok(), "nan rejected");
        MotionBodyScaleOptions noRef; noRef.SourceHeight = 1.0; noRef.TargetHeight = NAN;
        c.Check(!NormalizeMotionBodyScale(clip, noRef).Ok(), "missing/invalid ref rejected");

        // double apply
        auto r2 = NormalizeMotionBodyScale(r.Value.Clip, opt);
        c.Check(r2.Ok() && r2.Value.WasAlreadyApplied, "double body scale guarded");
    }

    // --- Time resampling ---
    c.Section("08-146 resampling");
    {
        // 25fps irregular -> 30fps, duration preserved within +/-1 frame
        MotionClip clip; clip.Name="irregular"; clip.Units=MakeBaseClipMeters().Units; clip.Capabilities=MakeBaseClipMeters().Capabilities;
        clip.Capabilities.HasConfidence = false;
        // 25 samples nominal 25fps = 0.96s duration? better: 1.0s duration with 25 intervals -> 26 samples at 0,0.04,...,1.0 but irregular
        std::vector<double> times = {0.0,0.03,0.09,0.11,0.16,0.21,0.24,0.29,0.33,0.37,0.41,0.45,0.49,0.53,0.57,0.61,0.66,0.70,0.74,0.78,0.82,0.86,0.90,0.94,0.97,1.0};
        for (size_t i=0;i<times.size();++i) {
            MotionFrame f; f.TimestampSeconds = times[i];
            MotionRootSample r; r.Position = glm::vec3(0.0f, 1.0f + static_cast<float>(times[i]), 0.0f);
            // rotation around Y increasing
            float ang = static_cast<float>(times[i] * 1.0);
            r.Rotation = glm::angleAxis(ang, glm::vec3(0,1,0));
            f.Root = r;
            MotionJointSample hip; hip.Joint = JHip(); hip.Position = glm::vec3(0,1.0f,0); hip.Rotation = glm::angleAxis(ang*0.5f, glm::vec3(1,0,0));
            f.Joints = {hip};
            clip.Frames.push_back(f);
        }

        MotionResampleOptions opt; opt.TargetFramesPerSecond = 30.0;
        auto rr = ResampleMotionClip(clip, opt);
        c.Check(rr.Ok(), "resample ok");
        c.Check(rr.Value.Resampled, "resampled flag");
        double inDur = clip.Frames.back().TimestampSeconds - clip.Frames.front().TimestampSeconds;
        double outDur = rr.Value.Clip.Frames.back().TimestampSeconds - rr.Value.Clip.Frames.front().TimestampSeconds;
        c.Check(std::abs(outDur - inDur) <= (1.0/30.0 + 1e-6), "duration preserved within 1 frame");
        c.Check(rr.Value.Clip.Frames.front().TimestampSeconds == 0.0, "start preserved");
        // monotonic
        bool mono=true; for (size_t i=1;i<rr.Value.Clip.Frames.size();++i) mono = mono && rr.Value.Clip.Frames[i].TimestampSeconds > rr.Value.Clip.Frames[i-1].TimestampSeconds;
        c.Check(mono, "strictly increasing");
        // positions interpolated: midpoint check
        c.Check(rr.Value.Clip.Frames.size() >= 30, "frame count reasonable");
        // no extrapolation
        for (auto& f : rr.Value.Clip.Frames) c.Check(f.TimestampSeconds >= 0.0 - 1e-9 && f.TimestampSeconds <= 1.0 + 1e-9, "no extrapolation");
        c.Check(rr.Value.InterpolatedSampleCount > 0, "interpolated samples reported");
    }

    // --- Time edge cases ---
    c.Section("08-146 time edge cases");
    {
        MotionClip one = MakeBaseClipMeters(); one.Frames.resize(1);
        auto r1 = ResampleMotionClip(one, {30.0});
        c.Check(r1.Ok(), "single sample ok");
        c.Check(r1.Value.Clip.Frames.size() == 1, "single sample count");

        MotionClip zero = MakeBaseClipMeters();
        zero.Frames.resize(2);
        zero.Frames[1].TimestampSeconds = 0.0; // duplicate - should reject
        zero.Frames[1].TimestampSeconds = 0.0;
        auto rz = ResampleMotionClip(zero, {30.0});
        c.Check(!rz.Ok(), "duplicate timestamps rejected");

        MotionClip bad = MakeBaseClipMeters(); bad.Frames[2].TimestampSeconds = bad.Frames[1].TimestampSeconds - 0.01;
        c.Check(!ResampleMotionClip(bad, {30.0}).Ok(), "unordered timestamps rejected");

        MotionClip inv = MakeBaseClipMeters();
        c.Check(!ResampleMotionClip(inv, {0.0}).Ok(), "invalid fps rejected");
        c.Check(!ResampleMotionClip(inv, {-30.0}).Ok(), "negative fps rejected");
    }

    // --- Missing data / confidence / SLERP ---
    c.Section("08-146 missing/confidence/slerp");
    {
        MotionClip clip; clip.Name="missing"; clip.Units=MakeBaseClipMeters().Units;
        clip.Capabilities.HasTimestamps=true; clip.Capabilities.HasJointPositions=true; clip.Capabilities.HasJointRotations=true; clip.Capabilities.HasConfidence=true; clip.Capabilities.HasUnitMetadata=true;
        for (int i=0;i<3;++i) {
            MotionFrame f; f.TimestampSeconds = i * 0.5;
            MotionJointSample j; j.Joint = JHip(); j.Position = glm::vec3(i,0,0); j.Rotation = glm::angleAxis((float)i*0.5f, glm::vec3(0,1,0)); j.Confidence = 0.5f + i*0.2f;
            // head missing in middle frame
            MotionJointSample h; h.Joint = JHead(); h.Position = glm::vec3(0,1.8f,0); h.Rotation = glm::quat(1,0,0,0); h.Confidence = 1.0f;
            f.Joints.push_back(j);
            if (i != 1) f.Joints.push_back(h);
            clip.Frames.push_back(f);
        }
        auto rr = ResampleMotionClip(clip, {4.0});
        c.Check(rr.Ok(), "resample with missing ok");
        c.Check(rr.Value.MissingSampleCount > 0, "missing samples reported");
        // no fabricated head in middle: frames near t=0.5 should either have no head or conservative absence
        bool anyFabricatedZero = false;
        for (auto& f : rr.Value.Clip.Frames) {
            for (auto& j : f.Joints) if (j.Joint == JHead() && j.Position.has_value()) {
                // if present, it must be interpolated from actual values (1.8), not zero
                if (NearF(j.Position->y, 0.0f, 1e-5f)) anyFabricatedZero = true;
            }
        }
        c.Check(!anyFabricatedZero, "no fabricated zero joint");

        // confidence clamped
        MotionClip cc = MakeBaseClipMeters();
        cc.Frames[0].Joints[0].Confidence = 0.0f; cc.Frames.back().Joints[0].Confidence = 1.0f;
        auto rc = ResampleMotionClip(cc, {20.0});
        c.Check(rc.Ok(), "confidence resample ok");
        bool confOk=true; for (auto& f: rc.Value.Clip.Frames) for (auto& j: f.Joints) if (j.Confidence.has_value()) confOk = confOk && *j.Confidence >= -1e-6f && *j.Confidence <= 1.0f+1e-6f;
        c.Check(confOk, "confidence bounded");
    }

    // --- Integration ---
    c.Section("08-146 integration");
    {
        // synthetic clip with known units, scale, irregular 25fps-like
        MotionClip clip; clip.Name="integration"; clip.Units.Unit = DistanceUnit::Centimeters; clip.Units.MetersPerUnit = 0.01; clip.Units.NormalizedToMeters=false;
        clip.Capabilities.HasTimestamps=true; clip.Capabilities.HasJointPositions=true; clip.Capabilities.HasRootPosition=true; clip.Capabilities.HasUnitMetadata=true;
        std::vector<double> times = {0.0,0.03,0.09,0.11,0.16,0.21,0.24,0.29,0.33,0.37,0.41,0.45,0.49,0.53,0.57,0.61,0.66,0.70,0.74,0.78,0.82,0.86,0.90,0.94,0.97,1.0};
        for (double t : times) {
            MotionFrame f; f.TimestampSeconds=t;
            MotionRootSample rs; rs.Position = glm::vec3(0, 180.0f, 0); f.Root = rs; // 180cm
            MotionJointSample h; h.Joint=JHead(); h.Position=glm::vec3(0,180.0f,0); f.Joints.push_back(h);
            MotionJointSample hip; hip.Joint=JHip(); hip.Position=glm::vec3(0,100.0f,0); f.Joints.push_back(hip);
            clip.Frames.push_back(f);
        }
        auto u = NormalizeMotionUnits(clip, {});
        c.Check(u.Ok(), "integration units ok");
        MotionBodyScaleOptions bs; bs.Mode=MotionBodyScaleMode::KnownHeight; bs.SourceHeight=1.8; bs.TargetHeight=1.7;
        auto s = NormalizeMotionBodyScale(u.Value.Clip, bs);
        c.Check(s.Ok(), "integration scale ok");
        auto r = ResampleMotionClip(s.Value.Clip, {30.0});
        c.Check(r.Ok(), "integration resample ok");
        double outDur = r.Value.Clip.Frames.back().TimestampSeconds - r.Value.Clip.Frames.front().TimestampSeconds;
        c.Check(std::abs(outDur - 1.0) <= (1.0/30.0 + 1e-6), "integration duration preserved");
        // height final 1.7m
        c.Check(NearF(r.Value.Clip.Frames[0].Joints[0].Position->y, 1.7f, 1e-3f), "integration final height");
        c.Check(r.Value.Clip.Units.Unit == DistanceUnit::Meters, "integration meters");
        c.Check(r.Value.Clip.Units.NormalizedToMeters, "integration normalized flag");
        c.Check(r.Value.Clip.Units.BodyScaleApplied, "integration scale flag");
        // no double conversion
        auto u2 = NormalizeMotionUnits(r.Value.Clip, {});
        c.Check(u2.Ok() && u2.Value.WasAlreadyNormalized, "integration no double units");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
