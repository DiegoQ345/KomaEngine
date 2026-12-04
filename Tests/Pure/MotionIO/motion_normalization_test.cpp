#include "Pure/TestSupport.hpp"

#include "MotionIO/MotionNormalization.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <iostream>
#include <string>

using namespace KomaEngine::Animation;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Rig;

static bool Near(float a, float b, float eps=1e-4f) { return std::abs(a-b) <= eps; }
static bool Near(double a, double b, double eps=1e-6) { return std::abs(a-b) <= eps; }

static bool VecNear(const glm::vec3& a, const glm::vec3& b, float eps=1e-4f)
{
    return Near(a.x,b.x,eps) && Near(a.y,b.y,eps) && Near(a.z,b.z,eps);
}

static bool QuatNear(const glm::quat& a, const glm::quat& b, float eps=1e-4f)
{
    glm::quat na = glm::normalize(a);
    glm::quat nb = glm::normalize(b);
    float d = std::abs(glm::dot(na, nb));
    // |dot| close to 1 => same orientation (q == -q)
    return d >= 1.0f - eps;
}

static bool MatNear(const glm::mat3& a, const glm::mat3& b, float eps=1e-4f)
{
    for (int c=0;c<3;++c) for (int r=0;r<3;++r) if (!Near(a[c][r], b[c][r], eps)) return false;
    return true;
}

static bool IsOrthonormalProper(const glm::mat3& m, float eps=1e-4f)
{
    glm::mat3 I = glm::transpose(m) * m;
    for (int c=0;c<3;++c) for (int r=0;r<3;++r) { float e=(c==r)?1.0f:0.0f; if (!Near(I[c][r], e, eps)) return false; }
    float det = glm::determinant(m);
    return std::isfinite(det) && Near(det, 1.0f, eps);
}

static MotionClip MakeReferenceClip()
{
    MotionClip clip;
    clip.Name = "ref";
    clip.Coordinates = EngineMotionCoordinateConvention();
    clip.Units = EngineMotionUnitConvention();
    clip.Capabilities.HasTimestamps = true;
    clip.Capabilities.HasJointPositions = true;
    clip.Capabilities.HasJointRotations = true;
    clip.Capabilities.HasRootPosition = true;
    clip.Capabilities.HasRootRotation = true;
    clip.Capabilities.HasCoordinateMetadata = true;
    clip.Capabilities.HasUnitMetadata = true;

    auto mkFrame = [](double ts, glm::vec3 rootPos, glm::quat rootRot,
                      glm::vec3 p1, glm::quat r1,
                      glm::vec3 p2, glm::quat r2) {
        MotionFrame f;
        f.TimestampSeconds = ts;
        f.Root = MotionRootSample{rootPos, rootRot};
        MotionJointSample j1; j1.Joint = SemanticRoleKey(SemanticRoles::Hip, Laterality::Center, 0); j1.Position=p1; j1.Rotation=r1;
        MotionJointSample j2; j2.Joint = SemanticRoleKey(SemanticRoles::Shoulder, Laterality::Left, std::nullopt); j2.Position=p2; j2.Rotation=r2;
        f.Joints = {j1,j2};
        return f;
    };

    // Non-trivial poses: non-zero positions, 3-axis rotations
    glm::quat rA = glm::normalize(glm::quat_cast(glm::mat3(
        glm::rotate(glm::mat4(1.0f), 0.35f, glm::vec3(1,0,0)) *
        glm::rotate(glm::mat4(1.0f), -0.52f, glm::vec3(0,1,0)) *
        glm::rotate(glm::mat4(1.0f), 0.71f, glm::vec3(0,0,1))
    )));
    glm::quat rB = glm::normalize(glm::quat_cast(glm::mat3(
        glm::rotate(glm::mat4(1.0f), -0.2f, glm::vec3(0,1,0)) *
        glm::rotate(glm::mat4(1.0f), 0.9f, glm::vec3(1,0,0)) *
        glm::rotate(glm::mat4(1.0f), -0.4f, glm::vec3(0,0,1))
    )));
    glm::quat rC = glm::normalize(glm::quat_cast(glm::mat3(
        glm::rotate(glm::mat4(1.0f), 0.6f, glm::vec3(0,0,1)) *
        glm::rotate(glm::mat4(1.0f), 0.3f, glm::vec3(1,0,0)) *
        glm::rotate(glm::mat4(1.0f), -0.8f, glm::vec3(0,1,0))
    )));
    glm::quat rD = glm::normalize(glm::quat_cast(glm::mat3(
        glm::rotate(glm::mat4(1.0f), -1.1f, glm::vec3(1,0,0)) *
        glm::rotate(glm::mat4(1.0f), 0.25f, glm::vec3(0,1,0)) *
        glm::rotate(glm::mat4(1.0f), 0.45f, glm::vec3(0,0,1))
    )));

    clip.Frames.push_back(mkFrame(0.0, {0.1f, 1.2f, -0.3f}, rA, {0.2f, 0.9f, 0.1f}, rB, {-0.3f, 1.4f, 0.2f}, rC));
    clip.Frames.push_back(mkFrame(1.0/30.0, {0.15f, 1.1f, -0.25f}, rB, {0.25f, 0.85f, 0.12f}, rC, {-0.28f, 1.35f, 0.18f}, rD));
    clip.Frames.push_back(mkFrame(2.0/30.0, {0.2f, 1.0f, -0.2f}, rC, {0.3f, 0.8f, 0.15f}, rD, {-0.25f, 1.3f, 0.15f}, rA));
    return clip;
}

static MotionClip ConvertClip(const MotionClip& src, const glm::mat3& C, const CoordinateMetadata& srcMeta)
{
    // C maps source-local -> target-local. Here src is in target(engine) space, we want to produce clip in sourceMeta space.
    // p_source = C_inv * p_target, R_source = C_inv * R_target * C
    glm::mat3 Cinv = glm::transpose(C);
    MotionClip out = src;
    out.Coordinates = srcMeta;
    for (auto& f : out.Frames) {
        if (f.Root.has_value()) {
            if (f.Root->Position.has_value()) f.Root->Position = Cinv * (*f.Root->Position);
            if (f.Root->Rotation.has_value()) {
                glm::mat3 R = glm::mat3_cast(glm::normalize(*f.Root->Rotation));
                glm::mat3 Rs = Cinv * R * C;
                f.Root->Rotation = glm::normalize(glm::quat_cast(Rs));
            }
        }
        for (auto& j : f.Joints) {
            if (j.Position.has_value()) j.Position = Cinv * (*j.Position);
            if (j.Rotation.has_value()) {
                glm::mat3 R = glm::mat3_cast(glm::normalize(*j.Rotation));
                glm::mat3 Rs = Cinv * R * C;
                j.Rotation = glm::normalize(glm::quat_cast(Rs));
            }
        }
    }
    return out;
}

static void CheckClipEquivalent(PureTest::Checks& c, const MotionClip& got, const MotionClip& expected, float eps=1e-4f, const char* label="equivalent")
{
    c.Check(got.Frames.size() == expected.Frames.size(), std::string(label) + " frame count");
    size_t n = std::min(got.Frames.size(), expected.Frames.size());
    float maxPosErr = 0.0f;
    float maxQuatErr = 0.0f; // 1-|dot|
    for (size_t i=0;i<n;++i) {
        const auto& a = got.Frames[i];
        const auto& b = expected.Frames[i];
        c.Check(Near(a.TimestampSeconds, b.TimestampSeconds, 1e-9), std::string(label) + " ts[" + std::to_string(i) + "]");
        auto checkRoot = [&](const std::optional<MotionRootSample>& ra, const std::optional<MotionRootSample>& rb){
            c.Check(ra.has_value() == rb.has_value(), std::string(label) + " root present["+std::to_string(i)+"]");
            if (!ra.has_value() || !rb.has_value()) return;
            c.Check(ra->Position.has_value() == rb->Position.has_value(), std::string(label) + " root pos present");
            c.Check(ra->Rotation.has_value() == rb->Rotation.has_value(), std::string(label) + " root rot present");
            if (ra->Position.has_value() && rb->Position.has_value()) {
                glm::vec3 d = *ra->Position - *rb->Position; maxPosErr = std::max(maxPosErr, glm::length(d));
                c.Check(VecNear(*ra->Position, *rb->Position, eps), std::string(label) + " root pos");
            }
            if (ra->Rotation.has_value() && rb->Rotation.has_value()) {
                glm::quat na=glm::normalize(*ra->Rotation), nb=glm::normalize(*rb->Rotation);
                maxQuatErr = std::max(maxQuatErr, 1.0f - std::abs(glm::dot(na,nb)));
                c.Check(QuatNear(*ra->Rotation, *rb->Rotation, eps), std::string(label) + " root rot");
            }
        };
        checkRoot(a.Root, b.Root);
        c.Check(a.Joints.size() == b.Joints.size(), std::string(label) + " joints count");
        size_t nj = std::min(a.Joints.size(), b.Joints.size());
        for (size_t j=0;j<nj;++j) {
            c.Check(a.Joints[j].Joint == b.Joints[j].Joint, std::string(label) + " joint id");
            if (a.Joints[j].Position.has_value() && b.Joints[j].Position.has_value()) {
                glm::vec3 d = *a.Joints[j].Position - *b.Joints[j].Position; maxPosErr = std::max(maxPosErr, glm::length(d));
                c.Check(VecNear(*a.Joints[j].Position, *b.Joints[j].Position, eps), std::string(label) + " joint pos");
            }
            if (a.Joints[j].Rotation.has_value() && b.Joints[j].Rotation.has_value()) {
                glm::quat na=glm::normalize(*a.Joints[j].Rotation), nb=glm::normalize(*b.Joints[j].Rotation);
                maxQuatErr = std::max(maxQuatErr, 1.0f - std::abs(glm::dot(na,nb)));
                c.Check(QuatNear(*a.Joints[j].Rotation, *b.Joints[j].Rotation, eps), std::string(label) + " joint rot");
            }
        }
    }
    std::cout << "  [" << label << "] maxPosErr=" << maxPosErr << " maxQuatDotErr=" << maxQuatErr << "\n";
    c.Check(maxPosErr < 1e-4f, std::string(label) + " maxPosErr < 1e-4");
    c.Check(maxQuatErr < 1e-4f, std::string(label) + " maxQuatErr < 1e-4");
}

static CoordinateMetadata MakeZUpRH()
{
    CoordinateMetadata m;
    m.UpAxis = AxisDirection::PositiveZ;
    m.ForwardAxis = AxisDirection::PositiveY;
    m.RightAxis = AxisDirection::PositiveX;
    m.Hand = Handedness::RightHanded;
    m.Space = CoordinateSpace::World;
    m.UpProvenance = MetadataProvenance::ExplicitUser;
    m.ForwardProvenance = MetadataProvenance::ExplicitUser;
    m.RightProvenance = MetadataProvenance::ExplicitUser;
    m.HandProvenance = MetadataProvenance::ExplicitUser;
    return m;
}

static CoordinateMetadata MakeCameraYDownRH()
{
    CoordinateMetadata m;
    m.UpAxis = AxisDirection::NegativeY; // Y points down in camera space
    m.ForwardAxis = AxisDirection::PositiveZ;
    m.RightAxis = AxisDirection::PositiveX;
    m.Hand = Handedness::RightHanded;
    m.Space = CoordinateSpace::Camera;
    m.UpProvenance = MetadataProvenance::ExplicitUser;
    m.ForwardProvenance = MetadataProvenance::ExplicitUser;
    m.RightProvenance = MetadataProvenance::ExplicitUser;
    m.HandProvenance = MetadataProvenance::ExplicitUser;
    return m;
}

static CoordinateMetadata MakeLeftHandedYUp()
{
    // LH convention with mirrored forward axis: R=+X, U=+Y, F=-Z, Hand=LH.
    // F = -cross(R,U), producing a reflected basis (determinant -1 vs engine RH basis).
    CoordinateMetadata m;
    m.UpAxis = AxisDirection::PositiveY;
    m.ForwardAxis = AxisDirection::NegativeZ; // mirrored third axis
    m.RightAxis = AxisDirection::PositiveX;
    m.Hand = Handedness::LeftHanded;
    m.Space = CoordinateSpace::World;
    m.UpProvenance = MetadataProvenance::ExplicitUser;
    m.ForwardProvenance = MetadataProvenance::ExplicitUser;
    m.RightProvenance = MetadataProvenance::ExplicitUser;
    m.HandProvenance = MetadataProvenance::ExplicitUser;
    return m;
}

int main()
{
    PureTest::Checks c;
    const auto ref = MakeReferenceClip();
    c.Check(ValidateMotionClip(ref).Ok(), "reference clip valid");

    // --- Basis / matrix sanity ---
    c.Section("08-145 matrix sanity");
    {
        auto Cid = BuildCoordinateConversionMatrix(EngineMotionCoordinateConvention(), EngineMotionCoordinateConvention());
        c.Check(Cid.Ok(), "identity conversion builds");
        c.Check(MatNear(Cid.Value, glm::mat3(1.0f), 1e-6f), "identity matrix");
        auto Cz = BuildCoordinateConversionMatrix(MakeZUpRH(), EngineMotionCoordinateConvention());
        c.Check(Cz.Ok(), "Z-up->engine builds");
        float det = glm::determinant(Cz.Value);
        c.Check(std::abs(std::abs(det)-1.0f) < 1e-5f, "Z-up C orthogonal det |1|");
        glm::mat3 I = glm::transpose(Cz.Value) * Cz.Value;
        c.Check(MatNear(I, glm::mat3(1.0f), 1e-5f), "Z-up C orthonormal");
    }

    // --- Case A: Y-up RH (identity to engine) ---
    c.Section("08-145 Case A Y-up RH");
    {
        MotionNormalizationOptions opt;
        opt.TargetCoordinates = EngineMotionCoordinateConvention();
        opt.TargetUnits = EngineMotionUnitConvention();
        auto nr = NormalizeMotionClip(ref, opt);
        c.Check(nr.Ok(), "Case A normalizes");
        c.Check(!nr.Value.CoordinatesNormalized, "Case A no-op coords (already target)");
        CheckClipEquivalent(c, nr.Value.Clip, ref, 1e-4f, "CaseA");
    }

    // --- Case B: Z-up RH ---
    c.Section("08-145 Case B Z-up RH");
    {
        auto C = BuildCoordinateConversionMatrix(MakeZUpRH(), EngineMotionCoordinateConvention());
        c.Check(C.Ok(), "Z-up conversion matrix");
        MotionClip zup = ConvertClip(ref, C.Value, MakeZUpRH());
        zup.Capabilities.HasCoordinateMetadata = true;
        c.Check(ValidateMotionClip(zup).Ok(), "zup clip valid");
        MotionNormalizationOptions opt;
        opt.TargetCoordinates = EngineMotionCoordinateConvention();
        opt.TargetUnits = EngineMotionUnitConvention();
        opt.RejectAlreadyNormalized = false;
        auto nr = NormalizeMotionClip(zup, opt);
        c.Check(nr.Ok(), "Case B normalizes");
        c.Check(nr.Value.CoordinatesNormalized, "Case B coords normalized");
        CheckClipEquivalent(c, nr.Value.Clip, ref, 1e-4f, "CaseB_Zup");
        // verify rotation matrices det +1
        for (const auto& f : nr.Value.Clip.Frames) {
            if (f.Root.has_value() && f.Root->Rotation.has_value()) c.Check(IsOrthonormalProper(glm::mat3_cast(glm::normalize(*f.Root->Rotation))), "Case B root rot proper");
            for (const auto& j : f.Joints) if (j.Rotation.has_value()) c.Check(IsOrthonormalProper(glm::mat3_cast(glm::normalize(*j.Rotation))), "Case B joint rot proper");
        }
    }

    // --- Case C: Camera Y-down RH ---
    c.Section("08-145 Case C camera Y-down");
    {
        auto C = BuildCoordinateConversionMatrix(MakeCameraYDownRH(), EngineMotionCoordinateConvention());
        c.Check(C.Ok(), "camera conversion matrix");
        // C should include reflection? det may be -1 or +1 depending; check orthogonality
        float detC = glm::determinant(C.Value);
        c.Check(std::abs(std::abs(detC)-1.0f) < 1e-5f, "camera C |det|==1");
        MotionClip cam = ConvertClip(ref, C.Value, MakeCameraYDownRH());
        cam.Capabilities.HasCoordinateMetadata = true;
        c.Check(ValidateMotionClip(cam).Ok(), "camera clip valid");
        MotionNormalizationOptions opt;
        opt.TargetCoordinates = EngineMotionCoordinateConvention();
        opt.TargetUnits = EngineMotionUnitConvention();
        opt.RejectAlreadyNormalized = false;
        auto nr = NormalizeMotionClip(cam, opt);
        c.Check(nr.Ok(), "Case C normalizes");
        CheckClipEquivalent(c, nr.Value.Clip, ref, 1e-4f, "CaseC_CameraYDown");
    }

    // --- Case D: Left-handed ---
    c.Section("08-145 Case D left-handed");
    {
        auto C = BuildCoordinateConversionMatrix(MakeLeftHandedYUp(), EngineMotionCoordinateConvention());
        c.Check(C.Ok(), "LH conversion matrix");
        float detC = glm::determinant(C.Value);
        c.Check(std::abs(detC + 1.0f) < 1e-4f || std::abs(detC - 1.0f) < 1e-4f, "LH C |det|==1");
        // LH->RH is a reflection; det should be -1
        c.Check(std::abs(detC + 1.0f) < 1e-4f, "LH->RH conversion has det -1 (reflection)");
        MotionClip lh = ConvertClip(ref, C.Value, MakeLeftHandedYUp());
        lh.Capabilities.HasCoordinateMetadata = true;
        c.Check(ValidateMotionClip(lh).Ok(), "LH clip valid");
        MotionNormalizationOptions opt;
        opt.TargetCoordinates = EngineMotionCoordinateConvention();
        opt.TargetUnits = EngineMotionUnitConvention();
        opt.RejectAlreadyNormalized = false;
        auto nr = NormalizeMotionClip(lh, opt);
        c.Check(nr.Ok(), "Case D normalizes");
        CheckClipEquivalent(c, nr.Value.Clip, ref, 1e-4f, "CaseD_LH");
        for (const auto& f : nr.Value.Clip.Frames) {
            if (f.Root.has_value() && f.Root->Rotation.has_value()) c.Check(IsOrthonormalProper(glm::mat3_cast(glm::normalize(*f.Root->Rotation))), "Case D root rot proper");
            for (const auto& j : f.Joints) if (j.Rotation.has_value()) c.Check(IsOrthonormalProper(glm::mat3_cast(glm::normalize(*j.Rotation))), "Case D joint rot proper");
        }
    }

    // --- Inverse roundtrip ---
    c.Section("08-145 inverse roundtrip");
    {
        auto C = BuildCoordinateConversionMatrix(MakeZUpRH(), EngineMotionCoordinateConvention());
        MotionClip zup = ConvertClip(ref, C.Value, MakeZUpRH());
        zup.Capabilities.HasCoordinateMetadata = true;
        MotionNormalizationOptions toEngine; toEngine.TargetCoordinates = EngineMotionCoordinateConvention(); toEngine.RejectAlreadyNormalized=false;
        auto eng = NormalizeMotionClip(zup, toEngine);
        c.Check(eng.Ok(), "to engine ok");
        MotionNormalizationOptions back; back.TargetCoordinates = MakeZUpRH(); back.RejectAlreadyNormalized=false;
        auto rt = NormalizeMotionClip(eng.Value.Clip, back);
        c.Check(rt.Ok(), "back to zup ok");
        CheckClipEquivalent(c, rt.Value.Clip, zup, 1e-4f, "RoundtripZup");
    }

    // --- RH->LH->RH ---
    c.Section("08-145 RH-LH-RH");
    {
        auto C = BuildCoordinateConversionMatrix(MakeLeftHandedYUp(), EngineMotionCoordinateConvention());
        MotionClip lh = ConvertClip(ref, C.Value, MakeLeftHandedYUp());
        lh.Capabilities.HasCoordinateMetadata = true;
        MotionNormalizationOptions toRH; toRH.TargetCoordinates = EngineMotionCoordinateConvention(); toRH.RejectAlreadyNormalized=false;
        auto rh = NormalizeMotionClip(lh, toRH);
        c.Check(rh.Ok(), "LH->RH");
        MotionNormalizationOptions toLH; toLH.TargetCoordinates = MakeLeftHandedYUp(); toLH.RejectAlreadyNormalized=false;
        auto lh2 = NormalizeMotionClip(rh.Value.Clip, toLH);
        c.Check(lh2.Ok(), "RH->LH");
        CheckClipEquivalent(c, lh2.Value.Clip, lh, 1e-4f, "RHLHRH");
    }

    // --- Units ---
    c.Section("08-145 units");
    {
        MotionClip cm = ref;
        cm.Units.Unit = DistanceUnit::Centimeters;
        cm.Units.MetersPerUnit = 0.01;
        for (auto& f : cm.Frames) {
            if (f.Root.has_value() && f.Root->Position.has_value()) *f.Root->Position *= 100.0f;
            for (auto& j : f.Joints) if (j.Position.has_value()) *j.Position *= 100.0f;
        }
        MotionNormalizationOptions opt; opt.TargetCoordinates = EngineMotionCoordinateConvention(); opt.TargetUnits = EngineMotionUnitConvention(); opt.RejectAlreadyNormalized=false;
        auto nr = NormalizeMotionClip(cm, opt);
        c.Check(nr.Ok(), "cm->m normalizes");
        c.Check(nr.Value.UnitsNormalized, "units normalized");
        CheckClipEquivalent(c, nr.Value.Clip, ref, 1e-3f, "UnitsCmToM"); // allow slightly larger due to float*100
        // rotations unchanged
        for (size_t i=0;i<nr.Value.Clip.Frames.size();++i) {
            const auto& a = nr.Value.Clip.Frames[i].Root->Rotation;
            const auto& b = ref.Frames[i].Root->Rotation;
            c.Check(QuatNear(*a,*b,1e-5f), "units do not change rotation");
        }
    }

    // --- Unknown coordinates ---
    c.Section("08-145 unknown coords");
    {
        MotionClip unk = ref;
        unk.Coordinates = {}; // unknown
        MotionNormalizationOptions opt; opt.RequireKnownCoordinates = true;
        auto nr = NormalizeMotionClip(unk, opt);
        c.Check(!nr.Ok(), "unknown coords rejected when required");
        opt.RequireKnownCoordinates = false;
        auto nr2 = NormalizeMotionClip(unk, opt);
        c.Check(nr2.Ok(), "unknown coords skipped when not required");
        c.Check(!nr2.Value.CoordinatesNormalized, "not normalized");
    }

    // --- Ambiguous handedness / incompatible ---
    c.Section("08-145 ambiguous/incompatible");
    {
        CoordinateMetadata bad = MakeZUpRH();
        bad.Hand = Handedness::Unknown;
        MotionClip cl = ref; cl.Coordinates = bad;
        MotionNormalizationOptions opt; opt.RequireKnownCoordinates = true;
        auto nr = NormalizeMotionClip(cl, opt);
        c.Check(!nr.Ok(), "unknown handedness rejected");
        CoordinateMetadata incompat = MakeZUpRH();
        incompat.ForwardAxis = AxisDirection::PositiveZ; // same as up => invalid
        auto C = BuildCoordinateConversionMatrix(incompat, EngineMotionCoordinateConvention());
        c.Check(!C.Ok(), "incompatible axes rejected");
    }

    // --- Invalid unit scale ---
    c.Section("08-145 invalid unit scale");
    {
        MotionClip cl = ref;
        cl.Units.MetersPerUnit = 0.0;
        MotionNormalizationOptions opt; opt.RequireKnownUnits = true;
        auto nr = NormalizeMotionClip(cl, opt);
        c.Check(!nr.Ok(), "zero MetersPerUnit rejected");
        cl.Units.MetersPerUnit = -1.0;
        nr = NormalizeMotionClip(cl, opt);
        c.Check(!nr.Ok(), "negative MetersPerUnit rejected");
    }

    // --- Non-finite / invalid quat ---
    c.Section("08-145 invalid data");
    {
        MotionClip cl = ref;
        cl.Frames[0].Root->Position = glm::vec3(NAN, 0, 0);
        MotionNormalizationOptions opt; opt.TargetCoordinates = MakeZUpRH(); opt.RejectAlreadyNormalized=false;
        // normalize to Z-up first should fail? source is engine, target Z-up, source pos becomes NaN after transform? NaN*matrix = NaN
        // Build a clip in engine with NaN: normalizing it should fail
        MotionClip bad = ref;
        bad.Frames[0].Joints[0].Rotation = glm::quat(NAN, NAN, NAN, NAN);
        opt.TargetCoordinates = MakeZUpRH();
        auto nr = NormalizeMotionClip(bad, opt);
        c.Check(!nr.Ok(), "non-finite quaternion rejected");
    }

    // --- Double normalization ---
    c.Section("08-145 double normalization");
    {
        auto C = BuildCoordinateConversionMatrix(MakeZUpRH(), EngineMotionCoordinateConvention());
        MotionClip zup = ConvertClip(ref, C.Value, MakeZUpRH());
        zup.Capabilities.HasCoordinateMetadata = true;
        MotionNormalizationOptions opt; opt.TargetCoordinates = EngineMotionCoordinateConvention(); opt.RejectAlreadyNormalized=true;
        auto nr1 = NormalizeMotionClip(zup, opt);
        c.Check(nr1.Ok(), "first normalization ok");
        auto nr2 = NormalizeMotionClip(nr1.Value.Clip, opt);
        c.Check(nr2.Ok(), "second normalization no-op ok");
        c.Check(nr2.Value.WasAlreadyNormalized || !nr2.Value.CoordinatesNormalized, "second not reapplied");
        CheckClipEquivalent(c, nr2.Value.Clip, ref, 1e-4f, "DoubleNorm");
    }

    // --- Metadata incomplete ---
    c.Section("08-145 metadata incomplete");
    {
        CoordinateMetadata m = MakeZUpRH();
        m.RightAxis = AxisDirection::Unknown;
        auto C = BuildCoordinateConversionMatrix(m, EngineMotionCoordinateConvention());
        c.Check(!C.Ok(), "incomplete axes rejected");
    }

    // --- Joints/root consistency ---
    c.Section("08-145 joints/root consistency");
    {
        auto C = BuildCoordinateConversionMatrix(MakeCameraYDownRH(), EngineMotionCoordinateConvention());
        MotionClip cam = ConvertClip(ref, C.Value, MakeCameraYDownRH());
        cam.Capabilities.HasCoordinateMetadata = true;
        // add extra joint only in frame 1 to ensure partial presence is preserved
        MotionJointSample extra; extra.Joint = SemanticRoleKey(SemanticRoles::Head, Laterality::Center, std::nullopt);
        extra.Position = glm::vec3(0.0f, 2.0f, 0.1f);
        cam.Frames[1].Joints.push_back(extra);
        // also add in reference-converted expected? easier: normalize and check structure
        MotionNormalizationOptions opt; opt.TargetCoordinates = EngineMotionCoordinateConvention(); opt.RejectAlreadyNormalized=false;
        auto nr = NormalizeMotionClip(cam, opt);
        c.Check(nr.Ok(), "partial joint presence normalizes");
        c.Check(nr.Value.Clip.Frames[1].Joints.size() == 3, "joint count preserved");
        c.Check(!nr.Value.Clip.Frames[0].Joints.empty(), "frame 0 joints preserved");
    }

    // --- 08-145.1 GLB asset front semantics ---
    c.Section("08-145.1 GLB asset front vs camera forward");
    {
        // glTF: RH, +Y up, +Z asset front, meters.
        CoordinateMetadata gltf;
        gltf.UpAxis = AxisDirection::PositiveY;
        gltf.ForwardAxis = AxisDirection::PositiveZ; // asset front
        gltf.RightAxis = AxisDirection::PositiveX;
        gltf.Hand = Handedness::RightHanded;
        gltf.Space = CoordinateSpace::World;
        gltf.UpProvenance = MetadataProvenance::ConfirmedByFormat;
        gltf.ForwardProvenance = MetadataProvenance::ConfirmedByFormat;
        gltf.RightProvenance = MetadataProvenance::ConfirmedByFormat;
        gltf.HandProvenance = MetadataProvenance::ConfirmedByFormat;

        MotionClip glbChar = ref; // ref is in engine asset-front convention
        glbChar.Coordinates = gltf;
        glbChar.Units = EngineMotionUnitConvention();

        MotionNormalizationOptions opt;
        opt.TargetCoordinates = EngineMotionCoordinateConvention(); // engine asset-front convention
        opt.TargetUnits = EngineMotionUnitConvention();
        opt.RejectAlreadyNormalized = false;
        auto nr = NormalizeMotionClip(glbChar, opt);
        c.Check(nr.Ok(), "glTF +Z front normalizes to engine asset convention");
        c.Check(!nr.Value.CoordinatesNormalized, "glTF +Z front -> engine asset front is no-op (same convention)");
        CheckClipEquivalent(c, nr.Value.Clip, ref, 1e-4f, "GLB_FrontZ_Noop");

        // Camera-forward convention is different semantic (-Z). Do not confuse with asset front.
        CoordinateMetadata cam = EngineCameraCoordinateConvention();
        c.Check(cam.ForwardAxis == AxisDirection::NegativeZ, "camera forward is -Z");
        c.Check(gltf.ForwardAxis == AxisDirection::PositiveZ, "glTF asset front is +Z");
        c.Check(cam.ForwardAxis != gltf.ForwardAxis, "camera forward != asset front");

        // If someone explicitly declared source as camera-forward convention, conversion would be 180deg around Y.
        // We verify the math is correct but this is NOT the glTF case.
        MotionClip camClip = ref;
        camClip.Coordinates = cam;
        camClip.Capabilities.HasCoordinateMetadata = true;
        auto nrCam = NormalizeMotionClip(camClip, opt);
        c.Check(nrCam.Ok(), "camera-forward declared clip converts (explicit metadata)");
        c.Check(nrCam.Value.CoordinatesNormalized, "camera-forward -> asset-front is a real conversion");
        // A point at (0,0,1) in camera-forward basis (where F=-Z means forward axis is -Z) maps differently than asset front.
        // We just ensure it differs from no-op and is physically consistent.
        bool anyDiff = false;
        for (size_t i=0;i<nrCam.Value.Clip.Frames.size() && !anyDiff;++i) {
            auto p = nrCam.Value.Clip.Frames[i].Root->Position;
            auto q = ref.Frames[i].Root->Position;
            if (p.has_value() && q.has_value()) anyDiff = !VecNear(*p,*q,1e-3f);
        }
        c.Check(anyDiff, "camera-forward conversion changes pose (not confused with no-op)");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
