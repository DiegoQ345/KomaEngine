#include "Pure/TestSupport.hpp"

#include "Animation/MotionClip.hpp"
#include "Animation/MotionValidation.hpp"

#include <cmath>
#include <iostream>
#include <limits>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static bool NearlyEqual(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

static MotionJointId J(SemanticRole role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt)
{
    return MotionJointId{role, lat, idx};
}

static void TestPositionsOnly(PureTest::Checks& c)
{
    c.Section("08-137 MotionClip positions-only");
    MotionClip clip;
    clip.Name = "positions_only";
    clip.Coordinates.UpAxis = AxisDirection::PositiveY;
    clip.Coordinates.ForwardAxis = AxisDirection::PositiveZ;
    clip.Coordinates.RightAxis = AxisDirection::PositiveX;
    clip.Coordinates.Hand = Handedness::RightHanded;
    clip.Units.Unit = DistanceUnit::Meters;
    clip.Units.MetersPerUnit = 1.0;

    MotionFrame f0; f0.TimestampSeconds = 0.0;
    f0.Joints.push_back({J(SemanticRoles::Wrist, Laterality::Left), glm::vec3(1.0f,2.0f,3.0f), std::nullopt, 0.9f});
    f0.Root = MotionRootSample{glm::vec3(0,0,0), std::nullopt};
    MotionFrame f1; f1.TimestampSeconds = 0.5;
    f1.Joints.push_back({J(SemanticRoles::Wrist, Laterality::Left), glm::vec3(1.5f,2.0f,3.0f), std::nullopt, 0.8f});
    f1.Root = MotionRootSample{glm::vec3(0,0,0.1f), std::nullopt};
    MotionFrame f2; f2.TimestampSeconds = 1.0;
    f2.Joints.push_back({J(SemanticRoles::Wrist, Laterality::Left), glm::vec3(2.0f,2.0f,3.0f), std::nullopt, std::nullopt});
    f2.Root = MotionRootSample{glm::vec3(0,0,0.2f), std::nullopt};
    clip.Frames = {f0,f1,f2};

    clip.Capabilities.HasTimestamps = true;
    clip.Capabilities.HasJointPositions = true;
    clip.Capabilities.HasJointRotations = false;
    clip.Capabilities.HasRootPosition = true;
    clip.Capabilities.HasRootRotation = false;
    clip.Capabilities.HasConfidence = true;
    clip.Capabilities.HasCoordinateMetadata = true;
    clip.Capabilities.HasUnitMetadata = true;

    auto vr = ValidateMotionClip(clip);
    c.Check(vr.Ok(), "positions-only clip valid");
    c.Check(clip.Frames.size() == 3, "positions-only has 3 frames");
    c.Check(NearlyEqual((float)clip.Frames[0].TimestampSeconds, 0.0f), "timestamp preserved f0");
    c.Check(NearlyEqual((float)clip.Frames[2].TimestampSeconds, 1.0f), "timestamp preserved f2");
    c.Check(clip.Frames[0].Joints[0].Position.has_value(), "position preserved");
    c.Check(NearlyEqual(clip.Frames[1].Joints[0].Position->x, 1.5f), "position value preserved");
    c.Check(!clip.Frames[0].Joints[0].Rotation.has_value(), "rotation absent not invented");
    c.Check(clip.Frames[0].Root.has_value() && clip.Frames[0].Root->Position.has_value(), "root position preserved");
    c.Check(!clip.Frames[0].Root->Rotation.has_value(), "root rotation absent not invented");
    c.Check(clip.Capabilities.HasJointPositions, "capability declares joint positions");
    c.Check(clip.Capabilities.HasRootPosition, "capability declares root position");
    c.Check(!clip.Capabilities.HasJointRotations, "capability does not declare joint rotations");
    c.Check(!clip.Capabilities.HasRootRotation, "capability does not declare root rotation");
}

static void TestRotationsOnly(PureTest::Checks& c)
{
    c.Section("08-137 MotionClip rotations-only");
    MotionClip clip;
    clip.Name = "rotations_only";
    clip.Coordinates.UpAxis = AxisDirection::PositiveY;
    clip.Units.Unit = DistanceUnit::Unknown;

    MotionFrame f0; f0.TimestampSeconds = 0.0;
    f0.Joints.push_back({J(SemanticRoles::Elbow, Laterality::Left), std::nullopt, glm::quat(1,0,0,0), std::nullopt});
    f0.Root = MotionRootSample{std::nullopt, glm::quat(1,0,0,0)};
    MotionFrame f1; f1.TimestampSeconds = 1.0/30.0;
    glm::quat q(0.7071f, 0.7071f, 0, 0);
    f1.Joints.push_back({J(SemanticRoles::Elbow, Laterality::Left), std::nullopt, q, 0.5f});
    f1.Root = MotionRootSample{std::nullopt, q};
    clip.Frames = {f0,f1};

    clip.Capabilities.HasTimestamps = true;
    clip.Capabilities.HasJointPositions = false;
    clip.Capabilities.HasJointRotations = true;
    clip.Capabilities.HasRootPosition = false;
    clip.Capabilities.HasRootRotation = true;
    clip.Capabilities.HasConfidence = true;

    auto vr = ValidateMotionClip(clip);
    c.Check(vr.Ok(), "rotations-only clip valid");
    c.Check(clip.Frames[0].Joints[0].Rotation.has_value(), "rotation preserved");
    c.Check(NearlyEqual(clip.Frames[1].Joints[0].Rotation->w, 0.7071f, 1e-3f), "rotation value preserved");
    c.Check(!clip.Frames[0].Joints[0].Position.has_value(), "position absent not invented");
    c.Check(clip.Frames[0].Root.has_value() && clip.Frames[0].Root->Rotation.has_value(), "root rotation preserved");
    c.Check(!clip.Frames[0].Root->Position.has_value(), "root position absent not invented");
    c.Check(clip.Capabilities.HasJointRotations, "capability declares joint rotations");
    c.Check(clip.Capabilities.HasRootRotation, "capability declares root rotation");
    c.Check(!clip.Capabilities.HasJointPositions, "capability does not declare joint positions");
    c.Check(!clip.Capabilities.HasRootPosition, "capability does not declare root position");
}

static void TestCombined(PureTest::Checks& c)
{
    c.Section("08-137 MotionClip combined");
    MotionClip clip; clip.Name = "combined";
    MotionFrame f; f.TimestampSeconds = 0.0;
    f.Joints.push_back({J(SemanticRoles::Shoulder, Laterality::Left), glm::vec3(1,2,3), glm::quat(1,0,0,0), 1.0f});
    f.Root = MotionRootSample{glm::vec3(0,0,0), glm::quat(1,0,0,0)};
    clip.Frames.push_back(f);
    clip.Capabilities = {true,true,true,true,true,true,false,false};
    auto vr = ValidateMotionClip(clip);
    c.Check(vr.Ok(), "combined clip valid");
    c.Check(clip.Capabilities.HasJointPositions && clip.Capabilities.HasJointRotations, "combined declares pos+rot");
    c.Check(clip.Capabilities.HasRootPosition && clip.Capabilities.HasRootRotation, "combined declares root pos+rot");
}

static void TestPartialCapabilities(PureTest::Checks& c)
{
    c.Section("08-137 Partial capabilities / absent samples");
    MotionClip clip; clip.Name = "partial";
    MotionFrame f0; f0.TimestampSeconds = 0.0;
    f0.Joints.push_back({J(SemanticRoles::Wrist, Laterality::Left), glm::vec3(1,0,0), std::nullopt, std::nullopt});
    MotionFrame f1; f1.TimestampSeconds = 1.0;
    // joint missing in this frame - absence is allowed
    clip.Frames = {f0,f1};
    clip.Capabilities.HasTimestamps = true;
    clip.Capabilities.HasJointPositions = true;
    clip.Capabilities.HasJointRotations = false;
    auto vr = ValidateMotionClip(clip);
    c.Check(vr.Ok(), "partial clip valid");
    c.Check(clip.Frames[1].Joints.empty(), "absent sample stays absent");
    c.Check(clip.Capabilities.HasJointPositions, "global capability unchanged by absent sample");
    c.Check(!clip.Capabilities.HasJointRotations, "no invented rotation capability");
}

static void TestMetadata(PureTest::Checks& c)
{
    c.Section("08-137 Metadata");
    MotionClip known; known.Name = "known";
    known.Coordinates = {AxisDirection::PositiveY, AxisDirection::NegativeZ, AxisDirection::PositiveX, Handedness::RightHanded};
    known.Units = {DistanceUnit::Centimeters, 0.01};
    known.Capabilities.HasCoordinateMetadata = true;
    known.Capabilities.HasUnitMetadata = true;
    known.Capabilities.HasTimestamps = true;
    known.Frames.push_back(MotionFrame{0.0, {}, std::nullopt});
    auto vr1 = ValidateMotionClip(known);
    c.Check(vr1.Ok(), "known metadata valid");
    c.Check(known.Coordinates.UpAxis == AxisDirection::PositiveY, "up axis preserved");
    c.Check(known.Units.Unit == DistanceUnit::Centimeters, "unit preserved");
    c.Check(known.Units.MetersPerUnit.has_value() && *known.Units.MetersPerUnit == 0.01, "meters per unit preserved");

    MotionClip unknown; unknown.Name = "unknown";
    unknown.Coordinates = {}; unknown.Units = {};
    unknown.Capabilities.HasCoordinateMetadata = false;
    unknown.Capabilities.HasUnitMetadata = false;
    unknown.Capabilities.HasTimestamps = true;
    unknown.Frames.push_back(MotionFrame{0.0, {}, std::nullopt});
    auto vr2 = ValidateMotionClip(unknown);
    c.Check(vr2.Ok(), "unknown metadata valid");
    c.Check(unknown.Coordinates.UpAxis == AxisDirection::Unknown, "unknown up axis explicit");
    c.Check(unknown.Units.Unit == DistanceUnit::Unknown, "unknown unit explicit");
}

static void TestInvalid(PureTest::Checks& c)
{
    c.Section("08-137 Invalid data");
    auto hasErr = [](const MotionValidationResult& r, const char* substr){ for (auto& e:r.Errors) if (e.Message.find(substr)!=std::string::npos) return true; return false; };

    MotionClip badTs; badTs.Name="badts"; badTs.Capabilities.HasTimestamps=true;
    badTs.Frames.push_back(MotionFrame{std::numeric_limits<double>::quiet_NaN(), {}, std::nullopt});
    c.Check(hasErr(ValidateMotionClip(badTs), "not finite"), "NaN timestamp rejected");

    MotionClip badInf; badInf.Name="badinf"; badInf.Capabilities.HasTimestamps=true;
    badInf.Frames.push_back(MotionFrame{std::numeric_limits<double>::infinity(), {}, std::nullopt});
    c.Check(hasErr(ValidateMotionClip(badInf), "not finite"), "Inf timestamp rejected");

    MotionClip badOrder; badOrder.Name="order"; badOrder.Capabilities.HasTimestamps=true;
    badOrder.Frames.push_back(MotionFrame{1.0, {}, std::nullopt});
    badOrder.Frames.push_back(MotionFrame{0.5, {}, std::nullopt});
    c.Check(hasErr(ValidateMotionClip(badOrder), "strictly increasing"), "unordered timestamps rejected");

    MotionClip dup; dup.Name="dup"; dup.Capabilities.HasTimestamps=true; dup.Capabilities.HasJointPositions=true;
    MotionFrame fd; fd.TimestampSeconds=0.0;
    fd.Joints.push_back({J(SemanticRoles::Wrist,Laterality::Left), glm::vec3(0,0,0), std::nullopt, std::nullopt});
    fd.Joints.push_back({J(SemanticRoles::Wrist,Laterality::Left), glm::vec3(1,0,0), std::nullopt, std::nullopt});
    dup.Frames.push_back(fd);
    c.Check(hasErr(ValidateMotionClip(dup), "Duplicate joint identifier"), "duplicate joint in frame rejected");

    MotionClip badPos; badPos.Name="badpos"; badPos.Capabilities.HasTimestamps=true; badPos.Capabilities.HasJointPositions=true;
    MotionFrame fp; fp.TimestampSeconds=0.0;
    fp.Joints.push_back({J(SemanticRoles::Wrist,Laterality::Left), glm::vec3(std::numeric_limits<float>::quiet_NaN(),0,0), std::nullopt, std::nullopt});
    badPos.Frames.push_back(fp);
    c.Check(hasErr(ValidateMotionClip(badPos), "non-finite"), "NaN position rejected");

    MotionClip badQuat; badQuat.Name="badquat"; badQuat.Capabilities.HasTimestamps=true; badQuat.Capabilities.HasJointRotations=true;
    MotionFrame fq; fq.TimestampSeconds=0.0;
    fq.Joints.push_back({J(SemanticRoles::Wrist,Laterality::Left), std::nullopt, glm::quat(0,0,0,0), std::nullopt});
    badQuat.Frames.push_back(fq);
    c.Check(hasErr(ValidateMotionClip(badQuat), "zero/near-zero magnitude"), "zero quaternion rejected");

    MotionClip badConf; badConf.Name="badconf"; badConf.Capabilities.HasTimestamps=true; badConf.Capabilities.HasJointPositions=true; badConf.Capabilities.HasConfidence=true;
    MotionFrame fc; fc.TimestampSeconds=0.0;
    fc.Joints.push_back({J(SemanticRoles::Wrist,Laterality::Left), glm::vec3(0,0,0), std::nullopt, 1.5f});
    badConf.Frames.push_back(fc);
    c.Check(hasErr(ValidateMotionClip(badConf), "[0,1]"), "confidence out of range rejected");

    MotionClip badConfN; badConfN.Name="badconfn"; badConfN.Capabilities.HasTimestamps=true; badConfN.Capabilities.HasJointPositions=true; badConfN.Capabilities.HasConfidence=true;
    MotionFrame fcn; fcn.TimestampSeconds=0.0;
    fcn.Joints.push_back({J(SemanticRoles::Wrist,Laterality::Left), glm::vec3(0,0,0), std::nullopt, std::numeric_limits<float>::quiet_NaN()});
    badConfN.Frames.push_back(fcn);
    c.Check(hasErr(ValidateMotionClip(badConfN), "Confidence"), "NaN confidence rejected");

    MotionClip badRoot; badRoot.Name="badroot"; badRoot.Capabilities.HasTimestamps=true; badRoot.Capabilities.HasRootPosition=true;
    MotionFrame fr; fr.TimestampSeconds=0.0;
    fr.Root = MotionRootSample{glm::vec3(std::numeric_limits<float>::infinity(),0,0), std::nullopt};
    badRoot.Frames.push_back(fr);
    c.Check(hasErr(ValidateMotionClip(badRoot), "Root position"), "invalid root rejected");
}

int main()
{
    PureTest::Checks c;
    TestPositionsOnly(c);
    TestRotationsOnly(c);
    TestCombined(c);
    TestPartialCapabilities(c);
    TestMetadata(c);
    TestInvalid(c);

    std::cout << "\n=== 08-137 MotionClip summary ===\n";
    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\nTotal:  " << c.Total() << "\n";
    return c.Failed == 0 ? 0 : 1;
}
