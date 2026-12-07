#include "Pure/TestSupport.hpp"

#include "Animation/AnimationEvaluator.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/RigSemanticPoseExtractor.hpp"
#include "Animation/SemanticPose.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt)
{
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}
static bool Near(float a, float b, float eps = 1e-4f) { return std::abs(a-b) <= eps; }
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QAxisDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }

static std::shared_ptr<ModelNode> MakeNode(const std::string& name, const glm::mat4& local)
{
    auto n = std::make_shared<ModelNode>();
    n->Name = name;
    n->LocalTransform = local;
    return n;
}

// Build a simple model: Root -> Hip -> Knee -> Ankle (+ Shoulder -> Elbow)
struct TestRigModel
{
    Model model;
    std::shared_ptr<ModelNode> root;
    std::shared_ptr<ModelNode> hip;
    std::shared_ptr<ModelNode> knee;
    std::shared_ptr<ModelNode> ankle;
    std::shared_ptr<ModelNode> shoulder;
    std::shared_ptr<ModelNode> elbow;
};

static TestRigModel BuildModel()
{
    TestRigModel t;
    // Build tree as value nodes, then own it via shared_ptr so NodeTable can alias.
    ModelNode root;
    root.Name = "Root"; root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0,0));
    ModelNode hip; hip.Name = "Hip_L"; hip.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,1,0));
    ModelNode knee; knee.Name = "Knee_L"; knee.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,-0.5f,0));
    ModelNode ankle; ankle.Name = "Ankle_L"; ankle.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,-0.5f,0));
    ModelNode shoulder; shoulder.Name = "Shoulder_L"; shoulder.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.2f,1.5f,0));
    ModelNode elbow; elbow.Name = "Elbow_L"; elbow.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.3f,0,0));

    hip.Children.push_back(knee);
    hip.Children[0].Children.push_back(ankle);
    shoulder.Children.push_back(elbow);
    root.Children.push_back(hip);
    root.Children.push_back(shoulder);

    t.model.Name = "TestRig";
    auto rootOwner = std::make_shared<ModelNode>(root);
    t.model.RootNode = *rootOwner; // value copy for RootNode
    // NodeTable must reference the nodes inside t.model.RootNode (the value tree).
    // Re-own t.model.RootNode storage via a shared_ptr aliasing wrapper.
    auto rootOwner2 = std::make_shared<ModelNode>(); // dummy owner for aliasing safety
    // Instead, point NodeTable to addresses inside t.model.RootNode by using a no-op deleter owner.
    std::shared_ptr<ModelNode> aliasOwner(&t.model.RootNode, [](ModelNode*){});
    t.model.NodeTable.clear();
    std::function<void(ModelNode&)> collect = [&](ModelNode& n){
        t.model.NodeTable.push_back(std::shared_ptr<ModelNode>(aliasOwner, &n));
        for (auto& c : n.Children) collect(c);
    };
    collect(t.model.RootNode);
    return t;
}

static SkeletonProfile BuildProfile(const Model& model)
{
    // Profile uses BoneRef paths matching the model hierarchy.
    SkeletonProfile p("TestProfile");
    // paths (root-to-node)
    p.AddSemanticAssociation(SemanticRole("Hip"), Laterality::Left, std::nullopt, BoneRef::FromPathString("Root/Hip_L"));
    p.AddSemanticAssociation(SemanticRole("Knee"), Laterality::Left, std::nullopt, BoneRef::FromPathString("Root/Hip_L/Knee_L"));
    p.AddSemanticAssociation(SemanticRole("Ankle"), Laterality::Left, std::nullopt, BoneRef::FromPathString("Root/Hip_L/Knee_L/Ankle_L"));
    p.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Left, std::nullopt, BoneRef::FromPathString("Root/Shoulder_L"));
    p.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Left, std::nullopt, BoneRef::FromPathString("Root/Shoulder_L/Elbow_L"));
    (void)model;
    return p;
}

static AnimationClip MakeClip()
{
    AnimationClip clip;
    clip.Name = "test_clip";
    clip.TicksPerSecond = 1.0;
    clip.Duration = 1.0;

    // Animate elbow: at t=0 identity rotation, at t=1 90deg around Z
    AnimationTrack elbow;
    elbow.NodeIndex = 5; // Root(0),Hip(1),Knee(2),Ankle(3),Shoulder(4),Elbow(5)
    elbow.NodeName = "Elbow_L";
    elbow.RotationKeys.push_back({0.0, QId()});
    elbow.RotationKeys.push_back({1.0, QAxisDeg(90.0f, {0,0,1})});
    clip.Tracks.push_back(elbow);

    // Animate knee: constant 30deg around X
    AnimationTrack knee;
    knee.NodeIndex = 2;
    knee.NodeName = "Knee_L";
    knee.RotationKeys.push_back({0.0, QAxisDeg(30.0f, {1,0,0})});
    knee.RotationKeys.push_back({1.0, QAxisDeg(30.0f, {1,0,0})});
    clip.Tracks.push_back(knee);
    return clip;
}

int main()
{
    PureTest::Checks c;

    c.Section("08-161 synthetic: evaluated clip -> SemanticPose delta");
    {
        TestRigModel rig = BuildModel();
        SkeletonProfile profile = BuildProfile(rig.model);

        auto refPose = ReferencePose::CaptureBindPose(rig.model);
        c.Check(refPose.has_value(), "reference pose captured");
        c.Check(refPose->IsValid(), "reference pose valid");

        AnimationClip clip = MakeClip();
        // evaluate at t=0.5 -> elbow should be 45deg, knee 30deg
        auto result = ExtractSemanticPoseFromClip(profile, *refPose, rig.model, clip, 0.5f);
        c.Check(result.Ok, "extraction ok");

        auto elbowQ = result.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(elbowQ.Status == SemanticPoseRoleStatus::Found, "elbow role found");
        if (elbowQ.Status == SemanticPoseRoleStatus::Found)
        {
            // Reference local rotation for elbow bind is identity (pure translation matrix)
            // pose local at t=0.5 is 45deg around Z. Delta = inv(ref) * pose = identity * 45deg = 45deg.
            float ang = SemanticPoseQuatAngleDegrees(*elbowQ.LocalDelta, QAxisDeg(45.0f, {0,0,1}));
            c.Check(Near(ang, 0.0f, 0.1f), "elbow delta is 45deg at t=0.5");
        }

        auto kneeQ = result.Pose.GetRotation(RK("Knee", Laterality::Left));
        c.Check(kneeQ.Status == SemanticPoseRoleStatus::Found, "knee role found");
        if (kneeQ.Status == SemanticPoseRoleStatus::Found)
        {
            float ang = SemanticPoseQuatAngleDegrees(*kneeQ.LocalDelta, QAxisDeg(30.0f, {1,0,0}));
            c.Check(Near(ang, 0.0f, 0.1f), "knee delta is 30deg");
        }

        // roles with no track keep bind pose => delta identity relative to bind reference
        auto hipQ = result.Pose.GetRotation(RK("Hip", Laterality::Left));
        c.Check(hipQ.Status == SemanticPoseRoleStatus::Found, "hip found (no track, bind == ref)");
        if (hipQ.Status == SemanticPoseRoleStatus::Found)
        {
            float ang = SemanticPoseQuatAngleDegrees(*hipQ.LocalDelta, QId());
            c.Check(Near(ang, 0.0f, 0.1f), "hip delta identity when no track and ref==bind");
        }
    }

    c.Section("08-161 determinism and isolation");
    {
        TestRigModel rig = BuildModel();
        SkeletonProfile profile = BuildProfile(rig.model);
        auto refPose = ReferencePose::CaptureBindPose(rig.model);
        AnimationClip clip = MakeClip();

        auto r1 = ExtractSemanticPoseFromClip(profile, *refPose, rig.model, clip, 0.25f);
        auto r2 = ExtractSemanticPoseFromClip(profile, *refPose, rig.model, clip, 0.25f);
        c.Check(r1.Ok && r2.Ok, "ok");
        auto q1 = r1.Pose.GetRotation(RK("Elbow", Laterality::Left));
        auto q2 = r2.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q1.Status == SemanticPoseRoleStatus::Found && q2.Status == SemanticPoseRoleStatus::Found, "found");
        float det = SemanticPoseQuatAngleDegrees(*q1.LocalDelta, *q2.LocalDelta);
        c.Check(Near(det,0.0f,0.1f), "deterministic");

        // original clip not modified
        c.Check(clip.Tracks.size() == 2, "clip tracks intact");
        c.Check(Near((float)clip.Tracks[0].RotationKeys[1].Value.z, QAxisDeg(90.0f,{0,0,1}).z, 0.01f), "clip data intact");
        // reference pose not modified
        auto refPose2 = ReferencePose::CaptureBindPose(rig.model);
        c.Check(refPose2.has_value(), "ref pose recapturable");
    }

    c.Section("08-161 convention with non-bind reference pose");
    {
        TestRigModel rig = BuildModel();
        SkeletonProfile profile = BuildProfile(rig.model);
        auto refPose = ReferencePose::CaptureBindPose(rig.model);
        if (!c.Check(refPose.has_value(), "ref pose captured")) { std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n"; return 1; }

        // Make a reference pose where elbow has a 30deg reference rotation.
        // We do this by capturing from a clip frame that sets elbow to 30deg.
        AnimationClip refClip;
        refClip.Name = "ref"; refClip.TicksPerSecond = 1.0; refClip.Duration = 1.0;
        AnimationTrack t; t.NodeIndex = 5; t.NodeName = "Elbow_L";
        t.RotationKeys.push_back({0.0, QAxisDeg(30.0f,{0,0,1})});
        refClip.Tracks.push_back(t);
        auto refPose30 = ReferencePose::CaptureFromClipFrame(rig.model, refClip, 0.0);
        if (!c.Check(refPose30.has_value(), "ref pose at 30deg captured")) { std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n"; return 1; }

        // Evaluate actual clip at t=1.0 => elbow 90deg absolute local.
        AnimationClip clip = MakeClip();
        auto result = ExtractSemanticPoseFromClip(profile, *refPose30, rig.model, clip, 1.0f);
        c.Check(result.Ok, "ok");
        auto elbowQ = result.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(elbowQ.Status == SemanticPoseRoleStatus::Found, "found");
        if (elbowQ.Status == SemanticPoseRoleStatus::Found)
        {
            // delta = inv(ref30) * pose90 = -30 + 90 = 60deg
            float ang = SemanticPoseQuatAngleDegrees(*elbowQ.LocalDelta, QAxisDeg(60.0f,{0,0,1}));
            c.Check(Near(ang, 0.0f, 0.2f), "delta respects reference (90-30=60deg)");

            // Compose back: ref * delta == pose
            glm::vec3 refT, refS; glm::quat refR;
            bool dec = ReferencePose::DecomposeLocalTransformTRS(refPose30->GetNodeLocalTransforms()[5], refT, refR, refS);
            c.Check(dec, "ref decomposed");
            if (dec) {
            glm::quat composed = ApplySemanticLocalDelta(refR, *elbowQ.LocalDelta);
            float roundTrip = SemanticPoseQuatAngleDegrees(composed, QAxisDeg(90.0f,{0,0,1}));
            c.Check(Near(roundTrip, 0.0f, 0.2f), "round trip ref*delta == pose");
            }
        }
    }

    c.Section("08-161 missing/invalid roles reported");
    {
        TestRigModel rig = BuildModel();
        SkeletonProfile profile = BuildProfile(rig.model);
        // Add a role that points to a non-existent node
        profile.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Left, std::nullopt, BoneRef::FromPathString("Root/Nope/Missing"));
        // Add an ambiguous case: duplicate node names in a separate model would be needed; simulate by invalid ref
        auto refPose = ReferencePose::CaptureBindPose(rig.model);
        AnimationClip clip = MakeClip();
        auto result = ExtractSemanticPoseFromClip(profile, *refPose, rig.model, clip, 0.0f);
        c.Check(result.Ok, "extraction still ok (missing roles are not fatal)");
        c.Check(!result.Pose.HasRotation(RK("Wrist", Laterality::Left)), "missing node role absent");
        c.Check(!result.MissingRoles.empty(), "missing roles reported");
        bool foundMissing = false;
        for (auto& k : result.MissingRoles) if (k == RK("Wrist", Laterality::Left)) foundMissing = true;
        c.Check(foundMissing, "Wrist reported missing");
        // valid roles still extracted
        c.Check(result.Pose.HasRotation(RK("Elbow", Laterality::Left)), "valid elbow still extracted");
    }

    c.Section("08-161 invalid inputs");
    {
        TestRigModel rig = BuildModel();
        SkeletonProfile profile = BuildProfile(rig.model);
        // invalid reference pose (default)
        ReferencePose invalid;
        AnimationClip clip = MakeClip();
        auto r1 = ExtractSemanticPoseFromEvaluatedTracks(profile, invalid, rig.model, {});
        c.Check(!r1.Ok, "invalid ref pose fails");

        // incompatible model (different structure)
        auto refPose = ReferencePose::CaptureBindPose(rig.model);
        Model other;
        other.RootNode.Name = "Other"; other.NodeTable.clear();
        auto n = std::make_shared<ModelNode>(); n->Name="Other"; other.NodeTable.push_back(n);
        auto r2 = ExtractSemanticPoseFromEvaluatedTracks(profile, *refPose, other, {});
        c.Check(!r2.Ok, "incompatible model fails");

        // duplicate track node index
        auto refPose2 = ReferencePose::CaptureBindPose(rig.model);
        std::vector<EvaluatedAnimationTrack> bad;
        EvaluatedAnimationTrack a; a.NodeIndex = 1; a.NodeName="Hip_L"; a.HasRotation=true; a.Rotation=QId();
        bad.push_back(a); bad.push_back(a);
        auto r3 = ExtractSemanticPoseFromEvaluatedTracks(profile, *refPose2, rig.model, bad);
        c.Check(!r3.Ok, "duplicate track node index fails");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
