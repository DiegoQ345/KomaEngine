#include "Pure/TestSupport.hpp"

#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Animation/SemanticPoseApplier.hpp"
#include "Animation/DeformableRigPose.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include <functional>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
static bool NearVec(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f)
{
    return Near(a.x,b.x,eps) && Near(a.y,b.y,eps) && Near(a.z,b.z,eps);
}
static bool NearMat(const glm::mat4& a, const glm::mat4& b, float eps = 1e-4f)
{
    for (int c=0;c<4;++c) for (int r=0;r<4;++r) if (!Near(a[c][r], b[c][r], eps)) return false;
    return true;
}
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
{
    return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s);
}

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt)
{
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}


// Build properly (shared_ptr tree + NodeTable DFS)
static Model MakeModel()
{
    auto N = [](const std::string& name, const glm::vec3& t, const glm::quat& r = QId(), const glm::vec3& s = glm::vec3(1.0f)) {
        ModelNode n; n.Name = name; n.LocalTransform = TRS(t,r,s); return n;
    };

    ModelNode root = N("Root", glm::vec3(0,0,0));
    ModelNode pelvis = N("Pelvis", glm::vec3(0,1,0));
    ModelNode shoulderR = N("Shoulder_R", glm::vec3(-0.2f,1.4f,0));
    ModelNode elbowR = N("Elbow_R", glm::vec3(-0.3f,0,0));
    ModelNode wristR = N("Wrist_R", glm::vec3(-0.25f,0,0));
    ModelNode shoulderL = N("Shoulder_L", glm::vec3(0.2f,1.4f,0));
    ModelNode elbowL = N("Elbow_L", glm::vec3(0.3f,0,0));
    ModelNode wristL = N("Wrist_L", glm::vec3(0.25f,0,0));
    ModelNode hipR = N("Hip_R", glm::vec3(-0.1f,0.9f,0));
    ModelNode kneeR = N("Knee_R", glm::vec3(0,-0.4f,0));
    ModelNode hipL = N("Hip_L", glm::vec3(0.1f,0.9f,0));
    ModelNode kneeL = N("Knee_L", glm::vec3(0,-0.4f,0));

    elbowR.Children.push_back(wristR);
    shoulderR.Children.push_back(elbowR);
    elbowL.Children.push_back(wristL);
    shoulderL.Children.push_back(elbowL);
    hipR.Children.push_back(kneeR);
    hipL.Children.push_back(kneeL);

    root.Children.push_back(pelvis);
    root.Children.push_back(shoulderR);
    root.Children.push_back(shoulderL);
    root.Children.push_back(hipR);
    root.Children.push_back(hipL);

    Model m;
    m.Name = "TestRig";
    m.RootNode = root;
    m.NodeTable.clear();
    // Build NodeTable as DFS shared_ptrs pointing into a tree copy.
    // We need stable shared_ptrs that own the nodes. Easiest: clone recursively into shared_ptr.
    std::function<std::shared_ptr<ModelNode>(const ModelNode&)> clone = [&](const ModelNode& src) -> std::shared_ptr<ModelNode> {
        auto n = std::make_shared<ModelNode>();
        n->Name = src.Name;
        n->LocalTransform = src.LocalTransform;
        n->MeshIndices = src.MeshIndices;
        for (const auto& c : src.Children) n->Children.push_back(*clone(c));
        return n;
    };
    auto rootPtr = clone(m.RootNode);
    // rebuild RootNode as value copy
    m.RootNode = *rootPtr;
    // but NodeTable must point to the nodes in the actual hierarchy we will traverse via RootNode?
    // ReferencePose traverses model.RootNode (by value) and checks NodeTable by DFS index.
    // So NodeTable entries must correspond to those nodes. Easier to store shared_ptrs to copies.
    std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node) {
        // find shared_ptr that owns this node by creating fresh shared_ptr aliasing not possible.
        // Instead build NodeTable from RootNode after cloning into a structure we control.
        auto sp = std::make_shared<ModelNode>(node);
        m.NodeTable.push_back(sp);
        // but children in sp are copies; not same objects as traversal of m.RootNode children.
        // This will break pointer identity but ReferencePose uses names/structure, not pointer identity.
        for (const auto& c : node.Children) flatten(c);
    };
    m.NodeTable.clear();
    flatten(m.RootNode);
    return m;
}

static SkeletonProfile MakeProfile()
{
    SkeletonProfile p("test");
    auto add = [&](const char* role, Laterality lat, const std::vector<std::string>& path) {
        p.AddBoneRef(BoneRef(path, path.back()));
        p.AddSemanticAssociation(SemanticRole(role), lat, std::nullopt, BoneRef(path, path.back()));
    };
    add("Pelvis", Laterality::Center, {"Root","Pelvis"});
    add("Shoulder", Laterality::Right, {"Root","Shoulder_R"});
    add("Elbow", Laterality::Right, {"Root","Shoulder_R","Elbow_R"});
    add("Wrist", Laterality::Right, {"Root","Shoulder_R","Elbow_R","Wrist_R"});
    add("Shoulder", Laterality::Left, {"Root","Shoulder_L"});
    add("Elbow", Laterality::Left, {"Root","Shoulder_L","Elbow_L"});
    add("Wrist", Laterality::Left, {"Root","Shoulder_L","Elbow_L","Wrist_L"});
    add("Hip", Laterality::Right, {"Root","Hip_R"});
    add("Knee", Laterality::Right, {"Root","Hip_R","Knee_R"});
    add("Hip", Laterality::Left, {"Root","Hip_L"});
    add("Knee", Laterality::Left, {"Root","Hip_L","Knee_L"});
    return p;
}

static std::optional<std::size_t> FindNode(const DeformableRigPose& pose, const std::string& name)
{
    return pose.FindNodeIndexByName(name);
}

int main()
{
    PureTest::Checks c;
    Model model = MakeModel();
    SkeletonProfile profile = MakeProfile();
    auto refPoseOpt = ReferencePose::CaptureBindPose(model);
    c.Check(refPoseOpt.has_value(), "reference pose captured");
    if (!refPoseOpt.has_value()) { std::cout<<"Failed to capture ref pose\n"; return 1; }
    ReferencePose refPose = *refPoseOpt;

    c.Section("A - Identity (all neutral deltas) reproduces ReferencePose");
    {
        SemanticPose pose;
        // set identity deltas for all roles
        for (const auto& assoc : profile.SemanticAssociations)
            pose.SetRotation(assoc.Key, QId());
        auto res = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(res.Ok, "ok");
        c.Check(res.Pose.Valid, "pose valid");
        c.Check(res.Pose.GetNodeCount() == refPose.GetNodeCount(), "node count matches");
        bool allMatch = true;
        for (std::size_t i = 0; i < res.Pose.GetNodeCount(); ++i)
        {
            if (!NearMat(res.Pose.LocalTransforms[i], refPose.GetNodeLocalTransforms()[i], 1e-5f)) { allMatch = false; break; }
        }
        c.Check(allMatch, "all locals match reference <= 1e-5");
        c.Check(res.AppliedRotationCount == profile.SemanticAssociations.size(), "all rotations applied");
    }

    c.Section("B - Right elbow rotation: only elbow local changes, wrist global inherits, others unchanged");
    {
        SemanticPose pose;
        const auto elbowR = RK("Elbow", Laterality::Right);
        pose.SetRotation(elbowR, QDeg(45.0f, glm::vec3(0,0,1)));

        auto base = ApplySemanticPoseToRig(profile, refPose, model, SemanticPose{}); // no deltas
        auto res = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(res.Ok && res.Pose.Valid, "ok");

        auto iShoulderR = *FindNode(res.Pose, "Shoulder_R");
        auto iElbowR = *FindNode(res.Pose, "Elbow_R");
        auto iWristR = *FindNode(res.Pose, "Wrist_R");
        auto iShoulderL = *FindNode(res.Pose, "Shoulder_L");
        auto iElbowL = *FindNode(res.Pose, "Elbow_L");
        auto iHipR = *FindNode(res.Pose, "Hip_R");
        auto iKneeR = *FindNode(res.Pose, "Knee_R");
        auto iPelvis = *FindNode(res.Pose, "Pelvis");

        // elbow local changed
        c.Check(!NearMat(res.Pose.LocalTransforms[iElbowR], refPose.GetNodeLocalTransforms()[iElbowR], 1e-4f), "elbow local changed");
        // elbow local = ref * delta
        glm::vec3 t,s; glm::quat rS = QId();
        ReferencePose::DecomposeLocalTransformTRS(refPose.GetNodeLocalTransforms()[iElbowR], t, rS, s);
        glm::mat4 expectedElbow = TRS(t, ApplySemanticLocalDelta(rS, QDeg(45.0f, glm::vec3(0,0,1))), s);
        c.Check(NearMat(res.Pose.LocalTransforms[iElbowR], expectedElbow, 1e-4f), "elbow local matches Qref*Qdelta");

        // wrist local unchanged
        c.Check(NearMat(res.Pose.LocalTransforms[iWristR], refPose.GetNodeLocalTransforms()[iWristR], 1e-5f), "wrist local unchanged");
        // wrist global changed (inherits)
        glm::mat4 wgBase = base.Pose.GetGlobalTransformOrIdentity(iWristR);
        glm::mat4 wgRes = res.Pose.GetGlobalTransformOrIdentity(iWristR);
        c.Check(!NearMat(wgBase, wgRes, 1e-4f), "wrist global changed by inheritance");

        // shoulder unchanged local
        c.Check(NearMat(res.Pose.LocalTransforms[iShoulderR], refPose.GetNodeLocalTransforms()[iShoulderR], 1e-5f), "shoulder R local unchanged");
        // left arm unchanged
        c.Check(NearMat(res.Pose.LocalTransforms[iShoulderL], refPose.GetNodeLocalTransforms()[iShoulderL], 1e-5f), "shoulder L unchanged");
        c.Check(NearMat(res.Pose.LocalTransforms[iElbowL], refPose.GetNodeLocalTransforms()[iElbowL], 1e-5f), "elbow L unchanged");
        // legs unchanged
        c.Check(NearMat(res.Pose.LocalTransforms[iHipR], refPose.GetNodeLocalTransforms()[iHipR], 1e-5f), "hip R unchanged");
        c.Check(NearMat(res.Pose.LocalTransforms[iKneeR], refPose.GetNodeLocalTransforms()[iKneeR], 1e-5f), "knee R unchanged");
        // pelvis unchanged
        c.Check(NearMat(res.Pose.LocalTransforms[iPelvis], refPose.GetNodeLocalTransforms()[iPelvis], 1e-5f), "pelvis unchanged");
    }

    c.Section("C - Shoulder rotation propagates globally to elbow/wrist, their locals unchanged");
    {
        SemanticPose pose;
        pose.SetRotation(RK("Shoulder", Laterality::Right), QDeg(30.0f, glm::vec3(0,0,1)));
        auto res = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(res.Ok, "ok");
        auto iShoulderR = *FindNode(res.Pose, "Shoulder_R");
        auto iElbowR = *FindNode(res.Pose, "Elbow_R");
        auto iWristR = *FindNode(res.Pose, "Wrist_R");

        c.Check(!NearMat(res.Pose.LocalTransforms[iShoulderR], refPose.GetNodeLocalTransforms()[iShoulderR], 1e-4f), "shoulder local changed");
        c.Check(NearMat(res.Pose.LocalTransforms[iElbowR], refPose.GetNodeLocalTransforms()[iElbowR], 1e-5f), "elbow local unchanged");
        c.Check(NearMat(res.Pose.LocalTransforms[iWristR], refPose.GetNodeLocalTransforms()[iWristR], 1e-5f), "wrist local unchanged");

        // globals changed
        glm::mat4 gElbow = res.Pose.GetGlobalTransformOrIdentity(iElbowR);
        glm::mat4 gElbowRef; { // reference global
            DeformableRigPose refAsPose = *DeformableRigPose::BuildFromReferencePose(model, refPose);
            gElbowRef = refAsPose.GetGlobalTransformOrIdentity(iElbowR);
        }
        glm::mat4 gWrist = res.Pose.GetGlobalTransformOrIdentity(iWristR);
        glm::mat4 gWristRef; {
            DeformableRigPose refAsPose = *DeformableRigPose::BuildFromReferencePose(model, refPose);
            gWristRef = refAsPose.GetGlobalTransformOrIdentity(iWristR);
        }
        c.Check(!NearMat(gElbow, gElbowRef, 1e-4f), "elbow global changed");
        c.Check(!NearMat(gWrist, gWristRef, 1e-4f), "wrist global changed");
    }

    c.Section("D - Missing role reported, no wrong node modified, others work");
    {
        SkeletonProfile partial("partial");
        // Only elbow right + a non-existent mapping
        partial.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R"));
        partial.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R"));
        // missing role: Shoulder Left mapped to a path that doesn't exist
        partial.AddBoneRef(BoneRef({"Root","Ghost_L"}, "Ghost_L"));
        partial.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Left, std::nullopt, BoneRef({"Root","Ghost_L"}, "Ghost_L"));

        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(20.0f, glm::vec3(0,0,1)));
        pose.SetRotation(RK("Shoulder", Laterality::Left), QDeg(15.0f, glm::vec3(0,0,1))); // unresolved mapping

        auto res = ApplySemanticPoseToRig(partial, refPose, model, pose);
        c.Check(res.Ok, "ok (non-fatal)");
        c.Check(res.UnresolvedRoles.size() >= 1, "unresolved role reported");
        c.Check(res.HasUnresolvedRole(RK("Shoulder", Laterality::Left)), "missing shoulder left reported");
        // valid one applied
        auto iElbowR = *FindNode(res.Pose, "Elbow_R");
        c.Check(!NearMat(res.Pose.LocalTransforms[iElbowR], refPose.GetNodeLocalTransforms()[iElbowR], 1e-4f), "elbow still applied");
        // no node got ghost changes (all other nodes same as ref except elbowR)
        int changed = 0;
        for (std::size_t i = 0; i < res.Pose.GetNodeCount(); ++i)
            if (!NearMat(res.Pose.LocalTransforms[i], refPose.GetNodeLocalTransforms()[i], 1e-5f)) ++changed;
        c.Check(changed == 1, "only elbow changed");
    }

    c.Section("E - No mutation of inputs");
    {
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(33.0f, glm::vec3(1,0,0)));
        SemanticPose poseCopy = pose;
        ReferencePose refCopy = refPose;
        // capture original locals
        auto refLocalsBefore = refPose.GetNodeLocalTransforms();
        auto modelNodeName = model.RootNode.Name;
        auto modelNodeCount = model.NodeTable.size();
        auto profileAssocCount = profile.SemanticAssociations.size();

        auto res = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(res.Ok, "ok");

        auto cmpPose = CompareSemanticPose(pose, poseCopy);
        c.Check(cmpPose.Ok && cmpPose.Equivalent, "SemanticPose not mutated");
        c.Check(refPose.GetNodeLocalTransforms().size() == refLocalsBefore.size(), "ref pose size same");
        bool refSame = true;
        for (size_t i=0;i<refLocalsBefore.size();++i) if (!NearMat(refPose.GetNodeLocalTransforms()[i], refLocalsBefore[i], 1e-6f)) { refSame=false; break; }
        c.Check(refSame, "ReferencePose not mutated");
        c.Check(model.RootNode.Name == modelNodeName, "model root unchanged");
        c.Check(model.NodeTable.size() == modelNodeCount, "model node table unchanged");
        c.Check(profile.SemanticAssociations.size() == profileAssocCount, "profile unchanged");
    }

    c.Section("F - Rotation composition and determinism (no double-apply)");
    {
        // Reference local already has a rotation; applying delta should be ref*delta, not ref*ref*delta or delta*ref.
        ModelNode root = {};
        // Build a model where elbow has a non-identity reference rotation.
        auto N = [](const std::string& name, const glm::vec3& t, const glm::quat& r = QId(), const glm::vec3& s = glm::vec3(1.0f)) {
            ModelNode n; n.Name = name; n.LocalTransform = TRS(t,r,s); return n;
        };
        ModelNode rootN = N("Root", glm::vec3(0,0,0));
        ModelNode shoulderN = N("Shoulder_R", glm::vec3(-0.2f,1.4f,0), QDeg(10.0f, glm::vec3(0,1,0)));
        ModelNode elbowN = N("Elbow_R", glm::vec3(-0.3f,0,0), QDeg(20.0f, glm::vec3(1,0,0)));
        ModelNode wristN = N("Wrist_R", glm::vec3(-0.25f,0,0), QDeg(5.0f, glm::vec3(0,0,1)));
        elbowN.Children.push_back(wristN);
        shoulderN.Children.push_back(elbowN);
        rootN.Children.push_back(shoulderN);
        Model m; m.Name="R"; m.RootNode=rootN;
        std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){ m.NodeTable.push_back(std::make_shared<ModelNode>(node)); for(const auto& ch: node.Children) flatten(ch); };
        flatten(m.RootNode);
        auto ref = ReferencePose::CaptureBindPose(m);
        c.Check(ref.has_value(), "ref captured");
        SkeletonProfile prof("p");
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R"}, "Shoulder_R"));
        prof.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R"}, "Shoulder_R"));
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R"));
        prof.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R"}, "Elbow_R"));

        SemanticPose pose;
        glm::quat delta = QDeg(35.0f, glm::vec3(0,0,1));
        pose.SetRotation(RK("Elbow", Laterality::Right), delta);
        auto r1 = ApplySemanticPoseToRig(prof, *ref, m, pose);
        auto r2 = ApplySemanticPoseToRig(prof, *ref, m, pose);
        c.Check(r1.Ok && r2.Ok, "ok");
        auto iElbow = *r1.Pose.FindNodeIndexByName("Elbow_R");
        c.Check(NearMat(r1.Pose.LocalTransforms[iElbow], r2.Pose.LocalTransforms[iElbow], 1e-6f), "deterministic");

        // check Qresult = Qreference * Qdelta (not delta*reference)
        glm::vec3 t, refS; glm::quat refR;
        ReferencePose::DecomposeLocalTransformTRS(ref->GetNodeLocalTransforms()[iElbow], t, refR, refS);
        glm::mat4 expected = TRS(t, ApplySemanticLocalDelta(refR, delta), refS);
        c.Check(NearMat(r1.Pose.LocalTransforms[iElbow], expected, 1e-4f), "matches Qref*Qdelta");
        // ensure it's not delta*ref
        glm::mat4 wrong = TRS(t, glm::normalize(glm::normalize(delta) * glm::normalize(refR)), refS);
        bool wrongSame = NearMat(wrong, expected, 1e-3f);
        // for non-commuting rotations this should differ
        c.Check(!wrongSame, "not delta*ref (order matters)");
    }

    c.Section("G - Position/scale preserved on rotation apply (identity keeps ref TRS)");
    {
        // Model with non-uniform scale and translation.
        auto N = [](const std::string& name, const glm::vec3& t, const glm::quat& r, const glm::vec3& s) {
            ModelNode n; n.Name = name; n.LocalTransform = TRS(t,r,s); return n;
        };
        ModelNode rootN = N("Root", glm::vec3(0,0,0), QId(), glm::vec3(1,1,1));
        ModelNode elbowN = N("Elbow_R", glm::vec3(-0.3f,0.1f,0.02f), QDeg(15.0f, glm::vec3(1,0,0)), glm::vec3(1.0f, 2.0f, 1.0f));
        rootN.Children.push_back(elbowN);
        Model m; m.Name="S"; m.RootNode=rootN;
        std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){ m.NodeTable.push_back(std::make_shared<ModelNode>(node)); for(const auto& ch: node.Children) flatten(ch); };
        flatten(m.RootNode);
        auto ref = ReferencePose::CaptureBindPose(m);
        c.Check(ref.has_value(), "ref captured");
        SkeletonProfile prof("p");
        prof.AddBoneRef(BoneRef({"Root","Elbow_R"}, "Elbow_R"));
        prof.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Elbow_R"}, "Elbow_R"));

        // Identity delta -> TRS preserved
        SemanticPose identity; identity.SetRotation(RK("Elbow", Laterality::Right), QId());
        auto ri = ApplySemanticPoseToRig(prof, *ref, m, identity);
        c.Check(ri.Ok, "ok");
        auto idx = *ri.Pose.FindNodeIndexByName("Elbow_R");
        c.Check(NearMat(ri.Pose.LocalTransforms[idx], ref->GetNodeLocalTransforms()[idx], 1e-5f), "identity preserves ref TRS");

        // Non-identity rotation delta preserves T and S
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(45.0f, glm::vec3(0,0,1)));
        auto rr = ApplySemanticPoseToRig(prof, *ref, m, pose);
        glm::vec3 tRef,sRef; glm::quat rRef;
        glm::vec3 tRes,sRes; glm::quat rRes;
        ReferencePose::DecomposeLocalTransformTRS(ref->GetNodeLocalTransforms()[idx], tRef, rRef, sRef);
        ReferencePose::DecomposeLocalTransformTRS(rr.Pose.LocalTransforms[idx], tRes, rRes, sRes);
        c.Check(NearVec(tRef, tRes, 1e-4f), "translation preserved");
        c.Check(NearVec(sRef, sRes, 1e-4f), "scale preserved");
        // rotation changed
        float ang = SemanticPoseQuatAngleDegrees(rRef, rRes);
        c.Check(ang > 1.0f, "rotation changed");
        // other roles/nodes unaffected (only root and elbow exist; root not mapped)
        auto iRoot = *rr.Pose.FindNodeIndexByName("Root");
        c.Check(NearMat(rr.Pose.LocalTransforms[iRoot], ref->GetNodeLocalTransforms()[iRoot], 1e-5f), "unmapped root unchanged");
    }

    c.Section("H - Independent chains (arm + leg)");
    {
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(25.0f, glm::vec3(0,0,1)));
        pose.SetRotation(RK("Knee", Laterality::Left), QDeg(-30.0f, glm::vec3(1,0,0)));
        auto res = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(res.Ok, "ok");
        auto iElbowR = *FindNode(res.Pose, "Elbow_R");
        auto iWristR = *FindNode(res.Pose, "Wrist_R");
        auto iKneeL = *FindNode(res.Pose, "Knee_L");
        auto iHipL = *FindNode(res.Pose, "Hip_L");
        auto iShoulderL = *FindNode(res.Pose, "Shoulder_L");
        auto iHipR = *FindNode(res.Pose, "Hip_R");
        auto iKneeR = *FindNode(res.Pose, "Knee_R");

        c.Check(!NearMat(res.Pose.LocalTransforms[iElbowR], refPose.GetNodeLocalTransforms()[iElbowR], 1e-4f), "elbow R changed");
        c.Check(NearMat(res.Pose.LocalTransforms[iWristR], refPose.GetNodeLocalTransforms()[iWristR], 1e-5f), "wrist R local unchanged");
        c.Check(!NearMat(res.Pose.LocalTransforms[iKneeL], refPose.GetNodeLocalTransforms()[iKneeL], 1e-4f), "knee L changed");
        c.Check(NearMat(res.Pose.LocalTransforms[iHipL], refPose.GetNodeLocalTransforms()[iHipL], 1e-5f), "hip L local unchanged");
        // independent chains unaffected
        c.Check(NearMat(res.Pose.LocalTransforms[iShoulderL], refPose.GetNodeLocalTransforms()[iShoulderL], 1e-5f), "left shoulder unchanged");
        c.Check(NearMat(res.Pose.LocalTransforms[iHipR], refPose.GetNodeLocalTransforms()[iHipR], 1e-5f), "hip R unchanged");
        c.Check(NearMat(res.Pose.LocalTransforms[iKneeR], refPose.GetNodeLocalTransforms()[iKneeR], 1e-5f), "knee R unchanged");
        // globals inherit within chains
        auto refPoseBuilt = *DeformableRigPose::BuildFromReferencePose(model, refPose);
        c.Check(!NearMat(res.Pose.GetGlobalTransformOrIdentity(iWristR), refPoseBuilt.GetGlobalTransformOrIdentity(iWristR), 1e-4f), "wristR global inherits elbowR");
        c.Check(NearMat(res.Pose.LocalTransforms[*FindNode(res.Pose,"Knee_R")], refPose.GetNodeLocalTransforms()[*FindNode(res.Pose,"Knee_R")], 1e-5f), "knee R local same");
    }

    c.Section("I - Determinism");
    {
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(45.0f, glm::vec3(0,0,1)));
        pose.SetRotation(RK("Shoulder", Laterality::Right), QDeg(10.0f, glm::vec3(1,0,0)));
        auto r1 = ApplySemanticPoseToRig(profile, refPose, model, pose);
        auto r2 = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(r1.Ok && r2.Ok, "ok");
        bool same = true;
        for (size_t i=0;i<r1.Pose.GetNodeCount();++i) if (!NearMat(r1.Pose.LocalTransforms[i], r2.Pose.LocalTransforms[i], 1e-6f)) { same=false; break; }
        c.Check(same, "deterministic");
    }

    c.Section("165-A - Neutral pose: globals match reference (all nodes, incl non-bone)");
    {
        // All nodes (including those not mapped as semantic roles) must be present and globals equal.
        SemanticPose pose; // no deltas
        auto res = ApplySemanticPoseToRig(profile, refPose, model, pose);
        c.Check(res.Ok && res.Pose.Valid, "ok");
        auto refBuilt = *DeformableRigPose::BuildFromReferencePose(model, refPose);
        bool allGlobalsMatch = true;
        for (std::size_t i = 0; i < res.Pose.GetNodeCount(); ++i)
        {
            glm::mat4 gRes = res.Pose.GetGlobalTransformOrIdentity(i);
            glm::mat4 gRef = refBuilt.GetGlobalTransformOrIdentity(i);
            if (!NearMat(gRes, gRef, 1e-5f)) { allGlobalsMatch = false; break; }
        }
        c.Check(allGlobalsMatch, "all global matrices match reference <= 1e-5");
        c.Check(res.Pose.GetNodeCount() == refPose.GetNodeCount(), "all nodes preserved");
    }

    c.Section("165-B - Intermediate node with fixed rotation (not semantic role) preserved and propagated once");
    {
        // Root -> Shoulder_R -> TwistIntermediate (fixed local rot+translation+scale, NO semantic role) -> Elbow_R -> Wrist_R
        auto N = [](const std::string& name, const glm::vec3& t, const glm::quat& r, const glm::vec3& s) {
            ModelNode n; n.Name = name; n.LocalTransform = TRS(t,r,s); return n;
        };
        ModelNode rootN = N("Root", glm::vec3(0,0,0), QId(), glm::vec3(1,1,1));
        ModelNode shoulderN = N("Shoulder_R", glm::vec3(-0.2f,1.4f,0.0f), QId(), glm::vec3(1,1,1));
        ModelNode midN = N("TwistIntermediate", glm::vec3(-0.15f,0.0f,0.01f), QDeg(25.0f, glm::vec3(0,1,0)), glm::vec3(1.0f,1.0f,1.0f));
        ModelNode elbowN = N("Elbow_R", glm::vec3(-0.3f,0.0f,0.0f), QId(), glm::vec3(1,1,1));
        ModelNode wristN = N("Wrist_R", glm::vec3(-0.25f,0.0f,0.0f), QId(), glm::vec3(1,1,1));
        ModelNode shoulderL = N("Shoulder_L", glm::vec3(0.2f,1.4f,0.0f), QId(), glm::vec3(1,1,1)); // independent chain
        elbowN.Children.push_back(wristN);
        midN.Children.push_back(elbowN);
        shoulderN.Children.push_back(midN);
        rootN.Children.push_back(shoulderN);
        rootN.Children.push_back(shoulderL);

        Model m; m.Name = "Inter"; m.RootNode = rootN;
        std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){ m.NodeTable.push_back(std::make_shared<ModelNode>(node)); for (const auto& ch : node.Children) flatten(ch); };
        flatten(m.RootNode);

        auto ref = ReferencePose::CaptureBindPose(m);
        c.Check(ref.has_value(), "ref captured");

        // Profile maps Shoulder/Elbow/Wrist but NOT TwistIntermediate.
        SkeletonProfile prof("p");
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R"}, "Shoulder_R"));
        prof.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R"}, "Shoulder_R"));
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","TwistIntermediate","Elbow_R"}, "Elbow_R"));
        prof.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","TwistIntermediate","Elbow_R"}, "Elbow_R"));
        prof.AddBoneRef(BoneRef({"Root","Shoulder_R","TwistIntermediate","Elbow_R","Wrist_R"}, "Wrist_R"));
        prof.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","TwistIntermediate","Elbow_R","Wrist_R"}, "Wrist_R"));

        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(45.0f, glm::vec3(0,0,1)));

        auto base = ApplySemanticPoseToRig(prof, *ref, m, SemanticPose{}); // neutral
        auto res = ApplySemanticPoseToRig(prof, *ref, m, pose);
        c.Check(res.Ok && res.Pose.Valid, "ok");

        auto iShoulder = *res.Pose.FindNodeIndexByName("Shoulder_R");
        auto iMid = *res.Pose.FindNodeIndexByName("TwistIntermediate");
        auto iElbow = *res.Pose.FindNodeIndexByName("Elbow_R");
        auto iWrist = *res.Pose.FindNodeIndexByName("Wrist_R");
        auto iShoulderL = *res.Pose.FindNodeIndexByName("Shoulder_L");

        // Intermediate node local unchanged (fixed rotation preserved)
        c.Check(NearMat(res.Pose.LocalTransforms[iMid], ref->GetNodeLocalTransforms()[iMid], 1e-5f), "intermediate local unchanged");
        // Shoulder local unchanged
        c.Check(NearMat(res.Pose.LocalTransforms[iShoulder], ref->GetNodeLocalTransforms()[iShoulder], 1e-5f), "shoulder local unchanged");
        // Elbow local changed
        c.Check(!NearMat(res.Pose.LocalTransforms[iElbow], ref->GetNodeLocalTransforms()[iElbow], 1e-4f), "elbow local changed");
        // Wrist local unchanged
        c.Check(NearMat(res.Pose.LocalTransforms[iWrist], ref->GetNodeLocalTransforms()[iWrist], 1e-5f), "wrist local unchanged");

        // Intermediate global unchanged (no delta above it)
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iMid), base.Pose.GetGlobalTransformOrIdentity(iMid), 1e-5f), "intermediate global unchanged");

        // Elbow global changed and equals parentGlobal(mid) * elbowLocalResult (single composition)
        glm::mat4 midGlobal = res.Pose.GetGlobalTransformOrIdentity(iMid);
        glm::mat4 expectedElbowGlobal = midGlobal * res.Pose.LocalTransforms[iElbow];
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iElbow), expectedElbowGlobal, 1e-5f), "elbow global = midGlobal * elbowLocal (no double apply)");

        // Wrist global inherits elbow change and includes intermediate fixed rotation contribution
        glm::mat4 expectedWristGlobal = expectedElbowGlobal * res.Pose.LocalTransforms[iWrist];
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iWrist), expectedWristGlobal, 1e-5f), "wrist global inherits through intermediate");
        c.Check(!NearMat(res.Pose.GetGlobalTransformOrIdentity(iWrist), base.Pose.GetGlobalTransformOrIdentity(iWrist), 1e-4f), "wrist global changed");

        // Independent chain untouched
        c.Check(NearMat(res.Pose.LocalTransforms[iShoulderL], ref->GetNodeLocalTransforms()[iShoulderL], 1e-5f), "left shoulder unchanged");
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iShoulderL), base.Pose.GetGlobalTransformOrIdentity(iShoulderL), 1e-5f), "left shoulder global unchanged");
    }

    c.Section("165-C - Non-bone/non-role nodes preserved in pose and composition");
    {
        // Model with extra non-bone nodes (not in profile at all)
        auto N = [](const std::string& name, const glm::vec3& t, const glm::quat& r, const glm::vec3& s) {
            ModelNode n; n.Name = name; n.LocalTransform = TRS(t,r,s); return n;
        };
        ModelNode rootN = N("Root", glm::vec3(0,0,0), QId(), glm::vec3(1,1,1));
        ModelNode helper = N("HelperNode", glm::vec3(1,2,3), QDeg(10,glm::vec3(1,0,0)), glm::vec3(1,2,1));
        ModelNode elbow = N("Elbow_R", glm::vec3(-0.3f,0,0), QId(), glm::vec3(1,1,1));
        rootN.Children.push_back(helper);
        rootN.Children.push_back(elbow);
        Model m; m.Name="NB"; m.RootNode=rootN;
        std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){ m.NodeTable.push_back(std::make_shared<ModelNode>(node)); for (const auto& ch : node.Children) flatten(ch); };
        flatten(m.RootNode);
        auto ref = ReferencePose::CaptureBindPose(m);
        c.Check(ref.has_value(), "ref");

        SkeletonProfile prof("p");
        prof.AddBoneRef(BoneRef({"Root","Elbow_R"}, "Elbow_R"));
        prof.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Elbow_R"}, "Elbow_R"));

        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(30.0f, glm::vec3(0,0,1)));
        auto res = ApplySemanticPoseToRig(prof, *ref, m, pose);
        c.Check(res.Ok, "ok");

        // HelperNode is present (not removed)
        auto iHelper = res.Pose.FindNodeIndexByName("HelperNode");
        c.Check(iHelper.has_value(), "helper node present");
        if (iHelper.has_value())
        {
            // local not replaced by identity
            c.Check(NearMat(res.Pose.LocalTransforms[*iHelper], ref->GetNodeLocalTransforms()[*iHelper], 1e-5f), "helper local preserved");
            c.Check(!NearMat(res.Pose.LocalTransforms[*iHelper], glm::mat4(1.0f), 1e-3f), "helper not identity");
            // global also preserved
            auto refBuilt = *DeformableRigPose::BuildFromReferencePose(m, *ref);
            c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(*iHelper), refBuilt.GetGlobalTransformOrIdentity(*iHelper), 1e-5f), "helper global preserved");
        }
        c.Check(res.Pose.GetNodeCount() == m.NodeTable.size(), "all node table nodes present");
    }

    c.Section("165-D - TRS combinations and no-duplication in deep chain");
    {
        // Deep chain with translation+rotation+scale on each node; rotate middle semantic node.
        auto N = [](const std::string& name, const glm::vec3& t, const glm::quat& r, const glm::vec3& s) {
            ModelNode n; n.Name = name; n.LocalTransform = TRS(t,r,s); return n;
        };
        ModelNode rootN = N("Root", glm::vec3(0,0,0), QId(), glm::vec3(1,1,1));
        ModelNode a = N("A", glm::vec3(1,0,0), QDeg(10,glm::vec3(0,1,0)), glm::vec3(1,1,1));
        ModelNode b = N("B_mid", glm::vec3(0,2,0), QDeg(20,glm::vec3(1,0,0)), glm::vec3(1.0f,0.5f,1.0f)); // intermediate (has scale)
        ModelNode cNode = N("C_elbow", glm::vec3(0,0,1), QDeg(-15,glm::vec3(0,0,1)), glm::vec3(1,1,1));
        ModelNode d = N("D_wrist", glm::vec3(0.5f,0,0), QDeg(5,glm::vec3(0,1,0)), glm::vec3(1,1,1));
        cNode.Children.push_back(d);
        b.Children.push_back(cNode);
        a.Children.push_back(b);
        rootN.Children.push_back(a);
        Model m; m.Name="TRS"; m.RootNode=rootN;
        std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){ m.NodeTable.push_back(std::make_shared<ModelNode>(node)); for (const auto& ch : node.Children) flatten(ch); };
        flatten(m.RootNode);
        auto ref = ReferencePose::CaptureBindPose(m);
        c.Check(ref.has_value(), "ref");

        SkeletonProfile prof("p");
        prof.AddBoneRef(BoneRef({"Root","A","B_mid","C_elbow"}, "C_elbow"));
        prof.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","A","B_mid","C_elbow"}, "C_elbow"));

        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(33.0f, glm::vec3(0,1,0)));
        auto res = ApplySemanticPoseToRig(prof, *ref, m, pose);
        c.Check(res.Ok, "ok");

        auto iA=*res.Pose.FindNodeIndexByName("A");
        auto iB=*res.Pose.FindNodeIndexByName("B_mid");
        auto iC=*res.Pose.FindNodeIndexByName("C_elbow");
        auto iD=*res.Pose.FindNodeIndexByName("D_wrist");

        // B_mid (intermediate with scale) preserved
        c.Check(NearMat(res.Pose.LocalTransforms[iB], ref->GetNodeLocalTransforms()[iB], 1e-5f), "B_mid local preserved (scale+rot)");
        // C changed, D local preserved
        c.Check(!NearMat(res.Pose.LocalTransforms[iC], ref->GetNodeLocalTransforms()[iC], 1e-4f), "C local changed");
        c.Check(NearMat(res.Pose.LocalTransforms[iD], ref->GetNodeLocalTransforms()[iD], 1e-5f), "D local preserved");

        // Manual composition check (no duplication)
        glm::mat4 gRoot = res.Pose.LocalTransforms[*res.Pose.FindNodeIndexByName("Root")];
        glm::mat4 gA = gRoot * res.Pose.LocalTransforms[iA];
        glm::mat4 gB = gA * res.Pose.LocalTransforms[iB];
        glm::mat4 gC = gB * res.Pose.LocalTransforms[iC];
        glm::mat4 gD = gC * res.Pose.LocalTransforms[iD];
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iA), gA, 1e-5f), "global A matches manual");
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iB), gB, 1e-5f), "global B matches manual (mid)");
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iC), gC, 1e-5f), "global C matches manual");
        c.Check(NearMat(res.Pose.GetGlobalTransformOrIdentity(iD), gD, 1e-5f), "global D matches manual (leaf)");
    }

    c.Section("165-E - No mutation of reference/model");
    {
        Model model2 = MakeModel();
        auto ref2 = ReferencePose::CaptureBindPose(model2);
        auto refLocalsBefore = ref2->GetNodeLocalTransforms();
        auto rootName = model2.RootNode.Name;
        auto nodeCount = model2.NodeTable.size();
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(40.0f, glm::vec3(0,0,1)));
        auto res = ApplySemanticPoseToRig(MakeProfile(), *ref2, model2, pose);
        c.Check(res.Ok, "ok");
        bool same = true;
        for (size_t i=0;i<refLocalsBefore.size();++i) if (!NearMat(ref2->GetNodeLocalTransforms()[i], refLocalsBefore[i], 1e-6f)) { same=false; break; }
        c.Check(same, "reference not mutated");
        c.Check(model2.RootNode.Name == rootName && model2.NodeTable.size() == nodeCount, "model not mutated");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
