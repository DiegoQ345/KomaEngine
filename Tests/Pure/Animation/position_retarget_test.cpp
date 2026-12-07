#include "Pure/TestSupport.hpp"

#include "Animation/PositionBasedRetargeter.hpp"
#include "Animation/SemanticPose.hpp"
#include "MotionIO/BvhParser.hpp"
#include "MotionIO/BvhImport.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;
using namespace KomaEngine::MotionIO;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx=std::nullopt){
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}
static float QAngDeg(const glm::quat& a, const glm::quat& b){
    glm::quat na=glm::normalize(a), nb=glm::normalize(b);
    float d=std::abs(glm::dot(na,nb)); d=std::clamp(d,0.0f,1.0f);
    return glm::degrees(2.0f*std::acos(d));
}
static glm::quat AA(float deg, glm::vec3 axis){ return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::quat QId(){ return glm::quat(1,0,0,0); }

static bool IsFinite(const glm::vec3& v){ return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }

// Independent BVH FK (test-only, not the solver). Computes global positions for joints.
struct FKJoint { std::string name; glm::vec3 globalPos; glm::quat globalRot; glm::quat localRot; glm::vec3 localOffset; int parent=-1; };

static std::vector<FKJoint> ComputeBvhFK(const BvhClip& clip, uint32_t frameIndex)
{
    std::vector<FKJoint> out(clip.Nodes.size());
    // build local rotations from channels
    for (size_t i=0;i<clip.Nodes.size();++i) {
        const auto& n = clip.Nodes[i];
        out[i].name = n.Name;
        out[i].parent = n.ParentIndex;
        out[i].localOffset = glm::vec3(n.OffsetX, n.OffsetY, n.OffsetZ);
        out[i].localRot = QId();
        // find rotation channels
        std::vector<BvhChannelType> rotCh;
        std::vector<float> rotVals;
        if (n.ChannelOffset >= 0 && frameIndex < clip.FrameCount) {
            const float* frameBase = clip.FrameData.data() + static_cast<size_t>(frameIndex) * clip.ChannelCount;
            for (size_t ci=0; ci<n.Channels.size(); ++ci) {
                if (IsRotationChannel(n.Channels[ci])) { rotCh.push_back(n.Channels[ci]); rotVals.push_back(frameBase[n.ChannelOffset + (int)ci]); }
                if (IsPositionChannel(n.Channels[ci])) {
                    // root position offset applies to translation; we include in local offset for root
                    // but easier: handle root position separately
                }
            }
        }
        if (!rotCh.empty()) {
            // use BvhEulerToQuat (independent of solver; this is BVH parsing/util, not position-based reconstructor)
            out[i].localRot = BvhEulerToQuat(rotCh, rotVals.data(), rotVals.size());
        }
    }
    // root position
    if (clip.RootIndex >= 0) {
        const auto& n = clip.Nodes[clip.RootIndex];
        glm::vec3 rootPos(0.0f);
        if (n.ChannelOffset >= 0 && frameIndex < clip.FrameCount) {
            const float* frameBase = clip.FrameData.data() + static_cast<size_t>(frameIndex) * clip.ChannelCount;
            for (size_t ci=0; ci<n.Channels.size(); ++ci) {
                float v = frameBase[n.ChannelOffset + (int)ci];
                if (n.Channels[ci]==BvhChannelType::Xposition) rootPos.x=v;
                if (n.Channels[ci]==BvhChannelType::Yposition) rootPos.y=v;
                if (n.Channels[ci]==BvhChannelType::Zposition) rootPos.z=v;
            }
        }
        // Bake root position: use rootPos as the translation (OFFSET is the rest offset; channels give position)
        // For this fixture OFFSET==initial position; to avoid double-count, set offset to rootPos.
        out[clip.RootIndex].localOffset = rootPos;
    }
    // compute globals in order (BVH nodes are in hierarchy order)
    for (size_t i=0;i<out.size();++i) {
        glm::mat4 local = glm::translate(glm::mat4(1.0f), out[i].localOffset) * glm::mat4_cast(out[i].localRot);
        if (out[i].parent < 0) {
            out[i].globalRot = out[i].localRot;
            out[i].globalPos = glm::vec3(local[3]);
        } else {
            const auto& p = out[out[i].parent];
            glm::mat4 parentG = glm::translate(glm::mat4(1.0f), p.globalPos) * glm::mat4_cast(p.globalRot);
            // but easier accumulate full matrix
            // recompute properly:
            (void)parentG;
        }
    }
    // Proper FK with matrices
    std::vector<glm::mat4> globalM(out.size(), glm::mat4(1.0f));
    for (size_t i=0;i<out.size();++i) {
        glm::mat4 local = glm::translate(glm::mat4(1.0f), out[i].localOffset) * glm::mat4_cast(out[i].localRot);
        if (out[i].parent < 0) globalM[i] = local;
        else globalM[i] = globalM[out[i].parent] * local;
        out[i].globalPos = glm::vec3(globalM[i][3]);
        out[i].globalRot = glm::normalize(glm::quat_cast(globalM[i]));
    }
    return out;
}

static const BvhNode* FindNode(const BvhClip& c, const std::string& name){
    for (auto& n: c.Nodes) if (n.Name==name) return &n; return nullptr;
}
static glm::vec3 PosOf(const std::vector<FKJoint>& fk, const std::string& name){
    for (auto& j: fk) if (j.name==name) return j.globalPos; return glm::vec3(0);
}
static glm::quat GlobalRotOf(const std::vector<FKJoint>& fk, const std::string& name){
    for (auto& j: fk) if (j.name==name) return j.globalRot; return QId();
}
static glm::quat LocalRotOf(const std::vector<FKJoint>& fk, const std::string& name){
    for (auto& j: fk) if (j.name==name) return j.localRot; return QId();
}
static int IndexOfNode(const BvhClip& c, const std::string& name){ for (size_t i=0;i<c.Nodes.size();++i) if(c.Nodes[i].Name==name) return (int)i; return -1; }

// BVH with arms and legs (elbows + knees). Known rotations.
static const char* kLimbBvh = R"(HIERARCHY
ROOT Hips
{
    OFFSET 0 1 0
    CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation
    JOINT Spine
    {
        OFFSET 0 0.2 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        End Site { OFFSET 0 0.2 0 }
    }
    JOINT LeftUpArm
    {
        OFFSET 0.2 0.2 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT LeftForeArm
        {
            OFFSET 0 -0.3 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            JOINT LeftHand
            {
                OFFSET 0 -0.25 0
                CHANNELS 3 Xrotation Yrotation Zrotation
                End Site { OFFSET 0 -0.1 0 }
            }
        }
    }
    JOINT RightUpArm
    {
        OFFSET -0.2 0.2 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT RightForeArm
        {
            OFFSET 0 -0.3 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            JOINT RightHand
            {
                OFFSET 0 -0.25 0
                CHANNELS 3 Xrotation Yrotation Zrotation
                End Site { OFFSET 0 -0.1 0 }
            }
        }
    }
    JOINT LeftUpLeg
    {
        OFFSET 0.1 -0.1 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT LeftLeg
        {
            OFFSET 0 -0.4 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            JOINT LeftFoot
            {
                OFFSET 0 -0.4 0
                CHANNELS 3 Xrotation Yrotation Zrotation
                End Site { OFFSET 0 -0.1 0 }
            }
        }
    }
    JOINT RightUpLeg
    {
        OFFSET -0.1 -0.1 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT RightLeg
        {
            OFFSET 0 -0.4 0
            CHANNELS 3 Xrotation Yrotation Zrotation
            JOINT RightFoot
            {
                OFFSET 0 -0.4 0
                CHANNELS 3 Xrotation Yrotation Zrotation
                End Site { OFFSET 0 -0.1 0 }
            }
        }
    }
}
MOTION
Frames: 1
Frame Time: 0.0333333
0 1 0 0 0 0  0 0 0  20 0 0  -45 0 0  0 0 0  15 0 0  -30 0 0  0 0 0  -10 0 0  35 0 0  0 0 0  -5 0 0  50 0 0  0 0 0
)";

// Frame 0 description (degrees, XYZ channels as declared):
// Hips pos(0,1,0) rot ZXY(0,0,0)
// Spine (0,0,0)
// LeftUpArm (20,0,0)  (arm forward/down)
// LeftForeArm (-45,0,0) (elbow flexion)
// LeftHand (0,0,0)
// RightUpArm (15,0,0)
// RightForeArm (-30,0,0)
// RightHand (0,0,0)
// LeftUpLeg (-10,0,0)
// LeftLeg (35,0,0) (knee flexion)
// LeftFoot (0,0,0)
// RightUpLeg (-5,0,0)
// RightLeg (50,0,0)
// RightFoot (0,0,0)

int main()
{
    PureTest::Checks c;

    c.Section("A. Basic alignment");
    {
        // Reference: bone points along +Y. Observed: points along +X.
        PositionRetargetRoleInput in;
        in.Role = RK("Elbow", Laterality::Left);
        in.ObservedPosition = glm::vec3(0,0,0); in.HasObservedPosition=true;
        in.ObservedChildPosition = glm::vec3(1,0,0); in.HasObservedChildPosition=true;
        in.ReferencePosition = glm::vec3(0,0,0); in.HasReferencePosition=true;
        in.ReferenceChildPosition = glm::vec3(0,1,0); in.HasReferenceChildPosition=true;
        in.TargetReferenceLocalRotation = QId(); in.HasTargetReferenceLocalRotation=true;
        in.TargetReferenceGlobalRotation = QId(); in.HasTargetReferenceGlobalRotation=true;
        in.ParentPoseGlobalRotation = QId(); in.HasParentPoseGlobalRotation=true;
        auto r = SolvePositionBasedRole(in);
        c.Check(r.HasLocalDelta, "alignment produced delta");
        c.Check(r.Diagnostic.Status == PositionRetargetStatus::Ok, "status ok");
        // Check resulting global pose maps ref dir to obs dir
        glm::vec3 dRef = glm::normalize(in.ReferenceChildPosition - in.ReferencePosition);
        glm::vec3 dObs = glm::normalize(in.ObservedChildPosition - in.ObservedPosition);
        glm::vec3 got = glm::normalize(r.GlobalPoseRotation * dRef); // since ref global is identity
        float ang = glm::degrees(std::acos(std::clamp(glm::dot(got,dObs), -1.0f, 1.0f)));
        c.Check(ang < 0.5f, "direction aligned");
        c.Check(r.Twist == PositionRetargetTwistMode::PreservedFromReference, "no plane -> twist preserved");
    }

    c.Section("B. Composed rotation / non-axis-aligned");
    {
        PositionRetargetRoleInput in;
        in.Role = RK("Elbow", Laterality::Left);
        in.ReferencePosition = glm::vec3(0,0,0); in.HasReferencePosition=true;
        in.ReferenceChildPosition = glm::vec3(0,0,1); in.HasReferenceChildPosition=true; // ref along +Z
        // observed along a diagonal direction
        glm::vec3 obsDir = glm::normalize(glm::vec3(1,1,1));
        in.ObservedPosition = glm::vec3(1,2,3); in.HasObservedPosition=true;
        in.ObservedChildPosition = in.ObservedPosition + obsDir * 0.5f; in.HasObservedChildPosition=true;
        in.TargetReferenceLocalRotation = QId(); in.HasTargetReferenceLocalRotation=true;
        in.TargetReferenceGlobalRotation = QId(); in.HasTargetReferenceGlobalRotation=true;
        in.ParentPoseGlobalRotation = QId(); in.HasParentPoseGlobalRotation=true;
        auto r = SolvePositionBasedRole(in);
        c.Check(r.HasLocalDelta, "composed ok");
        glm::vec3 dRef = glm::normalize(in.ReferenceChildPosition - in.ReferencePosition);
        glm::vec3 got = glm::normalize(r.GlobalPoseRotation * dRef);
        float ang = glm::degrees(std::acos(std::clamp(glm::dot(got,obsDir), -1.0f, 1.0f)));
        c.Check(ang < 0.5f, "composed direction aligned");
    }

    c.Section("C. Three-joint chain with plane (twist estimated)");
    {
        // Valid 3-point plane on both reference and observed: joint->child same direction, secondary differs.
        PositionRetargetRoleInput in;
        in.Role = RK("Elbow", Laterality::Left);
        in.ObservedPosition = glm::vec3(0,0,0); in.HasObservedPosition=true;
        in.ObservedChildPosition = glm::vec3(0,-1,0); in.HasObservedChildPosition=true;
        in.ObservedSecondaryPosition = glm::vec3(0,-1,1); in.HasObservedSecondaryPosition=true; // bent forward
        in.ReferencePosition = glm::vec3(0,0,0); in.HasReferencePosition=true;
        in.ReferenceChildPosition = glm::vec3(0,-1,0); in.HasReferenceChildPosition=true;
        in.ReferenceSecondaryPosition = glm::vec3(1,-1,0); in.HasReferenceSecondaryPosition=true; // bent sideways (non-colinear ref)
        in.TargetReferenceLocalRotation = QId(); in.HasTargetReferenceLocalRotation=true;
        in.TargetReferenceGlobalRotation = QId(); in.HasTargetReferenceGlobalRotation=true;
        auto r = SolvePositionBasedRole(in);
        c.Check(r.HasLocalDelta, "3-point solved");
        c.Check(r.Twist == PositionRetargetTwistMode::EstimatedFromBendPlane, "twist estimated from bend plane");
    }

    c.Section("F/G. Degenerate/invalid cases");
    {
        PositionRetargetRoleInput in;
        in.Role = RK("Knee", Laterality::Left);
        in.ObservedPosition = glm::vec3(0,0,0); in.HasObservedPosition=true;
        in.ObservedChildPosition = glm::vec3(0,0,0); in.HasObservedChildPosition=true; // degenerate
        in.ReferencePosition = glm::vec3(0,0,0); in.HasReferencePosition=true;
        in.ReferenceChildPosition = glm::vec3(0,-1,0); in.HasReferenceChildPosition=true;
        in.TargetReferenceLocalRotation = QId(); in.HasTargetReferenceLocalRotation=true;
        in.TargetReferenceGlobalRotation = QId(); in.HasTargetReferenceGlobalRotation=true;
        auto r = SolvePositionBasedRole(in);
        c.Check(!r.HasLocalDelta, "degenerate distance rejected");
        c.Check(r.Diagnostic.Status == PositionRetargetStatus::DegenerateDistance, "degenerate status");

        // opposite directions
        in.ObservedChildPosition = glm::vec3(0,1,0); // opposite of ref (0,-1,0)
        r = SolvePositionBasedRole(in);
        c.Check(r.HasLocalDelta, "opposite directions handled");
        glm::vec3 got = glm::normalize(r.GlobalPoseRotation * glm::vec3(0,-1,0));
        float ang = glm::degrees(std::acos(std::clamp(glm::dot(got, glm::normalize(glm::vec3(0,1,0))), -1.0f,1.0f)));
        c.Check(ang < 1.0f, "opposite aligned");

        // missing observed
        PositionRetargetRoleInput miss; miss.Role = RK("Knee", Laterality::Left);
        miss.HasObservedPosition=false; miss.HasObservedChildPosition=true;
        miss.ReferencePosition=glm::vec3(0); miss.HasReferencePosition=true;
        miss.ReferenceChildPosition=glm::vec3(0,-1,0); miss.HasReferenceChildPosition=true;
        miss.TargetReferenceLocalRotation=QId(); miss.HasTargetReferenceLocalRotation=true;
        miss.TargetReferenceGlobalRotation=QId(); miss.HasTargetReferenceGlobalRotation=true;
        auto r2 = SolvePositionBasedRole(miss);
        c.Check(!r2.HasLocalDelta, "missing observed no delta");
        c.Check(r2.Diagnostic.Status == PositionRetargetStatus::MissingObservedPosition, "missing status");

        // NaN
        PositionRetargetRoleInput nf = in;
        nf.ObservedChildPosition = glm::vec3(NAN,0,0);
        auto r3 = SolvePositionBasedRole(nf);
        c.Check(!r3.HasLocalDelta, "nan rejected");

        // low confidence
        PositionRetargetRoleInput lc = in;
        lc.ObservedChildPosition = glm::vec3(0,-1,0);
        lc.HasConfidence=true; lc.Confidence=0.1f; lc.MinConfidence=0.5f;
        auto r4 = SolvePositionBasedRole(lc);
        c.Check(!r4.HasLocalDelta, "low confidence rejected");
        c.Check(r4.Diagnostic.Status == PositionRetargetStatus::InsufficientConfidence, "confidence status");

        // colinear plane -> twist indeterminate
        PositionRetargetRoleInput col = in;
        col.ObservedChildPosition = glm::vec3(0,-1,0);
        col.ObservedSecondaryPosition = glm::vec3(0,-2,0); col.HasObservedSecondaryPosition=true; // colinear
        col.ReferenceSecondaryPosition = glm::vec3(0,-3,0); col.HasReferenceSecondaryPosition=true;
        auto r5 = SolvePositionBasedRole(col);
        c.Check(r5.HasLocalDelta, "colinear still gives direction solution");
        c.Check(r5.Twist == PositionRetargetTwistMode::IndeterminateDegenerate, "colinear twist indeterminate");
    }

    c.Section("H. BVH known fixture - reconstruct elbows and knees from positions (<5 deg)");
    {
        auto parsed = ParseBvhFromString(kLimbBvh, "limbs.bvh");
        c.Check(parsed.Ok(), "parse limb bvh");

        // Reference = rest pose (all zero rotations). Observed = frame 0.
        // Build rest clip by zeroing frame data.
        BvhClip rest = parsed.Value;
        for (auto& v : rest.FrameData) v = 0.0f;
        // keep root position (0,1,0) and frame count/time same; root pos channels are first 3
        // frame 0 in our data starts at 0 1 0 ... so set those
        if (rest.FrameCount >= 1 && rest.ChannelCount >= 6) {
            // Hips channels: Xpos Ypos Zpos Zrot Xrot Yrot
            rest.FrameData[0] = 0.0f; rest.FrameData[1] = 1.0f; rest.FrameData[2] = 0.0f;
        }

        auto fkRest = ComputeBvhFK(rest, 0);
        auto fkPose = ComputeBvhFK(parsed.Value, 0);
        c.Check(fkRest.size() == parsed.Value.Nodes.size(), "fk rest size");
        c.Check(fkPose.size() == parsed.Value.Nodes.size(), "fk pose size");

        struct Case { const char* role; Laterality lat; const char* joint; const char* child; const char* secondary; const char* parentJoint; };
        std::vector<Case> cases = {
            {"Elbow", Laterality::Left,  "LeftForeArm",  "LeftHand",  "LeftHand_EndSite", "LeftUpArm"},
            {"Elbow", Laterality::Right, "RightForeArm", "RightHand", "RightHand_EndSite","RightUpArm"},
            {"Knee",  Laterality::Left,  "LeftLeg",      "LeftFoot",  "LeftFoot_EndSite", "LeftUpLeg"},
            {"Knee",  Laterality::Right, "RightLeg",     "RightFoot", "RightFoot_EndSite","RightUpLeg"},
        };

        // We need end site positions too. End sites are nodes; FK includes them.
        // For secondary point use the end site global position.
        // Reference/target rotations are identity (rest).
        // Parent pose global rotation is the parent's global rotation in observed pose.

        for (const auto& cs : cases) {
            PositionRetargetRoleInput in;
            in.Role = RK(cs.role, cs.lat);
            in.ObservedPosition = PosOf(fkPose, cs.joint); in.HasObservedPosition = true;
            in.ObservedChildPosition = PosOf(fkPose, cs.child); in.HasObservedChildPosition = true;
            // secondary: use end site (child's child) for plane
            glm::vec3 secPos(0); bool hasSec=false;
            glm::vec3 secRef(0); bool hasSecRef=false;
            int childIdx = IndexOfNode(parsed.Value, cs.child);
            if (childIdx >= 0) {
                for (int ci : parsed.Value.Nodes[childIdx].ChildIndices) {
                    if (parsed.Value.Nodes[ci].IsEndSite) {
                        secPos = fkPose[(size_t)ci].globalPos; hasSec=true;
                        secRef = fkRest[(size_t)ci].globalPos; hasSecRef=true;
                        break;
                    }
                }
            }
            in.ObservedSecondaryPosition = secPos; in.HasObservedSecondaryPosition = hasSec;
            in.ReferenceSecondaryPosition = secRef; in.HasReferenceSecondaryPosition = hasSecRef;

            in.ReferencePosition = PosOf(fkRest, cs.joint); in.HasReferencePosition = true;
            in.ReferenceChildPosition = PosOf(fkRest, cs.child); in.HasReferenceChildPosition = true;

            in.TargetReferenceLocalRotation = QId(); in.HasTargetReferenceLocalRotation = true;
            in.TargetReferenceGlobalRotation = GlobalRotOf(fkRest, cs.joint); in.HasTargetReferenceGlobalRotation = true;
            in.ParentPoseGlobalRotation = GlobalRotOf(fkPose, cs.parentJoint); in.HasParentPoseGlobalRotation = true;

            auto r = SolvePositionBasedRole(in);
            c.Check(r.HasLocalDelta, std::string("reconstructed ")+cs.joint);

            // Expected delta: since target ref local is identity, expected delta = local rotation of joint in pose.
            // Known independently from BVH channels (frame 0). LocalRotOf gives the joint local rotation from FK (computed from BVH channels) - this is the ground truth input rotation.
            glm::quat expectedDelta = LocalRotOf(fkPose, cs.joint);
            float err = QAngDeg(r.LocalDelta, expectedDelta);
            std::cout << "  [ANGLE] " << cs.joint << " (" << cs.role << " " << (cs.lat==Laterality::Left?"L":"R") << ") err=" << err << " deg";
            std::cout << " twist=" << (r.Twist==PositionRetargetTwistMode::EstimatedFromBendPlane?"estimated-plane":(r.Twist==PositionRetargetTwistMode::IndeterminateDegenerate?"indeterminate-degenerate":"preserved-ref")) << "\n";
            c.Check(err < 5.0f, std::string("<5deg ")+cs.joint);

            // Twist ambiguity must be documented/diagnosed
            c.Check(r.Diagnostic.Twist == r.Twist, std::string("twist diagnosed ")+cs.joint);
            c.Check(!r.Diagnostic.Message.empty(), std::string("diagnostic message ")+cs.joint);
        }
    }

    c.Section("Twist ambiguity documentation/diagnostics");
    {
        // Degenerate plane case explicitly reports indeterminate
        PositionRetargetRoleInput in;
        in.Role = RK("Knee", Laterality::Left);
        in.ObservedPosition = glm::vec3(0,0,0); in.HasObservedPosition=true;
        in.ObservedChildPosition = glm::vec3(0,-1,0); in.HasObservedChildPosition=true;
        in.ObservedSecondaryPosition = glm::vec3(0,-2,0); in.HasObservedSecondaryPosition=true; // colinear
        in.ReferencePosition = glm::vec3(0,0,0); in.HasReferencePosition=true;
        in.ReferenceChildPosition = glm::vec3(0,-1,0); in.HasReferenceChildPosition=true;
        in.ReferenceSecondaryPosition = glm::vec3(0,-3,0); in.HasReferenceSecondaryPosition=true;
        in.TargetReferenceLocalRotation = QId(); in.HasTargetReferenceLocalRotation=true;
        in.TargetReferenceGlobalRotation = QId(); in.HasTargetReferenceGlobalRotation=true;
        auto r = SolvePositionBasedRole(in);
        c.Check(r.Twist == PositionRetargetTwistMode::IndeterminateDegenerate, "indeterminate twist reported");
        c.Check(r.Diagnostic.Twist == PositionRetargetTwistMode::IndeterminateDegenerate, "diagnostic carries twist");
        c.Check(r.Diagnostic.Message.find("twist") != std::string::npos, "message mentions twist");

        // No secondary -> preserved
        PositionRetargetRoleInput in2 = in;
        in2.HasObservedSecondaryPosition=false; in2.HasReferenceSecondaryPosition=false;
        auto r2 = SolvePositionBasedRole(in2);
        c.Check(r2.Twist == PositionRetargetTwistMode::PreservedFromReference, "no secondary -> preserved");
        c.Check(r2.Diagnostic.Message.find("twist") != std::string::npos, "message mentions twist preserved");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
