#include "Pure/TestSupport.hpp"

#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Animation/SemanticPoseApplier.hpp"
#include "Animation/TwistDistribution.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a-b) <= eps; }
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
{ return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s); }
static SemanticRoleKey RK(const char* role, Laterality lat) { return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }

static Model MakeModelFromRoot(const ModelNode& root)
{
    Model m; m.Name = "Rig"; m.RootNode = root;
    std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){
        m.NodeTable.push_back(std::make_shared<ModelNode>(node));
        for (const auto& ch : node.Children) flatten(ch);
    };
    m.NodeTable.clear();
    flatten(m.RootNode);
    return m;
}

static ModelNode N(const std::string& name, const glm::vec3& t, const glm::quat& r = QId(), const glm::vec3& s = glm::vec3(1.0f))
{ ModelNode n; n.Name=name; n.LocalTransform=TRS(t,r,s); return n; }

static float TwistAngleAroundAxisDeg(const glm::quat& q, const glm::vec3& axisUnit)
{
    glm::quat nq = glm::normalize(q);
    glm::vec3 v(nq.x,nq.y,nq.z);
    float s = glm::dot(v, glm::normalize(axisUnit));
    float ang = 2.0f * std::atan2(s, nq.w);
    return glm::degrees(ang);
}

static float QuatAngleDeg(const glm::quat& a, const glm::quat& b)
{
    return SemanticPoseQuatAngleDegrees(a,b);
}

struct ForearmRig {
    Model model;
    ReferencePose ref;
    SkeletonProfile profile;
    // names
    std::string elbow = "Elbow_R";
    std::string twist1 = "ForearmTwist1";
    std::string twist2 = "ForearmTwist2";
    std::string wrist = "Wrist_R";
};

static ForearmRig BuildForearmRig(int twistCount, const std::vector<float>& weights)
{
    // Axis along +X from Elbow to Wrist.
    ModelNode root = N("Root", glm::vec3(0,0,0));
    ModelNode shoulder = N("Shoulder_R", glm::vec3(-0.2f,1.4f,0));
    ModelNode elbow = N("Elbow_R", glm::vec3(-0.3f,0,0));
    ModelNode wrist = N("Wrist_R", glm::vec3(-1.0f,0,0)); // end at +X direction? wait: axis is direction to end in start local.
    // We want axis in elbow local space to be +X. End (wrist) position in elbow-local reference = wrist.localTranslation composed (if direct child).
    // So wrist as direct child with translation (1,0,0) gives axis +X.
    wrist = N("Wrist_R", glm::vec3(1.0f,0,0));

    if (twistCount == 0)
    {
        elbow.Children.push_back(wrist);
    }
    else if (twistCount == 1)
    {
        ModelNode t1 = N("ForearmTwist1", glm::vec3(0.33f,0,0));
        t1.Children.push_back(wrist); // wrist now at 0.67 from twist1, total 1.0 in elbow space
        // but easier keep wrist as child of twist1 with remaining translation
        t1.Children.clear();
        t1 = N("ForearmTwist1", glm::vec3(0.33f,0,0));
        ModelNode w = N("Wrist_R", glm::vec3(0.67f,0,0));
        t1.Children.push_back(w);
        elbow.Children.push_back(t1);
    }
    else // 2
    {
        ModelNode t1 = N("ForearmTwist1", glm::vec3(0.25f,0,0));
        ModelNode t2 = N("ForearmTwist2", glm::vec3(0.35f,0,0));
        ModelNode w = N("Wrist_R", glm::vec3(0.40f,0,0));
        t2.Children.push_back(w);
        t1.Children.push_back(t2);
        elbow.Children.push_back(t1);
    }

    shoulder.Children.push_back(elbow);
    root.Children.push_back(shoulder);

    ForearmRig rig;
    rig.model = MakeModelFromRoot(root);
    auto refOpt = ReferencePose::CaptureBindPose(rig.model);
    // ref must exist
    rig.ref = *refOpt;

    SkeletonProfile prof("forearm");
    prof.AddBoneRef(BoneRef({"Root","Shoulder_R"}, "Shoulder_R"));
    prof.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R"}, "Shoulder_R"));
    prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R"));
    prof.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R"));

    // wrist ref (depends on path)
    if (twistCount == 0)
    {
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","Wrist_R"}, "Wrist_R"));
        prof.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R","Wrist_R"}, "Wrist_R"));
    }
    else if (twistCount == 1)
    {
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","Wrist_R"}, "Wrist_R"));
        prof.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","Wrist_R"}, "Wrist_R"));
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1"}, "ForearmTwist1"));
        prof.SetBoneType(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1"}, "ForearmTwist1"), BoneType::Twist);
    }
    else
    {
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","ForearmTwist2","Wrist_R"}, "Wrist_R"));
        prof.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","ForearmTwist2","Wrist_R"}, "Wrist_R"));
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1"}, "ForearmTwist1"));
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","ForearmTwist2"}, "ForearmTwist2"));
        prof.SetBoneType(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1"}, "ForearmTwist1"), BoneType::Twist);
        prof.SetBoneType(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","ForearmTwist2"}, "ForearmTwist2"), BoneType::Twist);
    }

    // Deformation chain: Shoulder -> Elbow -> Wrist (end depends on path)
    DeformationChain chain;
    chain.Id = "arm.right"; chain.Name = "Right Arm";
    chain.MainBones = { BoneRef({"Root","Shoulder_R"}, "Shoulder_R"), BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R") };
    if (twistCount == 0)
        chain.MainBones.push_back(BoneRef({"Root","Shoulder_R","Elbow_R","Wrist_R"}, "Wrist_R"));
    else if (twistCount == 1)
        chain.MainBones.push_back(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","Wrist_R"}, "Wrist_R"));
    else
        chain.MainBones.push_back(BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","ForearmTwist2","Wrist_R"}, "Wrist_R"));

    // segments: shoulder->elbow (no twist), elbow->wrist (twist)
    DeformationChainSegment seg0; seg0.StartBone = chain.MainBones[0]; seg0.EndBone = chain.MainBones[1];
    DeformationChainSegment seg1; seg1.StartBone = chain.MainBones[1]; seg1.EndBone = chain.MainBones[2];
    if (twistCount == 1)
    {
        seg1.Auxiliaries.push_back({BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1"}, "ForearmTwist1"), BoneType::Twist, weights.empty() ? 1.0f : weights[0]});
    }
    else if (twistCount == 2)
    {
        seg1.Auxiliaries.push_back({BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1"}, "ForearmTwist1"), BoneType::Twist, weights.size()>0?weights[0]:0.5f});
        seg1.Auxiliaries.push_back({BoneRef({"Root","Shoulder_R","Elbow_R","ForearmTwist1","ForearmTwist2"}, "ForearmTwist2"), BoneType::Twist, weights.size()>1?weights[1]:0.5f});
    }
    chain.Segments = {seg0, seg1};
    prof.AddDeformationChain(chain);

    rig.profile = prof;
    return rig;
}

static glm::quat GetLocalRot(const DeformableRigPose& pose, const std::string& name)
{
    auto idx = pose.FindNodeIndexByName(name);
    glm::vec3 t,s; glm::quat r=QId();
    ReferencePose::DecomposeLocalTransformTRS(pose.LocalTransforms[*idx], t, r, s);
    return glm::normalize(r);
}

int main()
{
    PureTest::Checks c;

    c.Section("A - Forearm 90deg twist with 2 twist bones (60/30 weights -> 54/36 deg of 90)");
    {
        ForearmRig rig = BuildForearmRig(2, {0.6f, 0.4f});
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(1,0,0))); // pure twist around +X (segment axis)

        auto res = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        c.Check(res.Ok, "ok");
        c.Check(res.TwistDistributedNodeCount > 0, "twist distributed");

        glm::vec3 axis(1,0,0);
        float mainTwist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "Elbow_R"), axis);
        float t1Twist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "ForearmTwist1"), axis);
        float t2Twist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "ForearmTwist2"), axis);

        // weights 0.6/0.4 sum to 1 -> main gets swing only (0 twist), aux get 54 and 36 degrees
        c.Check(Near(mainTwist, 0.0f, 2.0f), "main bone has ~0 twist (swing only)");
        c.Check(Near(t1Twist, 54.0f, 2.0f), "twist1 gets 54 deg");
        c.Check(Near(t2Twist, 36.0f, 2.0f), "twist2 gets 36 deg");
        c.Check(Near(t1Twist + t2Twist + mainTwist, 90.0f, 2.0f), "sum = 90 deg");
    }

    c.Section("B - Thigh independent chain (same mechanism, different chain)");
    {
        // Build a thigh-like rig: Hip -> ThighTwist -> Knee
        ModelNode root = N("Root", glm::vec3(0,0,0));
        ModelNode hip = N("Hip_R", glm::vec3(-0.1f,0.9f,0));
        ModelNode thighTwist = N("ThighTwist_R", glm::vec3(0,-0.2f,0));
        ModelNode knee = N("Knee_R", glm::vec3(0,-0.3f,0));
        thighTwist.Children.push_back(knee);
        hip.Children.push_back(thighTwist);
        root.Children.push_back(hip);
        Model m = MakeModelFromRoot(root);
        auto ref = *ReferencePose::CaptureBindPose(m);

        SkeletonProfile prof("thigh");
        prof.AddBoneRef(BoneRef({"Root","Hip_R"},"Hip_R"));
        prof.AddSemanticAssociation(SemanticRole("Hip"), Laterality::Right, std::nullopt, BoneRef({"Root","Hip_R"},"Hip_R"));
        prof.AddBoneRef(BoneRef({"Root","Hip_R","ThighTwist_R","Knee_R"},"Knee_R"));
        prof.AddSemanticAssociation(SemanticRole("Knee"), Laterality::Right, std::nullopt, BoneRef({"Root","Hip_R","ThighTwist_R","Knee_R"},"Knee_R"));
        prof.AddBoneRef(BoneRef({"Root","Hip_R","ThighTwist_R"},"ThighTwist_R"));
        prof.SetBoneType(BoneRef({"Root","Hip_R","ThighTwist_R"},"ThighTwist_R"), BoneType::Twist);

        DeformationChain chain; chain.Id="leg.right"; chain.Name="Right Leg";
        chain.MainBones = { BoneRef({"Root","Hip_R"},"Hip_R"), BoneRef({"Root","Hip_R","ThighTwist_R","Knee_R"},"Knee_R") };
        DeformationChainSegment seg; seg.StartBone = chain.MainBones[0]; seg.EndBone = chain.MainBones[1];
        seg.Auxiliaries.push_back({BoneRef({"Root","Hip_R","ThighTwist_R"},"ThighTwist_R"), BoneType::Twist, 1.0f});
        chain.Segments = {seg};
        prof.AddDeformationChain(chain);

        // axis from hip to knee in hip local: (0,-0.5,0) normalized => (0,-1,0)
        SemanticPose pose;
        pose.SetRotation(RK("Hip", Laterality::Right), QDeg(60.0f, glm::vec3(0,-1,0))); // pure twist around segment axis
        auto res = ApplySemanticPoseToRig(prof, ref, m, pose);
        c.Check(res.Ok, "ok");
        glm::vec3 axis(0,-1,0);
        float hipTwist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "Hip_R"), axis);
        float thighTwistAng = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "ThighTwist_R"), axis);
        c.Check(Near(hipTwist, 0.0f, 2.0f), "hip twist ~0");
        c.Check(Near(thighTwistAng, 60.0f, 2.0f), "thigh twist gets 60");
        c.Check(Near(hipTwist + thighTwistAng, 60.0f, 2.0f), "sum 60");
    }

    c.Section("C - No twist bones => full twist stays on main bone");
    {
        ForearmRig rig = BuildForearmRig(0, {});
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(1,0,0)));
        auto res = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        c.Check(res.Ok, "ok");
        c.Check(res.TwistDistributedNodeCount == 0, "no distribution");
        float mainTwist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "Elbow_R"), glm::vec3(1,0,0));
        c.Check(Near(mainTwist, 90.0f, 1.0f), "full 90 on main");
        // wrist local unchanged
        auto iWrist = *res.Pose.FindNodeIndexByName("Wrist_R");
        auto refBuilt = *DeformableRigPose::BuildFromReferencePose(rig.model, rig.ref);
        c.Check(Near(QuatAngleDeg(GetLocalRot(res.Pose, "Wrist_R"), GetLocalRot(refBuilt, "Wrist_R")), 0.0f, 0.01f), "wrist unchanged");
    }

    c.Section("D - Swing+Twist: only twist distributed, swing preserved on main bone");
    {
        ForearmRig rig = BuildForearmRig(1, {1.0f});
        // rotation: 45 deg around X (twist axis) + 30 deg around Y (swing/bend)
        glm::quat twist = QDeg(45.0f, glm::vec3(1,0,0));
        glm::quat swing = QDeg(30.0f, glm::vec3(0,1,0));
        glm::quat combined = glm::normalize(swing * twist); // swing then? no: our decomposition returns swing*twist = q
        // use swing*twist as delta
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), combined);

        auto res = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        c.Check(res.Ok, "ok");

        // twist bone should get ~45 deg around X
        float t1Twist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "ForearmTwist1"), glm::vec3(1,0,0));
        c.Check(Near(t1Twist, 45.0f, 2.5f), "twist bone gets axial component ~45");

        // main bone should retain swing (bending around Y). Its twist around X should be ~0.
        float mainTwist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "Elbow_R"), glm::vec3(1,0,0));
        c.Check(Near(mainTwist, 0.0f, 2.5f), "main has ~0 axial twist left");

        // main bone should still have a rotation (the swing)
        float mainTotal = QuatAngleDeg(GetLocalRot(res.Pose, "Elbow_R"), QId());
        c.Check(mainTotal > 15.0f, "main keeps swing rotation");

        // total end-effector orientation should match applying full delta without distribution
        ForearmRig rigNoTwist = BuildForearmRig(0, {});
        SemanticPose pose2; pose2.SetRotation(RK("Elbow", Laterality::Right), combined);
        auto resNoDist = ApplySemanticPoseToRig(rigNoTwist.profile, rigNoTwist.ref, rigNoTwist.model, pose2);
        // compare global of wrist (end effector)
        glm::mat4 gWristDist = res.Pose.GetGlobalTransformOrIdentity(*res.Pose.FindNodeIndexByName("Wrist_R"));
        glm::mat4 gWristNo = resNoDist.Pose.GetGlobalTransformOrIdentity(*resNoDist.Pose.FindNodeIndexByName("Wrist_R"));
        // globals should be very close (same total twist distributed along same axis chain)
        bool close = true;
        for(int col=0;col<4 && close;++col) for(int row=0;row<4 && close;++row)
            if (std::fabs(gWristDist[col][row] - gWristNo[col][row]) > 0.02f) close=false;
        c.Check(close, "end-effector global close to no-distribution result");
    }

    c.Section("E - Weights / invalid configs");
    {
        // zero weight for one bone (and other gets 1.0) -> valid
        ForearmRig rig = BuildForearmRig(2, {1.0f, 0.0f});
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(1,0,0)));
        auto res = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        c.Check(res.Ok, "ok");
        float t1 = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "ForearmTwist1"), glm::vec3(1,0,0));
        float t2 = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "ForearmTwist2"), glm::vec3(1,0,0));
        c.Check(Near(t1, 90.0f, 2.0f), "weight 1 gets all");
        c.Check(Near(std::fabs(t2), 0.0f, 2.0f), "weight 0 gets none");

        // invalid sum (0.5+0.2 != 1) -> should not distribute, keep full on main
        ForearmRig rigBad = BuildForearmRig(2, {0.5f, 0.2f});
        SemanticPose pose2; pose2.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(1,0,0)));
        auto resBad = ApplySemanticPoseToRig(rigBad.profile, rigBad.ref, rigBad.model, pose2);
        c.Check(resBad.Ok, "still ok structurally");
        float mainBad = TwistAngleAroundAxisDeg(GetLocalRot(resBad.Pose, "Elbow_R"), glm::vec3(1,0,0));
        c.Check(Near(mainBad, 90.0f, 2.0f), "invalid weights => fallback to main bone");
    }

    c.Section("F - Hierarchy / other chains untouched / no double apply");
    {
        ForearmRig rig = BuildForearmRig(1, {1.0f});
        // add left shoulder chain unaffected
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(1,0,0)));
        auto res = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        auto refBuilt = *DeformableRigPose::BuildFromReferencePose(rig.model, rig.ref);
        // Shoulder unchanged
        c.Check(Near(QuatAngleDeg(GetLocalRot(res.Pose,"Shoulder_R"), GetLocalRot(refBuilt,"Shoulder_R")), 0.0f, 0.01f), "shoulder unchanged");
        // Wrist local unchanged (twist distributed to twist bone, not wrist)
        c.Check(Near(QuatAngleDeg(GetLocalRot(res.Pose,"Wrist_R"), GetLocalRot(refBuilt,"Wrist_R")), 0.0f, 0.01f), "wrist local unchanged");
        // Global composition single (manual)
        auto iElbow = *res.Pose.FindNodeIndexByName("Elbow_R");
        auto iT1 = *res.Pose.FindNodeIndexByName("ForearmTwist1");
        auto iWrist = *res.Pose.FindNodeIndexByName("Wrist_R");
        auto iShoulder = *res.Pose.FindNodeIndexByName("Shoulder_R");
        auto iRoot = *res.Pose.FindNodeIndexByName("Root");
        glm::mat4 g = res.Pose.LocalTransforms[iRoot] * res.Pose.LocalTransforms[iShoulder] * res.Pose.LocalTransforms[iElbow] * res.Pose.LocalTransforms[iT1] * res.Pose.LocalTransforms[iWrist];
        bool close=true; auto gW=res.Pose.GetGlobalTransformOrIdentity(iWrist);
        for(int col=0;col<4&&close;++col) for(int row=0;row<4&&close;++row) if(std::fabs(g[col][row]-gW[col][row])>1e-4f) close=false;
        c.Check(close, "global chain matches manual composition");
    }

    c.Section("G - No mutation and determinism");
    {
        ForearmRig rig = BuildForearmRig(2, {0.5f, 0.5f});
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(70.0f, glm::vec3(1,0,0)));
        SemanticPose poseCopy = pose;
        auto refLocalsBefore = rig.ref.GetNodeLocalTransforms();
        auto r1 = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        auto r2 = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose);
        c.Check(r1.Ok && r2.Ok, "ok");
        // deterministic
        bool same=true;
        for(size_t i=0;i<r1.Pose.GetNodeCount();++i) {
            auto g1=r1.Pose.GetGlobalTransformOrIdentity(i); auto g2=r2.Pose.GetGlobalTransformOrIdentity(i);
            for(int col=0;col<4&&same;++col) for(int row=0;row<4&&same;++row) if(std::fabs(g1[col][row]-g2[col][row])>1e-6f) same=false;
        }
        c.Check(same, "deterministic");
        // no mutation
        auto cmp = CompareSemanticPose(pose, poseCopy);
        c.Check(cmp.Ok && cmp.Equivalent, "semantic pose not mutated");
        bool refSame=true;
        for(size_t i=0;i<refLocalsBefore.size();++i)
            for(int col=0;col<4&&refSame;++col) for(int row=0;row<4&&refSame;++row)
                if(std::fabs(rig.ref.GetNodeLocalTransforms()[i][col][row]-refLocalsBefore[i][col][row])>1e-6f) refSame=false;
        c.Check(refSame, "reference pose not mutated");
    }

    c.Section("H - Disabled option keeps previous behavior");
    {
        ForearmRig rig = BuildForearmRig(1, {1.0f});
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(1,0,0)));
        SemanticPoseApplyOptions opt; opt.EnableTwistDistribution = false;
        auto res = ApplySemanticPoseToRig(rig.profile, rig.ref, rig.model, pose, opt);
        c.Check(res.Ok, "ok");
        c.Check(res.TwistDistributedNodeCount == 0, "no distribution when disabled");
        float mainTwist = TwistAngleAroundAxisDeg(GetLocalRot(res.Pose, "Elbow_R"), glm::vec3(1,0,0));
        c.Check(Near(mainTwist, 90.0f, 1.0f), "full twist on main when disabled");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
