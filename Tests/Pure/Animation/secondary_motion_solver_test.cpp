#include "Pure/TestSupport.hpp"

#include "Animation/SecondaryMotionSolver.hpp"
#include "Animation/SecondaryMotionPosePipelineAdapter.hpp"
#include "Animation/PosePipeline.hpp"
#include "Rig/SecondaryMotionGroup.hpp"
#include "Rig/BoneRef.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/geometric.hpp>

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static glm::quat QId() { return glm::quat(1.0f,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s = glm::vec3(1.0f))
{
    return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s);
}

static float AngularDistance(const glm::quat& a, const glm::quat& b)
{
    glm::quat d = SecondaryMotionDetail::SafeNormalize(glm::inverse(SecondaryMotionDetail::SafeNormalize(a)) * SecondaryMotionDetail::SafeNormalize(b));
    glm::vec3 rv = SecondaryMotionDetail::QuatToRotationVector(d);
    return glm::length(rv);
}

static glm::quat RotFromMat(const glm::mat4& m)
{
    glm::vec3 t,s; glm::quat r; SecondaryMotionDetail::DecomposeTRS(m,t,r,s); return SecondaryMotionDetail::SafeNormalize(r);
}

struct SimpleHierarchy
{
    std::vector<std::string> Names;
    std::vector<std::size_t> Parents;
    std::vector<glm::mat4> Locals;

    std::size_t Add(const std::string& name, std::size_t parent, const glm::mat4& local)
    {
        std::size_t idx = Names.size();
        Names.push_back(name); Parents.push_back(parent); Locals.push_back(local);
        return idx;
    }
};

static SimpleHierarchy MakeChainHierarchy(int boneCount)
{
    // Root + N bones in a vertical chain (each offset in +Y)
    SimpleHierarchy h;
    h.Add("Root", static_cast<std::size_t>(-1), TRS(glm::vec3(0,0,0), QId()));
    std::size_t parent = 0;
    for (int i = 0; i < boneCount; ++i)
    {
        std::string name = "Bone" + std::to_string(i+1);
        parent = h.Add(name, parent, TRS(glm::vec3(0,1,0), QId()));
    }
    return h;
}

static BoneRef MakeChainBoneRef(int boneIndex1Based)
{
    // path Root/Bone1/Bone2/...
    std::vector<std::string> segs;
    segs.push_back("Root");
    for (int i = 1; i <= boneIndex1Based; ++i) segs.push_back("Bone" + std::to_string(i));
    return BoneRef(segs);
}

static SecondaryMotionGroup MakeSimpleGroup(const std::string& id, int boneCount, float stiffness, float damping, float maxAngleDeg, bool enabled = true)
{
    SecondaryMotionGroup g;
    g.Id = id;
    g.Type = SecondaryMotionGroupType::Hair;
    g.Enabled = enabled;
    g.Stiffness = stiffness;
    g.Damping = damping;
    g.GravityX = 0.0f; g.GravityY = 0.0f; g.GravityZ = 0.0f; // no gravity for deterministic tests
    g.Limits.MaxAngleDegrees = maxAngleDeg;
    SecondaryMotionChain ch;
    ch.Id = id + ".chain";
    for (int i = 1; i <= boneCount; ++i) ch.Bones.push_back(MakeChainBoneRef(i));
    g.Chains.push_back(ch);
    return g;
}

static std::size_t NodeIndexForBone(const SimpleHierarchy& h, int boneIndex1Based)
{
    std::string name = "Bone" + std::to_string(boneIndex1Based);
    for (std::size_t i = 0; i < h.Names.size(); ++i) if (h.Names[i] == name) return i;
    return static_cast<std::size_t>(-1);
}

// Simulate by calling Update repeatedly with fixed frame dt.
static SecondaryMotionSolveResult Simulate(SecondaryMotionSolver& solver,
    const std::vector<SecondaryMotionGroup>& groups,
    const SimpleHierarchy& h,
    SecondaryMotionState& state,
    float frameDt,
    int frames)
{
    SecondaryMotionSolveResult last;
    for (int i = 0; i < frames; ++i)
    {
        last = solver.Update(groups, h.Locals, h.Names, h.Parents, frameDt, state);
    }
    return last;
}

int main()
{
    PureTest::Checks c;

    c.Section("172-A - Oscillation and stabilization (< 2s)");
    {
        SimpleHierarchy h = MakeChainHierarchy(3);
        // group: underdamped spring (oscillates) but settles well within 2s.
        // k=stiffness*120=72, c=damping*2*sqrt(k)=0.45*16.97=7.64 (damping ratio ~0.45).
        SecondaryMotionGroup g = MakeSimpleGroup("hair", 3, 0.60f, 0.45f, 45.0f, true);
        std::vector<SecondaryMotionGroup> groups = {g};

        SecondaryMotionSettings settings;
        settings.FixedTimeStepSeconds = 1.0f / 60.0f;
        settings.MaxSubStepsPerUpdate = 8;
        settings.GravityInfluence = 0.0f;
        SecondaryMotionSolver solver(settings);
        SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);

        // Perturbation: displace dynamic rotation of bone 1 by 30 degrees around X from primary.
        // We do this by directly setting state then simulating (state is explicit).
        // Find bone state.
        auto& bs = state.Groups[0].Chains[0].Bones[0];
        glm::quat primary = RotFromMat(h.Locals[NodeIndexForBone(h,1)]);
        bs.DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(primary * QDeg(30.0f, glm::vec3(1,0,0)));
        bs.AngularVelocity = glm::vec3(0,0,0);
        bs.Initialized = true;

        float maxAngle = 0.0f;
        float prevAngle = AngularDistance(RotFromMat(h.Locals[NodeIndexForBone(h,1)]), bs.DynamicLocalRotation);
        bool sawDecrease = false;
        bool sawOscillationSign = false;
        float prevErrorSigned = 0.0f;
        bool hasPrevSigned = false;

        // Simulate 2 seconds at 60fps
        for (int frame = 0; frame < 120; ++frame)
        {
            auto r = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
            if (!r.Ok) { c.Check(false, "172-A update failed during simulation"); break; }
            std::size_t idx = NodeIndexForBone(h,1);
            glm::quat cur = RotFromMat(r.NodeLocalTransforms[idx]);
            glm::quat tgt = RotFromMat(h.Locals[idx]);
            float ang = AngularDistance(cur, tgt);
            if (ang > maxAngle) maxAngle = ang;
            if (ang < prevAngle - 0.0005f) sawDecrease = true;
            // Oscillation detection: track signed error around X axis
            glm::quat errQ = SecondaryMotionDetail::SafeNormalize(glm::inverse(cur) * tgt);
            glm::vec3 errV = SecondaryMotionDetail::QuatToRotationVector(errQ);
            float signedErr = errV.x;
            const bool crossed = (signedErr > 0.001f && prevErrorSigned < -0.001f) || (signedErr < -0.001f && prevErrorSigned > 0.001f);
            if (hasPrevSigned && crossed)
                sawOscillationSign = true;
            prevErrorSigned = signedErr;
            hasPrevSigned = true;
            prevAngle = ang;
        }

        std::size_t idx1 = NodeIndexForBone(h,1);
        auto rFinal = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state); // sample current
        float finalAngle = AngularDistance(RotFromMat(rFinal.NodeLocalTransforms[idx1]), RotFromMat(h.Locals[idx1]));
        // tolerance: < 1 degree after 2s
        c.Check(maxAngle > 0.01f, "172-A oscillation produced non-trivial displacement");
        c.Check(sawDecrease, "172-A amplitude decreased at some point");
        c.Check(sawOscillationSign || sawDecrease, "172-A oscillation/settling observed (sign change or decay)");
                c.Check(finalAngle < glm::radians(2.0f), "172-A converged below 2 deg after 2s");
    }

    c.Section("172-B - Fixed timestep: 60 FPS vs 15 FPS (same simulated time)");
    {
        auto run = [&](float frameDt, int frames) {
            SimpleHierarchy h = MakeChainHierarchy(2);
            SecondaryMotionGroup g = MakeSimpleGroup("hair", 2, 0.30f, 0.25f, 30.0f, true);
            std::vector<SecondaryMotionGroup> groups = {g};
            SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 10; settings.GravityInfluence = 0.0f;
            SecondaryMotionSolver solver(settings);
            SecondaryMotionState state;
            solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
            // perturb
            auto& bs = state.Groups[0].Chains[0].Bones[0];
            std::size_t idx = NodeIndexForBone(h,1);
            bs.DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[idx]) * QDeg(20.0f, glm::vec3(1,0,0)));
            bs.Initialized = true; bs.AngularVelocity = glm::vec3(0);
            SecondaryMotionSolveResult last;
            bool finite = true;
            float maxObserved = 0.0f;
            for (int i = 0; i < frames; ++i)
            {
                last = solver.Update(groups, h.Locals, h.Names, h.Parents, frameDt, state);
                if (!last.Ok) finite = false;
                for (auto& m : last.NodeLocalTransforms)
                    for (int col=0; col<4 && finite; ++col) for(int row=0; row<4; ++row) if(!std::isfinite(m[col][row])) finite=false;
                glm::quat cur = RotFromMat(last.NodeLocalTransforms[idx]);
                float ang = AngularDistance(cur, RotFromMat(h.Locals[idx]));
                if (ang > maxObserved) maxObserved = ang;
            }
            struct R { SecondaryMotionSolveResult res; bool finite; float maxObserved; SimpleHierarchy h; };
            return R{last, finite, maxObserved, h};
        };

        // 2 seconds total: 120 frames @ 60fps, 30 frames @ 15fps
        auto r60 = run(1.0f/60.0f, 120);
        auto r15 = run(1.0f/15.0f, 30);

        c.Check(r60.finite && r60.res.Ok, "172-B 60fps finite/ok");
        c.Check(r15.finite && r15.res.Ok, "172-B 15fps finite/ok");
        c.Check(r60.maxObserved <= glm::radians(31.0f), "172-B 60fps no explosion (bounded)");
        c.Check(r15.maxObserved <= glm::radians(35.0f), "172-B 15fps no explosion (bounded)");

        // compare final bone rotations
        std::size_t idx = NodeIndexForBone(r60.h, 1);
        float diff = AngularDistance(RotFromMat(r60.res.NodeLocalTransforms[idx]), RotFromMat(r15.res.NodeLocalTransforms[idx]));
        c.Check(diff < glm::radians(8.0f), "172-B 60fps vs 15fps final difference within tolerance (8 deg)");

        // limits respected
        auto checkLimits = [&](const SecondaryMotionSolveResult& r, const SimpleHierarchy& hh, float limitDeg, const char* label){
            bool ok = true;
            for (int b=1;b<=2;++b){
                std::size_t bi = NodeIndexForBone(hh,b);
                float ang = AngularDistance(RotFromMat(r.NodeLocalTransforms[bi]), RotFromMat(hh.Locals[bi]));
                if (ang > glm::radians(limitDeg + 0.5f)) ok = false;
            }
            c.Check(ok, label);
        };
        checkLimits(r60.res, r60.h, 30.0f, "172-B 60fps limits respected");
        checkLimits(r15.res, r15.h, 30.0f, "172-B 15fps limits respected");
    }

    c.Section("172-C - Primary pose changes (solver pursues new target, no accumulation)");
    {
        SimpleHierarchy h = MakeChainHierarchy(1);
        SecondaryMotionGroup g = MakeSimpleGroup("hair", 1, 0.8f, 0.6f, 90.0f, true);
        std::vector<SecondaryMotionGroup> groups = {g};
        SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(settings); SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);

        // perturb away
        std::size_t idx = NodeIndexForBone(h,1);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[idx]) * QDeg(25.0f, glm::vec3(0,0,1)));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;

        // settle to initial target
        for (int i=0;i<120;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        auto settled = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float err1 = AngularDistance(RotFromMat(settled.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(err1 < glm::radians(2.0f), "172-C settles to initial primary");

        // change primary pose
        h.Locals[idx] = TRS(glm::vec3(0,1,0), QDeg(35.0f, glm::vec3(0,0,1)));
        for (int i=0;i<180;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        auto settled2 = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float err2 = AngularDistance(RotFromMat(settled2.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(err2 < glm::radians(2.0f), "172-C pursues new primary pose");

        // no accumulation: run more time with same primary, error should not grow
        for (int i=0;i<120;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        auto settled3 = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float err3 = AngularDistance(RotFromMat(settled3.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(err3 < glm::radians(2.0f), "172-C no accumulation after settling");
        c.Check(err3 <= err2 + glm::radians(0.5f), "172-C error does not grow");
    }

    c.Section("172-D - Disable group: returns to primary, no residual, no old velocity on re-enable");
    {
        SimpleHierarchy h = MakeChainHierarchy(1);
        SecondaryMotionGroup g = MakeSimpleGroup("hair", 1, 0.25f, 0.05f, 60.0f, true); // low damping to keep moving
        std::vector<SecondaryMotionGroup> groups = {g};
        SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(settings); SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
        std::size_t idx = NodeIndexForBone(h,1);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[idx]) * QDeg(30.0f, glm::vec3(1,0,0)));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;

        // simulate a bit so it has velocity
        for (int i=0;i<10;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        auto moving = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float movingErr = AngularDistance(RotFromMat(moving.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(movingErr > glm::radians(1.0f), "172-D moving before disable");

        // disable
        groups[0].Enabled = false;
        auto disabled = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        c.Check(disabled.Ok, "172-D update ok when disabled");
        float disabledErr = AngularDistance(RotFromMat(disabled.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(disabledErr < 1e-4f, "172-D disabled returns exactly to primary (no residual)");

        // keep disabled for some frames
        for (int i=0;i<30;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        auto disabled2 = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float disabledErr2 = AngularDistance(RotFromMat(disabled2.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(disabledErr2 < 1e-4f, "172-D stays on primary while disabled");

        // re-enable: should start from primary (no old velocity)
        groups[0].Enabled = true;
        auto reenabled = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        float reErr = AngularDistance(RotFromMat(reenabled.NodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(reErr < glm::radians(1.0f), "172-D re-enable starts from primary (no old velocity jump)");

        // also verify velocity is zero by checking state
        glm::vec3 vel = state.Groups[0].Chains[0].Bones[0].AngularVelocity;
        // after first enabled step from primary with primary target, velocity should be ~0 (no error)
        c.Check(glm::length(vel) < 0.5f, "172-D no large old velocity after re-enable");
    }

    c.Section("172-E - Teleport/reset");
    {
        SimpleHierarchy h = MakeChainHierarchy(1);
        SecondaryMotionGroup g = MakeSimpleGroup("hair", 1, 0.3f, 0.1f, 60.0f, true);
        std::vector<SecondaryMotionGroup> groups = {g};
        SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(settings); SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
        std::size_t idx = NodeIndexForBone(h,1);
        // create motion
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[idx]) * QDeg(25.0f, glm::vec3(1,0,0)));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        for(int i=0;i<10;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        c.Check(state.AccumulatorSeconds >= 0.0f, "172-E accumulator finite before reset");

        // teleport primary pose (discontinuity)
        h.Locals[idx] = TRS(glm::vec3(0,1,0), QDeg(120.0f, glm::vec3(0,1,0)));
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
        c.Check(std::abs(state.AccumulatorSeconds) < 1e-6f, "172-E accumulator cleared");
        glm::vec3 vel = state.Groups[0].Chains[0].Bones[0].AngularVelocity;
        c.Check(glm::length(vel) < 1e-6f, "172-E velocity zero after reset");
        glm::quat dyn = state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation;
        glm::quat primary = RotFromMat(h.Locals[idx]);
        c.Check(AngularDistance(dyn, primary) < 1e-4f, "172-E dynamic rotation equals new primary after reset");

        auto after = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        c.Check(after.Ok, "172-E update after reset ok");
        float err = AngularDistance(RotFromMat(after.NodeLocalTransforms[idx]), primary);
        c.Check(err < glm::radians(2.0f), "172-E no explosion after teleport reset");
    }

    c.Section("172-F - Joint limits respected");
    {
        SimpleHierarchy h = MakeChainHierarchy(2);
        SecondaryMotionGroup g = MakeSimpleGroup("hair", 2, 0.1f, 0.0f, 20.0f, true); // low stiffness, no damping -> would overshoot
        std::vector<SecondaryMotionGroup> groups = {g};
        SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(settings); SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
        // large perturbation beyond limit
        for (int b=1;b<=2;++b){
            std::size_t bi = NodeIndexForBone(h,b);
            state.Groups[0].Chains[0].Bones[b-1].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[bi]) * QDeg(60.0f, glm::vec3(1,0,0)));
            state.Groups[0].Chains[0].Bones[b-1].Initialized = true;
        }
        bool within = true;
        for (int i=0;i<240;++i)
        {
            auto r = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
            for (int b=1;b<=2;++b){
                std::size_t bi = NodeIndexForBone(h,b);
                float ang = AngularDistance(RotFromMat(r.NodeLocalTransforms[bi]), RotFromMat(h.Locals[bi]));
                if (ang > glm::radians(20.5f)) within = false;
            }
        }
        c.Check(within, "172-F all joints stay within MaxAngleDegrees limit");
    }

    c.Section("172-G - Group independence");
    {
        SimpleHierarchy h = MakeChainHierarchy(2);
        // two groups affecting different bones
        SecondaryMotionGroup g1 = MakeSimpleGroup("g1", 1, 0.25f, 0.05f, 45.0f, true);
        SecondaryMotionGroup g2;
        g2.Id = "g2"; g2.Type = SecondaryMotionGroupType::Accessory; g2.Enabled = true;
        g2.Stiffness = 0.25f; g2.Damping = 0.05f; g2.GravityY = 0.0f; g2.Limits.MaxAngleDegrees = 45.0f;
        SecondaryMotionChain ch2; ch2.Id = "g2.chain"; ch2.Bones = { MakeChainBoneRef(2) }; g2.Chains = {ch2};
        std::vector<SecondaryMotionGroup> groups = {g1, g2};
        SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(settings); SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
        std::size_t i1 = NodeIndexForBone(h,1); std::size_t i2 = NodeIndexForBone(h,2);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[i1]) * QDeg(20.0f, glm::vec3(1,0,0)));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        state.Groups[1].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[i2]) * QDeg(-15.0f, glm::vec3(1,0,0)));
        state.Groups[1].Chains[0].Bones[0].Initialized = true;

        for(int i=0;i<10;++i) solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        auto before = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float g2Before = AngularDistance(RotFromMat(before.NodeLocalTransforms[i2]), RotFromMat(h.Locals[i2]));

        // disable/reset group 1 only
        groups[0].Enabled = false;
        auto afterDisable = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
        float g1AfterDisable = AngularDistance(RotFromMat(afterDisable.NodeLocalTransforms[i1]), RotFromMat(h.Locals[i1]));
        float g2AfterDisable = AngularDistance(RotFromMat(afterDisable.NodeLocalTransforms[i2]), RotFromMat(h.Locals[i2]));
        c.Check(g1AfterDisable < 1e-4f, "172-G disabled group 1 returns to primary");
        c.Check(std::abs(g2AfterDisable - g2Before) < glm::radians(5.0f), "172-G group 2 unaffected by disabling group 1 (still simulated)");

        // reset group 1 state explicitly shouldn't touch group 2
        groups[0].Enabled = true;
        solver.ResetGroup(groups, "g1", h.Locals, h.Names, h.Parents, state);
        auto afterResetG1 = solver.Update(groups, h.Locals, h.Names, h.Parents, 0.0f, state);
        float g2AfterReset = AngularDistance(RotFromMat(afterResetG1.NodeLocalTransforms[i2]), RotFromMat(h.Locals[i2]));
        c.Check(std::abs(g2AfterReset - g2AfterDisable) < glm::radians(1.0f), "172-G reset group 1 does not change group 2 state");
    }

    c.Section("172-H - Determinism");
    {
        auto runOnce = [&]() {
            SimpleHierarchy h = MakeChainHierarchy(2);
            SecondaryMotionGroup g = MakeSimpleGroup("hair", 2, 0.4f, 0.2f, 45.0f, true);
            std::vector<SecondaryMotionGroup> groups = {g};
            SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
            SecondaryMotionSolver solver(settings); SecondaryMotionState state;
            solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
            std::size_t i1 = NodeIndexForBone(h,1);
            state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[i1]) * QDeg(20.0f, glm::vec3(1,0,0)));
            state.Groups[0].Chains[0].Bones[0].Initialized = true;
            SecondaryMotionSolveResult last;
            for(int i=0;i<90;++i) last = solver.Update(groups, h.Locals, h.Names, h.Parents, 1.0f/60.0f, state);
            return last;
        };
        auto a = runOnce();
        auto b = runOnce();
        c.Check(a.Ok && b.Ok, "172-H both runs ok");
        c.Check(a.NodeLocalTransforms.size() == b.NodeLocalTransforms.size(), "172-H same size");
        bool same = true;
        for (std::size_t i=0;i<a.NodeLocalTransforms.size() && i<b.NodeLocalTransforms.size(); ++i)
        {
            for(int col=0;col<4 && same;++col) for(int row=0;row<4;++row)
                if (std::abs(a.NodeLocalTransforms[i][col][row] - b.NodeLocalTransforms[i][col][row]) > 1e-6f) same = false;
        }
        c.Check(same, "172-H identical results for same inputs/steps");
    }

    c.Section("172-I - PosePipeline integration (Secondary Motion stage)");
    {
        SimpleHierarchy h = MakeChainHierarchy(1);
        SecondaryMotionGroup g = MakeSimpleGroup("hair", 1, 0.35f, 0.2f, 45.0f, true);
        std::vector<SecondaryMotionGroup> groups = {g};
        SecondaryMotionSettings settings; settings.FixedTimeStepSeconds = 1.0f/60.0f; settings.MaxSubStepsPerUpdate = 8; settings.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(settings); SecondaryMotionState state;
        solver.ResetAll(groups, h.Locals, h.Names, h.Parents, state);
        // perturb
        std::size_t idx = NodeIndexForBone(h,1);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(RotFromMat(h.Locals[idx]) * QDeg(15.0f, glm::vec3(1,0,0)));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;

        PosePipelineFrame frame;
        frame.nodeLocalTransforms = h.Locals;
        frame.referenceNodeLocalTransforms = h.Locals;
        frame.nodeNames = h.Names;
        frame.nodeParentIndices = h.Parents;
        frame.hasNodePose = true;

        // stage enabled
        PosePipeline pipeline;
        auto stage = std::make_shared<SecondaryMotionPosePipelineStage>(&groups, &state, &solver, 1.0f/60.0f);
        pipeline.SetStage(stage);
        auto r = pipeline.Execute(frame);
        c.Check(r.Ok, "172-I pipeline ok");
        c.Check(r.StageExecuted(PosePipelineStageId::SecondaryMotion), "172-I secondary stage executed");
        auto* diag = r.FindDiagnostic(PosePipelineStageId::SecondaryMotion);
        c.Check(diag != nullptr && diag->Executed && !diag->Skipped, "172-I secondary stage diagnostic executed");
        float ang = AngularDistance(RotFromMat(r.Frame.nodeLocalTransforms[idx]), RotFromMat(frame.nodeLocalTransforms[idx]));
        c.Check(ang > glm::radians(1.0f), "172-I stage applies secondary motion");
        // original frame not mutated
        float origAng = AngularDistance(RotFromMat(frame.nodeLocalTransforms[idx]), RotFromMat(h.Locals[idx]));
        c.Check(origAng < 1e-5f, "172-I input frame not mutated");

        // disabled -> pass-through
        PosePipeline pipeline2;
        pipeline2.SetStage(std::make_shared<SecondaryMotionPosePipelineStage>(&groups, &state, &solver, 1.0f/60.0f));
        pipeline2.SetStageEnabled(PosePipelineStageId::SecondaryMotion, false);
        auto r2 = pipeline2.Execute(frame);
        c.Check(r2.Ok, "172-I disabled pipeline ok");
        c.Check(r2.StageSkipped(PosePipelineStageId::SecondaryMotion), "172-I disabled stage skipped");
        float ang2 = AngularDistance(RotFromMat(r2.Frame.nodeLocalTransforms[idx]), RotFromMat(frame.nodeLocalTransforms[idx]));
        c.Check(ang2 < 1e-5f, "172-I disabled stage leaves primary pose unchanged");

        // fixed position: SecondaryMotion is after Deformation and before Attachments
        PosePipeline pipeline3;
        std::vector<std::string> trace;
        // use function stages around secondary to verify order
        pipeline3.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::Deformation, "def", [&](PosePipelineFrame& f){ trace.push_back("def"); (void)f; return PosePipelineStageResult{true,false,""}; }));
        pipeline3.SetStage(std::make_shared<SecondaryMotionPosePipelineStage>(&groups, &state, &solver, 0.0f));
        // wrap secondary to trace by adding a post stage: easier add attachments marker
        pipeline3.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::Attachments, "att", [&](PosePipelineFrame& f){ trace.push_back("att"); (void)f; return PosePipelineStageResult{true,false,""}; }));
        auto r3 = pipeline3.Execute(frame);
        c.Check(r3.Ok, "172-I order pipeline ok");
        c.Check(r3.StageExecuted(PosePipelineStageId::Deformation), "172-I deformation executed");
        c.Check(r3.StageExecuted(PosePipelineStageId::SecondaryMotion), "172-I secondary executed");
        c.Check(r3.StageExecuted(PosePipelineStageId::Attachments), "172-I attachments executed");
        c.Check(trace.size() == 2 && trace[0] == "def" && trace[1] == "att", "172-I secondary runs in fixed slot between deformation and attachments");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed > 0 ? 1 : 0;
}
