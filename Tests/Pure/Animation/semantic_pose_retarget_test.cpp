#include "Pure/TestSupport.hpp"

#include "Animation/SemanticPose.hpp"
#include "Animation/SemanticPoseRetargeter.hpp"
#include "MotionIO/BvhParser.hpp"
#include "MotionIO/BvhImport.hpp"
#include "MotionIO/BvhSemanticPoseRetarget.hpp"
#include "MotionIO/SourceProfile.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;
using namespace KomaEngine::MotionIO;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt)
{
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}

static float Deg(float r) { return r * (180.0f / 3.14159265358979323846f); }

static float QuatAngleDeg(const glm::quat& a, const glm::quat& b)
{
    glm::quat na = glm::normalize(a);
    glm::quat nb = glm::normalize(b);
    float d = std::abs(glm::dot(na, nb));
    d = std::clamp(d, 0.0f, 1.0f);
    return Deg(2.0f * std::acos(d));
}

static glm::quat Q(float w, float x, float y, float z) { return glm::normalize(glm::quat(w, x, y, z)); }

// Independent axis-angle helper for tests (not the converter under test).
static glm::quat AA(float degrees, glm::vec3 axis)
{
    return glm::normalize(glm::angleAxis(glm::radians(degrees), glm::normalize(axis)));
}

// Independent Euler composition for expected values (NOT BvhEulerToQuat / NOT converter).
// Composes in declared order: M = R1 * R2 * R3 ...
static glm::quat ComposeOrdered(const std::vector<glm::quat>& ordered)
{
    glm::quat r(1,0,0,0);
    for (const auto& q : ordered) r = glm::normalize(r * q);
    return r;
}

static const char* kWalkBvh = R"(HIERARCHY
ROOT Hips
{
    OFFSET 0 1 0
    CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation
    JOINT Spine
    {
        OFFSET 0 0.5 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT Head
        {
            OFFSET 0 0.4 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            End Site
            {
                OFFSET 0 0.2 0
            }
        }
    }
    JOINT LeftUpLeg
    {
        OFFSET 0.1 -0.1 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT LeftLeg
        {
            OFFSET 0 -0.5 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            End Site
            {
                OFFSET 0 -0.5 0
            }
        }
    }
    JOINT RightUpLeg
    {
        OFFSET -0.1 -0.1 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT RightLeg
        {
            OFFSET 0 -0.5 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            End Site
            {
                OFFSET 0 -0.5 0
            }
        }
    }
}
MOTION
Frames: 2
Frame Time: 0.5
0 1 0 0 5 -10  8 -3 0  0 0 0  -20 0 5  25 0 0  15 0 -4  10 0 0
0 1 0 0 -2 6  -4 2 0  0 0 0  18 0 -3  8 0 0  -22 0 4  30 0 0
)";

static SourceProfile MakeWalkSourceProfile()
{
    SourceProfile p;
    p.Name = "walk_bvh_test";
    p.Id = "walk_bvh_test";
    p.SourceFormat = "bvh";

    auto add = [&](const char* name, uint32_t idx, const char* role, Laterality lat){
        SourceJointMapping m;
        m.Joint.Name = name; m.Joint.SourceIndex = idx; m.Joint.OriginalPath = name;
        m.Role = RK(role, lat);
        m.Provenance = SourceMappingProvenance::Observed;
        p.Mappings.push_back(m);
    };
    add("Hips", 0, "Pelvis", Laterality::Center);
    add("Spine", 1, "Spine", Laterality::Center);
    add("Head", 2, "Head", Laterality::Center);
    add("LeftUpLeg", 4, "Hip", Laterality::Left);   // BVH name maps to semantic Hip (upper leg)
    add("LeftLeg", 5, "Knee", Laterality::Left);
    add("RightUpLeg", 7, "Hip", Laterality::Right);
    add("RightLeg", 8, "Knee", Laterality::Right);
    return p;
}

static std::unordered_map<std::string, glm::quat> IdentityTargetRefsForWalk()
{
    std::unordered_map<std::string, glm::quat> m;
    auto id = glm::quat(1,0,0,0);
    for (const char* role : {"Pelvis","Spine","Head"})
        m[std::string(role) + "|Center|none"] = id;
    m["Hip|Left|none"] = id;
    m["Knee|Left|none"] = id;
    m["Hip|Right|none"] = id;
    m["Knee|Right|none"] = id;
    return m;
}

int main()
{
    PureTest::Checks c;

    c.Section("A. Identity of reference");
    {
        // Same reference (identity), source local = known rotation => delta = source local.
        glm::quat srcLocal = AA(30.0f, {1,0,0});
        glm::quat srcRef = glm::quat(1,0,0,0);
        glm::quat tgtRef = glm::quat(1,0,0,0);
        glm::quat delta, tgtPose;
        bool ok = RetargetLocalRotationToSemanticDelta(srcLocal, srcRef, tgtRef, std::nullopt, delta, &tgtPose);
        c.Check(ok, "identity ref conversion ok");
        c.Check(QuatAngleDeg(delta, srcLocal) < 0.1f, "delta equals source local when refs identity");
        c.Check(QuatAngleDeg(tgtPose, srcLocal) < 0.1f, "target pose equals source local");
        // Roundtrip with SemanticPose convention
        glm::quat recon = ApplySemanticLocalDelta(tgtRef, delta);
        c.Check(QuatAngleDeg(recon, tgtPose) < 0.1f, "semantic pose convention roundtrip");
    }
    {
        // Same non-identity reference on both sides: delta should be inv(ref)*sourceLocal.
        glm::quat srcRef = AA(15.0f, {0,1,0});
        glm::quat tgtRef = srcRef;
        glm::quat srcLocal = glm::normalize(srcRef * AA(25.0f, {1,0,0})); // pose = ref * D, D=25deg around X
        glm::quat expectedDelta = AA(25.0f, {1,0,0});
        glm::quat delta;
        bool ok = RetargetLocalRotationToSemanticDelta(srcLocal, srcRef, tgtRef, std::nullopt, delta);
        c.Check(ok, "same non-id ref ok");
        c.Check(QuatAngleDeg(delta, expectedDelta) < 0.1f, "delta is source motion delta");
    }

    c.Section("B. Difference of orientation local (explicit compensation)");
    {
        // Source and target have different rest local frames.
        // Construct: source ref Rs, target ref Rt. Source motion Dsource in source frame.
        // Provide C = identity? No, here local frames differ. We provide alignment compensation explicitly.
        // Setup: Rt = Ry(90) (target rest rotated), Rs = identity. Same Dsource should become Dtarget = inv(C)*Dsource*C.
        glm::quat Rs = glm::quat(1,0,0,0);
        glm::quat Rt = AA(90.0f, {0,1,0});
        glm::quat Dsource = AA(30.0f, {1,0,0}); // rotate around source local X
        glm::quat Qs = glm::normalize(Rs * Dsource);

        // If we want same physical motion, C must map source-rest axes to target-rest axes.
        // Choose C = inv(Rt) * Rs? Then Dtarget = inv(C)*Dsource*C gives motion expressed in target rest frame.
        // Let's define C as source-rest-local -> target-rest-local alignment.
        glm::quat C = glm::normalize(glm::inverse(Rt) * Rs); // explicit
        glm::quat expectedDtarget = glm::normalize(glm::inverse(C) * Dsource * C);
        glm::quat expectedTargetPose = glm::normalize(Rt * expectedDtarget);

        glm::quat delta, tgtPose;
        bool ok = RetargetLocalRotationToSemanticDelta(Qs, Rs, Rt, C, delta, &tgtPose);
        c.Check(ok, "compensated conversion ok");
        c.Check(QuatAngleDeg(delta, expectedDtarget) < 0.1f, "delta compensated");
        c.Check(QuatAngleDeg(tgtPose, expectedTargetPose) < 0.1f, "target pose compensated");
        // Stored delta must reconstruct target pose via SemanticPose convention
        c.Check(QuatAngleDeg(ApplySemanticLocalDelta(Rt, delta), expectedTargetPose) < 0.1f, "reconstructs via convention");

        // Without compensation (wrong assumption) should differ (proves compensation matters)
        glm::quat deltaNoC;
        RetargetLocalRotationToSemanticDelta(Qs, Rs, Rt, std::nullopt, deltaNoC);
        c.Check(QuatAngleDeg(deltaNoC, expectedDtarget) > 1.0f, "no-compensation differs when frames differ");
    }

    c.Section("C. Rotation composed (multi-axis)");
    {
        // Source motion is composed on 3 axes (non-trivial order).
        glm::quat Rs = AA(-10.0f, {0,0,1}); // non-identity rest
        glm::quat D = ComposeOrdered({AA(20.0f,{1,0,0}), AA(-15.0f,{0,1,0}), AA(35.0f,{0,0,1})});
        glm::quat Qs = glm::normalize(Rs * D);
        glm::quat Rt = AA(25.0f, {1,0,0}); // different target rest
        // Same-axis semantic meaning => C identity
        glm::quat delta;
        bool ok = RetargetLocalRotationToSemanticDelta(Qs, Rs, Rt, std::nullopt, delta);
        c.Check(ok, "multi-axis ok");
        c.Check(QuatAngleDeg(delta, D) < 0.1f, "multi-axis delta preserved");

        // Target pose
        glm::quat expectedPose = glm::normalize(Rt * D);
        glm::quat recon = ApplySemanticLocalDelta(Rt, delta);
        c.Check(QuatAngleDeg(recon, expectedPose) < 0.1f, "multi-axis target pose");

        // order matters sanity
        glm::quat Dwrong = ComposeOrdered({AA(35.0f,{0,0,1}), AA(-15.0f,{0,1,0}), AA(20.0f,{1,0,0})});
        c.Check(QuatAngleDeg(delta, Dwrong) > 1.0f, "order matters");
    }

    c.Section("D. Hierarchy (3+ joints, local only)");
    {
        // 3-joint chain: each converted independently. No global accumulation.
        struct J { const char* role; Laterality lat; glm::quat srcRef; glm::quat tgtRef; glm::quat srcLocal; };
        std::vector<J> chain = {
            {"Pelvis", Laterality::Center, glm::quat(1,0,0,0), AA(5, {0,1,0}), AA(10,{0,1,0})},
            {"Spine",  Laterality::Center, AA(3,{1,0,0}), AA(-7,{1,0,0}), glm::normalize(AA(3,{1,0,0}) * AA(12,{1,0,0}))},
            {"Head",   Laterality::Center, glm::quat(1,0,0,0), AA(2,{0,0,1}), AA(-8,{0,0,1})},
        };
        std::vector<SemanticPoseRetargetRoleInput> inputs;
        for (auto& j : chain) {
            SemanticPoseRetargetRoleInput in;
            in.Role = RK(j.role, j.lat);
            in.SourceLocalRotation = j.srcLocal;
            in.HasSourceLocalRotation = true;
            in.SourceReferenceLocalRotation = j.srcRef;
            in.TargetReferenceLocalRotation = j.tgtRef;
            in.HasTargetReferenceLocalRotation = true;
            inputs.push_back(in);
        }
        auto r = BuildSemanticPoseFromLocalRotations(inputs);
        c.Check(!r.HasErrors(), "chain conversion no errors");
        c.Check(r.Pose.GetRotations().size() == 3, "3 roles converted");

        // Verify each independently (no accumulation)
        for (auto& j : chain) {
            glm::quat expectedDelta = glm::normalize(glm::inverse(glm::normalize(j.srcRef)) * glm::normalize(j.srcLocal));
            auto got = r.Pose.GetRotation(RK(j.role, j.lat));
            c.Check(got.Status == SemanticPoseRoleStatus::Found, std::string("found ")+j.role);
            if (got.Status == SemanticPoseRoleStatus::Found) {
                c.Check(QuatAngleDeg(*got.LocalDelta, expectedDelta) < 0.1f, std::string("local delta independent ")+j.role);
                // also check target pose reconstruction
                glm::quat expectedPose = glm::normalize(glm::normalize(j.tgtRef) * expectedDelta);
                glm::quat recon = ApplySemanticLocalDelta(j.tgtRef, *got.LocalDelta);
                c.Check(QuatAngleDeg(recon, expectedPose) < 0.1f, std::string("target pose ")+j.role);
            }
        }
    }

    c.Section("E. Quaternion sign (q and -q)");
    {
        glm::quat srcLocal = AA(33.0f, {0,1,0});
        glm::quat neg = glm::quat(-srcLocal.w, -srcLocal.x, -srcLocal.y, -srcLocal.z);
        glm::quat d1,d2;
        bool ok1 = RetargetLocalRotationToSemanticDelta(srcLocal, glm::quat(1,0,0,0), glm::quat(1,0,0,0), std::nullopt, d1);
        bool ok2 = RetargetLocalRotationToSemanticDelta(neg, glm::quat(1,0,0,0), glm::quat(1,0,0,0), std::nullopt, d2);
        c.Check(ok1 && ok2, "both ok");
        c.Check(QuatAngleDeg(d1, d2) < 0.1f, "q and -q same result");
    }

    c.Section("F. Mapping/validation cases");
    {
        // missing source rotation
        std::vector<SemanticPoseRetargetRoleInput> inputs;
        SemanticPoseRetargetRoleInput in;
        in.Role = RK("Head", Laterality::Center);
        in.HasSourceLocalRotation = false;
        in.HasTargetReferenceLocalRotation = true;
        inputs.push_back(in);
        auto r = BuildSemanticPoseFromLocalRotations(inputs);
        c.Check(r.Pose.GetRotations().empty(), "missing source rotation -> no pose entry");
        c.Check(r.HasErrors(), "diagnostic error");

        // invalid key
        SemanticPoseRetargetRoleInput bad;
        bad.Role = SemanticRoleKey{}; bad.Role.Role = SemanticRole(""); bad.Role.Lat = Laterality::Center;
        bad.HasSourceLocalRotation = true; bad.SourceLocalRotation = glm::quat(1,0,0,0);
        bad.HasTargetReferenceLocalRotation = true; bad.TargetReferenceLocalRotation = glm::quat(1,0,0,0);
        auto r2 = BuildSemanticPoseFromLocalRotations({bad});
        c.Check(r2.Pose.GetRotations().empty(), "invalid role rejected");

        // non-finite
        SemanticPoseRetargetRoleInput nf = in;
        nf.HasSourceLocalRotation = true;
        nf.SourceLocalRotation = glm::quat(1, NAN, 0, 0);
        auto r3 = BuildSemanticPoseFromLocalRotations({nf});
        c.Check(r3.Pose.GetRotations().empty(), "nan rejected");

        // zero-length quat
        SemanticPoseRetargetRoleInput zq = in;
        zq.HasSourceLocalRotation = true;
        zq.SourceLocalRotation = glm::quat(0,0,0,0);
        auto r4 = BuildSemanticPoseFromLocalRotations({zq});
        c.Check(r4.Pose.GetRotations().empty(), "zero quat rejected");

        // missing target ref
        SemanticPoseRetargetRoleInput mt = in;
        mt.HasSourceLocalRotation = true; mt.SourceLocalRotation = glm::quat(1,0,0,0);
        mt.HasTargetReferenceLocalRotation = false;
        auto r5 = BuildSemanticPoseFromLocalRotations({mt});
        c.Check(r5.Pose.GetRotations().empty(), "missing target ref rejected");
    }

    c.Section("G. Absence of data -> no invented rotation");
    {
        std::unordered_map<std::string, glm::quat> refs = IdentityTargetRefsForWalk();
        // Remove one ref to simulate missing target reference
        refs.erase("Head|Center|none");

        auto parsed = ParseBvhFromString(kWalkBvh, "walk.bvh");
        c.Check(parsed.Ok(), "walk bvh parses");
        SourceProfile profile = MakeWalkSourceProfile();
        auto res = RetargetBvhFrameToSemanticPose(parsed.Value, 0, profile, refs);
        c.Check(res.Pose.HasRotation(RK("Pelvis", Laterality::Center)), "pelvis converted");
        c.Check(!res.Pose.HasRotation(RK("Head", Laterality::Center)), "head NOT invented (missing target ref)");
        c.Check(res.SkippedCount >= 1, "skip reported");
    }

    c.Section("H. BVH walk - deterministic, independent expected values (<3 deg)");
    {
        auto parsed = ParseBvhFromString(kWalkBvh, "walk.bvh");
        c.Check(parsed.Ok(), "parse walk bvh");
        SourceProfile profile = MakeWalkSourceProfile();
        auto v = ValidateSourceProfile(profile);
        c.Check(v.Ok(), "profile valid");

        auto refs = IdentityTargetRefsForWalk();
        auto res = RetargetBvhFrameToSemanticPose(parsed.Value, 0, profile, refs);
        c.Check(res.ConvertedCount > 0, "conversion produced results");
        c.Check(res.ConvertedCount == 7, "7 roles converted");

        // Independent expected deltas (computed offline by axis-angle/quaternion math, NOT by converter).
        // Frame 0 angles (degrees), channel orders per node:
        // Hips: channels Zrotation Xrotation Yrotation -> values (Z=0, X=5, Y=-10)
        // Spine: Xrotation Yrotation Zrotation -> (8, -3, 0)
        // Head: Xrotation Yrotation Zrotation -> (0,0,0)
        // LeftUpLeg: Xrotation Yrotation Zrotation -> (-20,0,5)
        // LeftLeg: Xrotation Yrotation Zrotation -> (25,0,0)
        // RightUpLeg: Xrotation Yrotation Zrotation -> (15,0,-4)
        // RightLeg: Xrotation Yrotation Zrotation -> (10,0,0)
        struct Expected { const char* role; Laterality lat; glm::quat q; const char* label; };
        std::vector<Expected> expected = {
            {"Pelvis", Laterality::Center, Q(0.995246541f, 0.043453402f, -0.087072790f, -0.003801680f), "Hips Z(0)X(5)Y(-10)"},
            {"Spine",  Laterality::Center, Q(0.997222210f, 0.069732570f, -0.026113183f, -0.001826012f), "Spine X(8)Y(-3)Z(0)"},
            {"Head",   Laterality::Center, Q(1.0f, 0.0f, 0.0f, 0.0f), "Head identity"},
            {"Hip",    Laterality::Left,   Q(0.983870434f, -0.173482903f, 0.007574427f, 0.042956711f), "LUpLeg X(-20)Y(0)Z(5)"},
            {"Knee",   Laterality::Left,   Q(0.976296007f, 0.216439614f, 0.000000000f, 0.000000000f), "LLeg X(25)"},
            {"Hip",    Laterality::Right,  Q(0.990840900f, 0.130446679f, 0.004555298f, -0.034600927f), "RUpLeg X(15)Y(0)Z(-4)"},
            {"Knee",   Laterality::Right,  Q(0.996194698f, 0.087155743f, 0.000000000f, 0.000000000f), "RLeg X(10)"},
        };

        for (const auto& e : expected) {
            auto got = res.Pose.GetRotation(RK(e.role, e.lat));
            c.Check(got.Status == SemanticPoseRoleStatus::Found, std::string("found ")+e.label);
            if (got.Status == SemanticPoseRoleStatus::Found) {
                float ang = QuatAngleDeg(*got.LocalDelta, e.q);
                std::cout << "  [ANGLE] " << e.label << " err=" << ang << " deg\n";
                c.Check(ang < 3.0f, std::string("<3deg ")+e.label);
            }
        }
    }

    c.Section("H2. BVH walk frame 1 (second pose) also <3 deg");
    {
        auto parsed = ParseBvhFromString(kWalkBvh, "walk.bvh");
        SourceProfile profile = MakeWalkSourceProfile();
        auto refs = IdentityTargetRefsForWalk();
        auto res = RetargetBvhFrameToSemanticPose(parsed.Value, 1, profile, refs);
        c.Check(res.ConvertedCount == 7, "7 roles converted frame1");

        // Frame 1 independent expected values:
        // Hips Z(0) X(-2) Y(6)
        // Spine X(-4) Y(2) Z(0)
        // Head (0,0,0)
        // LUpLeg X(18) Y(0) Z(-3)
        // LLeg X(8) Y(0) Z(0)
        // RUpLeg X(-22) Y(0) Z(4)
        // RLeg X(30) Y(0) Z(0)
        // Compute with independent python-style formula in test logic? No - use hardcoded literals.
        // (Computed offline with the same independent axis-angle composition used above, not converter)
        struct Expected { const char* role; Laterality lat; glm::quat q; const char* label; };
        std::vector<Expected> expected = {
            {"Pelvis", Laterality::Center, Q(0.998477674f, -0.017414352f, 0.052301195f, 0.000912634f), "Hips Z(0)X(-2)Y(6)"},
            {"Spine",  Laterality::Center, Q(0.999238604f, -0.034878236f, 0.017441775f, -0.000609080f), "Spine X(-4)Y(2)Z(0)"},
            {"Head",   Laterality::Center, Q(1.0f,0.0f,0.0f,0.0f), "Head identity"},
            {"Hip",    Laterality::Left,   Q(0.987414851f, 0.156212752f, -0.004102433f, -0.025938678f), "LUpLeg X(18)Y(0)Z(-3)"},
            {"Knee",   Laterality::Left,   Q(0.997564050f, 0.069756474f, 0.000000000f, 0.000000000f), "LLeg X(8)"},
            {"Hip",    Laterality::Right,  Q(0.981188476f, -0.190809000f, 0.006648751f, 0.034189555f), "RUpLeg X(-22)Y(0)Z(4)"},
            {"Knee",   Laterality::Right,  Q(0.965925826f, 0.258819045f, 0.000000000f, 0.000000000f), "RLeg X(30)"},
        };
        for (const auto& e : expected) {
            auto got = res.Pose.GetRotation(RK(e.role, e.lat));
            c.Check(got.Status == SemanticPoseRoleStatus::Found, std::string("found f1 ")+e.label);
            if (got.Status == SemanticPoseRoleStatus::Found) {
                float ang = QuatAngleDeg(*got.LocalDelta, e.q);
                std::cout << "  [ANGLE] " << e.label << " err=" << ang << " deg\n";
                c.Check(ang < 3.0f, std::string("<3deg f1 ")+e.label);
            }
        }
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
