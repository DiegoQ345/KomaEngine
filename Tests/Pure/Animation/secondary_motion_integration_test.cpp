#include "Pure/TestSupport.hpp"

#include "Animation/SecondaryMotionSolver.hpp"
#include "Animation/SecondaryMotionPosePipelineAdapter.hpp"
#include "Animation/PosePipeline.hpp"
#include "Rig/SecondaryMotionGroup.hpp"
#include "Rig/BoneRef.hpp"
#include "Renderer/OpenGL/SkinningMatrices.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/geometric.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static glm::quat QId(){ return glm::quat(1,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis){ return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s=glm::vec3(1.0f)){
    return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s);
}
static float MatMaxAbsDiff(const glm::mat4& a, const glm::mat4& b){ float m=0; for(int c=0;c<4;++c) for(int r=0;r<4;++r) m=std::max(m,std::abs(a[c][r]-b[c][r])); return m; }

struct SimpleRig {
    Model model;
    std::vector<std::string> names;
    std::vector<std::size_t> parents;
    std::vector<glm::mat4> locals;
    std::size_t root=0,bone1=1,bone2=2,child=3;
};

static SimpleRig MakeSimpleRig()
{
    // Hierarchy: Root -> Bone1 -> Bone2 -> Child
    SimpleRig r;
    r.model.Name = "SimpleRig";
    r.model.RootNode.Name = "Root";
    ModelNode b1; b1.Name = "Bone1"; b1.LocalTransform = TRS(glm::vec3(0,1,0), QId());
    ModelNode b2; b2.Name = "Bone2"; b2.LocalTransform = TRS(glm::vec3(0,1,0), QId());
    ModelNode ch; ch.Name = "Child"; ch.LocalTransform = TRS(glm::vec3(0,1,0), QId());
    b2.Children.push_back(ch); b1.Children.push_back(b2); r.model.RootNode.Children.push_back(b1);

    // NodeTable DFS (shared_ptrs as expected by Model)
    r.model.NodeTable.clear();
    std::function<void(ModelNode&, std::size_t)> walk = [&](ModelNode& n, std::size_t p){
        r.model.NodeTable.push_back(std::make_shared<ModelNode>()); // placeholder for size/index
        r.model.NodeTable.back()->Name = n.Name;
        r.model.NodeTable.back()->LocalTransform = n.LocalTransform;
        r.names.push_back(n.Name); r.parents.push_back(p); r.locals.push_back(n.LocalTransform);
        std::size_t idx = r.names.size()-1;
        for (auto& c : n.Children) walk(c, idx);
    };
    walk(r.model.RootNode, static_cast<std::size_t>(-1));

    // Skeleton: one bone per node
    r.model.SkeletonData = std::make_shared<Skeleton>();
    for (std::size_t i=0;i<r.names.size();++i) {
        Bone b; b.name = r.names[i]; b.modelNodeIndex = i;
        r.model.SkeletonData->bones.push_back(b);
        r.model.SkeletonData->nameToIndex[b.name] = i;
    }

    // One mesh whose bindings include all bones
    ModelMesh mesh;
    for (std::size_t i=0;i<r.names.size();++i) { BoneBinding bb; bb.skeletonBoneIndex = i; bb.inverseBindMatrix = glm::mat4(1.0f); mesh.BoneBindings.push_back(bb); }
    SkinVertexInfluence inf; inf.boneIndex = 1; inf.weight = 1.0f;
    mesh.SkinWeights.push_back({inf});
    r.model.Meshes.push_back(mesh);
    r.model.Materials.push_back(ImportedMaterial{});

    return r;
}

static SecondaryMotionGroup MakeGroup(const std::string& id, const std::vector<BoneRef>& bones, bool enabled=true, float stiffness=0.6f, float damping=0.45f, float limit=45.0f)
{
    SecondaryMotionGroup g; g.Id=id; g.Type=SecondaryMotionGroupType::Hair; g.Enabled=enabled;
    g.Stiffness=stiffness; g.Damping=damping; g.GravityY=0.0f; g.Limits.MaxAngleDegrees=limit;
    SecondaryMotionChain ch; ch.Id=id+".chain"; ch.Bones=bones; g.Chains.push_back(ch); return g;
}
static BoneRef Ref(std::vector<std::string> segs){ return BoneRef(segs); }

static glm::mat4 GlobalOf(const std::vector<glm::mat4>& locals, const std::vector<std::size_t>& parents, std::size_t idx)
{
    // compose root->idx
    std::vector<std::size_t> chain; std::size_t cur=idx; while(cur < locals.size()){ chain.push_back(cur); std::size_t p=parents[cur]; if(p==cur) break; cur=p; if(chain.size()>locals.size()+2) break; }
    glm::mat4 g(1.0f); for(std::size_t i=chain.size(); i>0; --i) g = g * locals[chain[i-1]]; return g;
}

int main()
{
    PureTest::Checks c;
    auto rig = MakeSimpleRig();
    const BoneRef b1 = Ref({"Root","Bone1"});
    const BoneRef b2 = Ref({"Root","Bone1","Bone2"});

    c.Section("173-A - secondary rotation propagates to local node transform");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        // perturb state to force secondary delta
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        auto r = solver.Update(groups, rig.locals, rig.names, rig.parents, 1.0f/60.0f, state);
        c.Check(r.Ok, "173-A update ok");
        float diff = MatMaxAbsDiff(r.NodeLocalTransforms[rig.bone1], rig.locals[rig.bone1]);
        c.Check(diff > 0.001f, "173-A local transform changed by secondary motion");
    }

    c.Section("173-B - descendants inherit secondary global transform");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        auto r = solver.Update(groups, rig.locals, rig.names, rig.parents, 0.0f, state);
        glm::mat4 gPrimaryChild = GlobalOf(rig.locals, rig.parents, rig.child);
        glm::mat4 gSecondaryChild = GlobalOf(r.NodeLocalTransforms, rig.parents, rig.child);
        c.Check(MatMaxAbsDiff(gPrimaryChild, gSecondaryChild) > 0.001f, "173-B descendant global changed");
        // but child's local itself unchanged
        c.Check(MatMaxAbsDiff(r.NodeLocalTransforms[rig.child], rig.locals[rig.child]) < 1e-5f, "173-B descendant local unchanged (inheritance only)");
    }

    c.Section("173-C - palette final contains secondary-updated bone matrix");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        auto r = solver.Update(groups, rig.locals, rig.names, rig.parents, 0.0f, state);

        auto skinPrimary = BuildSkinningData(rig.model, rig.locals);
        auto skinSecondary = BuildSkinningData(rig.model, r.NodeLocalTransforms);
        c.Check(skinPrimary.meshPalettes.size() == 1 && skinSecondary.meshPalettes.size() == 1, "173-C palettes built");
        // bone1 is binding index 1 (same as node/skeleton index in this rig)
        glm::mat4 pMat = skinPrimary.meshPalettes[0].skinMatrices[rig.bone1];
        glm::mat4 sMat = skinSecondary.meshPalettes[0].skinMatrices[rig.bone1];
        c.Check(MatMaxAbsDiff(pMat, sMat) > 0.001f, "173-C palette matrix changed for secondary bone");
        // expected: globalBone * inverseBind (identity inverse bind here) == global transform
        glm::mat4 expectedGlobal = GlobalOf(r.NodeLocalTransforms, rig.parents, rig.bone1);
        c.Check(MatMaxAbsDiff(sMat, expectedGlobal) < 1e-4f, "173-C palette matrix matches expected global*inverseBind");
    }

    c.Section("173-D - disabled secondary returns palette to primary");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, false, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        // even if state was perturbed, disabled group should output primary
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        auto r = solver.Update(groups, rig.locals, rig.names, rig.parents, 1.0f/60.0f, state);
        auto skinPrimary = BuildSkinningData(rig.model, rig.locals);
        auto skinDisabled = BuildSkinningData(rig.model, r.NodeLocalTransforms);
        float diff = MatMaxAbsDiff(skinPrimary.meshPalettes[0].skinMatrices[rig.bone1], skinDisabled.meshPalettes[0].skinMatrices[rig.bone1]);
        c.Check(diff < 1e-5f, "173-D disabled matches primary palette");
    }

    c.Section("173-E - no double application / no accumulation across frames");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.8f, 0.9f, 60.0f) }; // stiff+damped => settles to primary
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(10.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        SecondaryMotionSolveResult last;
        for (int i=0;i<240;++i) last = solver.Update(groups, rig.locals, rig.names, rig.parents, 1.0f/60.0f, state);
        float diff = MatMaxAbsDiff(last.NodeLocalTransforms[rig.bone1], rig.locals[rig.bone1]);
        c.Check(diff < 0.01f, "173-E settles back to primary (no accumulation)");
        // another run of frames should not grow
        auto last2 = last;
        for (int i=0;i<60;++i) last2 = solver.Update(groups, rig.locals, rig.names, rig.parents, 1.0f/60.0f, state);
        float diff2 = MatMaxAbsDiff(last2.NodeLocalTransforms[rig.bone1], rig.locals[rig.bone1]);
        c.Check(diff2 <= diff + 0.01f, "173-E no drift after settled");
    }

    c.Section("173-F - skinning integrity preserved");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        auto r = solver.Update(groups, rig.locals, rig.names, rig.parents, 0.0f, state);
        auto skinPrimary = BuildSkinningData(rig.model, rig.locals);
        auto skinSecondary = BuildSkinningData(rig.model, r.NodeLocalTransforms);
        c.Check(skinSecondary.meshPalettes.size() == skinPrimary.meshPalettes.size(), "173-F mesh palette count preserved");
        c.Check(skinSecondary.totalMatricesGenerated == skinPrimary.totalMatricesGenerated, "173-F total matrices preserved");
        c.Check(rig.model.SkeletonData->bones.size() == 4, "173-F skeleton bone count preserved");
        c.Check(skinSecondary.nanInfMatrices == 0, "173-F no NaN/Inf");
        // inverse bind matrices unchanged in model binding
        c.Check(MatMaxAbsDiff(rig.model.Meshes[0].BoneBindings[1].inverseBindMatrix, glm::mat4(1.0f)) < 1e-6f, "173-F inverse bind unchanged");
    }

    c.Section("173-G - reset returns palette to new primary");
    {
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;
        solver.Update(groups, rig.locals, rig.names, rig.parents, 1.0f/60.0f, state);
        // new primary
        std::vector<glm::mat4> newPrimary = rig.locals;
        newPrimary[rig.bone1] = TRS(glm::vec3(0,1,0), QDeg(15.0f, glm::vec3(0,1,0)));
        solver.ResetAll(groups, newPrimary, rig.names, rig.parents, state);
        auto r = solver.Update(groups, newPrimary, rig.names, rig.parents, 0.0f, state);
        auto skinNewPrimary = BuildSkinningData(rig.model, newPrimary);
        auto skinAfterReset = BuildSkinningData(rig.model, r.NodeLocalTransforms);
        float diff = MatMaxAbsDiff(skinNewPrimary.meshPalettes[0].skinMatrices[rig.bone1], skinAfterReset.meshPalettes[0].skinMatrices[rig.bone1]);
        c.Check(diff < 1e-4f, "173-G reset matches new primary palette");
    }

    c.Section("173-H - integration order: IK/Constraints -> Deformation(primary) -> Secondary Motion -> Palette");
    {
        // Simulate pipeline order: primary pose (deformation result) feeds secondary motion, then palette.
        std::vector<SecondaryMotionGroup> groups = { MakeGroup("g", {b1}, true, 0.25f, 0.05f, 60.0f) };
        SecondaryMotionSettings s; s.FixedTimeStepSeconds=1.0f/60.0f; s.MaxSubStepsPerUpdate=8; s.GravityInfluence=0.0f;
        SecondaryMotionSolver solver(s); SecondaryMotionState state;
        solver.ResetAll(groups, rig.locals, rig.names, rig.parents, state);
        state.Groups[0].Chains[0].Bones[0].DynamicLocalRotation = QDeg(20.0f, glm::vec3(1,0,0));
        state.Groups[0].Chains[0].Bones[0].Initialized = true;

        // Deformation/primary result (as if IK/Constraints+Deformation already produced it)
        std::vector<glm::mat4> primary = rig.locals;
        primary[rig.bone1] = TRS(glm::vec3(0,1,0), QDeg(10.0f, glm::vec3(0,1,0))); // primary moved

        PosePipeline pipeline;
        // Stage order markers + real secondary stage
        std::vector<std::string> trace;
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::IKConstraints, "ik", [&](PosePipelineFrame& f){ trace.push_back("ik"); (void)f; return PosePipelineStageResult{true,false,""}; }));
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::Deformation, "def", [&](PosePipelineFrame& f){ trace.push_back("def"); f.nodeLocalTransforms = primary; f.nodeNames = rig.names; f.nodeParentIndices = rig.parents; f.hasNodePose = true; return PosePipelineStageResult{true,false,""}; }));
        pipeline.SetStage(std::make_shared<SecondaryMotionPosePipelineStage>(&groups, &state, &solver, 1.0f/60.0f));
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::Attachments, "att", [&](PosePipelineFrame& f){ trace.push_back("att"); return PosePipelineStageResult{true,false,""}; }));

        PosePipelineFrame input;
        auto out = pipeline.Execute(input);
        c.Check(out.Ok, "173-H pipeline ok");
        c.Check(trace.size() == 3 && trace[0]=="ik" && trace[1]=="def" && trace[2]=="att", "173-H order IK/Constraints->Deformation->(SecondaryMotion slot)->Attachments");
        c.Check(out.StageExecuted(PosePipelineStageId::SecondaryMotion), "173-H secondary executed in fixed slot");

        // Palette built from secondary result
        auto skin = BuildSkinningData(rig.model, out.Frame.nodeLocalTransforms);
        c.Check(skin.meshPalettes.size() == 1, "173-H palette built from pipeline output");
        float diffFromPrimary = MatMaxAbsDiff(skin.meshPalettes[0].skinMatrices[rig.bone1], BuildSkinningData(rig.model, primary).meshPalettes[0].skinMatrices[rig.bone1]);
        c.Check(diffFromPrimary > 0.001f, "173-H palette reflects secondary motion (not just primary)");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed > 0 ? 1 : 0;
}
