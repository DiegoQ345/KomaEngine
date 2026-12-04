#include "Pure/TestSupport.hpp"
#include "TestSupport.hpp"

#include "Assets/Import/ModelImporter.hpp"
#include "MotionIO/GlbMotionAdapter.hpp"
#include "Animation/MotionValidation.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;
using namespace KomaEngine;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static bool QuatNormalized(const glm::quat& q, float tol=1e-3f)
{
    float len = std::sqrt(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
    return std::isfinite(len) && std::abs(len - 1.0f) <= tol;
}

static void TestSynthetic(PureTest::Checks& c)
{
    c.Section("08-144 GLB adapter synthetic");
    KomaEngine::AnimationClip src;
    src.Name = "synthetic";
    src.Duration = 2.0;
    src.TicksPerSecond = 1.0;

    KomaEngine::AnimationTrack root;
    root.NodeName = "Root"; root.NodeIndex = 0;
    root.PositionKeys.push_back({0.0, {0,0,0}});
    root.PositionKeys.push_back({1.0, {1,0,0}});
    root.RotationKeys.push_back({0.0, glm::quat(1,0,0,0)});
    root.RotationKeys.push_back({1.0, glm::angleAxis(0.5f, glm::vec3(0,1,0))});

    KomaEngine::AnimationTrack arm;
    arm.NodeName = "Arm"; arm.NodeIndex = 1;
    arm.RotationKeys.push_back({0.0, glm::quat(1,0,0,0)});
    arm.RotationKeys.push_back({0.5, glm::angleAxis(0.2f, glm::vec3(1,0,0))});
    arm.RotationKeys.push_back({1.0, glm::angleAxis(0.4f, glm::vec3(1,0,0))});

    KomaEngine::AnimationTrack unmapped;
    unmapped.NodeName = "Extra"; unmapped.NodeIndex = 2;
    unmapped.RotationKeys.push_back({0.0, glm::quat(1,0,0,0)});

    src.Tracks = {root, arm, unmapped};

    GlbMotionImportOptions opt;
    opt.RootNodeName = "Root";
    opt.NodeNameToJointId["Arm"] = SemanticRoleKey(SemanticRoles::Shoulder, Laterality::Left, std::nullopt);

    auto r = ImportGlbAnimationClip(src, opt);
    c.Check(r.Ok(), "synthetic import ok");
    const auto& clip = r.Value.Clip;
    c.Check(ValidateMotionClip(clip).Ok(), "synthetic clip valid");
    c.Check(clip.Capabilities.HasRootPosition, "root pos cap");
    c.Check(clip.Capabilities.HasRootRotation, "root rot cap");
    c.Check(clip.Capabilities.HasJointRotations, "joint rot cap");
    c.Check(!clip.Capabilities.HasConfidence, "no confidence");
    c.Check(clip.Frames.size() == 3, "union timeline 0,0.5,1.0 => 3 frames");
    c.Check(std::abs(clip.Frames[0].TimestampSeconds - 0.0) < 1e-9, "ts 0");
    c.Check(std::abs(clip.Frames[1].TimestampSeconds - 0.5) < 1e-9, "ts 0.5");
    c.Check(std::abs(clip.Frames[2].TimestampSeconds - 1.0) < 1e-9, "ts 1");
    c.Check(r.Value.UnmappedNodes.size() == 1, "unmapped reported");
    c.Check(r.Value.UnmappedNodes[0] == "Extra", "unmapped name");

    // Root preserved
    c.Check(clip.Frames[2].Root.has_value(), "root present");
    c.Check(std::abs(clip.Frames[2].Root->Position->x - 1.0f) < 1e-5f, "root pos preserved");
    c.Check(QuatNormalized(*clip.Frames[2].Root->Rotation), "root rot normalized");

    // Arm present only at its key times (0,0.5,1) - all present here
    c.Check(clip.Frames[1].Joints.size() == 1, "arm at 0.5");
    c.Check(QuatNormalized(*clip.Frames[1].Joints[0].Rotation), "arm rot normalized");

    // negative: invalid clip index is caller concern; test empty tracks
    KomaEngine::AnimationClip empty; empty.Name="e"; empty.TicksPerSecond=1; 
    auto bad = ImportGlbAnimationClip(empty, opt);
    c.Check(!bad.Ok(), "empty tracks rejected");
}

int main()
{
    TestGlContext gl;
    PureTest::Checks c;
    TestSynthetic(c);

    c.Section("08-144 GLB real audit");
    const fs::path glb = "Assets/Models/bake3d-person-animated.glb";
    c.Check(fs::exists(glb), "glb exists");

    ModelImporter importer;
    Model model = importer.Load(glb);
    c.Check(!model.Animations.empty(), "model has animations");
    std::cout << "clips=" << model.Animations.size() << "\n";
    for (size_t i=0;i<model.Animations.size();++i) {
        const auto& clip = model.Animations[i];
        std::cout << "clip["<<i<<"] name='"<<clip.Name<<"' duration="<<clip.Duration<<" tps="<<clip.TicksPerSecond<<" tracks="<<clip.Tracks.size()<<"\n";
    }

    // snapshot skeleton
    size_t boneCount = model.SkeletonData ? model.SkeletonData->bones.size() : 0;
    std::string firstBone = (boneCount>0) ? model.SkeletonData->bones[0].name : "";

    const auto& src = model.Animations[0];
    c.Check(src.Tracks.size() > 0, "clip 0 has tracks");
    // observed facts (audited this run): 5 clips, 27 tracks, tps=1000, clip0 duration=4666.67
    c.Check(model.Animations.size() == 5, "5 clips");
    c.Check(src.Tracks.size() == 27, "27 tracks");
    c.Check(src.TicksPerSecond == 1000.0, "tps 1000");

    GlbMotionImportOptions opt;
    auto mapIf = [&](const char* name, SemanticRole role, Laterality lat, std::optional<uint32_t> idx){
        for (const auto& t : src.Tracks) if (t.NodeName == name) { opt.NodeNameToJointId[name] = SemanticRoleKey(role,lat,idx); return true; }
        return false;
    };
    mapIf("hips", SemanticRoles::Hip, Laterality::Center, 0);
    mapIf("spine0", SemanticRoles::Spine, Laterality::Center, 0);
    mapIf("chest", SemanticRoles::Spine, Laterality::Center, 1);
    mapIf("head", SemanticRoles::Head, Laterality::Center, std::nullopt);
    mapIf("upperArmL", SemanticRoles::Shoulder, Laterality::Left, std::nullopt);
    mapIf("upperArmR", SemanticRoles::Shoulder, Laterality::Right, std::nullopt);
    opt.RootNodeName = "motion_root";

    auto res = ImportGlbAnimationClip(src, opt);
    c.Check(res.Ok(), "glb clip imports to motionclip");
    if (res.Ok()) {
        const auto& clip = res.Value.Clip;
        c.Check(ValidateMotionClip(clip).Ok(), "motionclip valid");
        c.Check(clip.Capabilities.HasTimestamps, "has timestamps");
        c.Check(clip.Capabilities.HasJointRotations, "has joint rotations");
        c.Check(clip.Capabilities.HasRootPosition, "has root pos");
        c.Check(clip.Capabilities.HasRootRotation, "has root rot");
        c.Check(!clip.Capabilities.HasConfidence, "no confidence invented");
        c.Check(clip.Frames.size() == 121, "clip0 expected 121 union frames"); // audited
        c.Check(res.Value.UnmappedNodes.size() == 20, "20 unmapped animated nodes"); // 27 - 6 mapped - 1 root = 20

        bool tsOk = !clip.Frames.empty();
        for (size_t i=1;i<clip.Frames.size();++i) tsOk = tsOk && std::isfinite(clip.Frames[i].TimestampSeconds) && clip.Frames[i].TimestampSeconds > clip.Frames[i-1].TimestampSeconds;
        c.Check(tsOk, "timestamps finite and strictly increasing");

        int rotCount=0; bool quatOk=true; bool hasMapped=false;
        for (const auto& f : clip.Frames) {
            if (f.Root.has_value() && f.Root->Rotation.has_value()) { rotCount++; quatOk = quatOk && QuatNormalized(*f.Root->Rotation); }
            for (const auto& j : f.Joints) {
                hasMapped = true;
                if (j.Rotation.has_value()) { rotCount++; quatOk = quatOk && QuatNormalized(*j.Rotation); }
            }
        }
        c.Check(quatOk, "quaternions finite and normalized");
        c.Check(rotCount > 0, "rotations present");
        c.Check(hasMapped, "explicit mapped joints present");

        std::cout << "motion frames="<<clip.Frames.size()<<" rotCount="<<rotCount<<" unmapped="<<res.Value.UnmappedNodes.size()<<"\n";
    }

    // skeleton not modified
    size_t boneCount2 = model.SkeletonData ? model.SkeletonData->bones.size() : 0;
    std::string firstBone2 = (boneCount2>0) ? model.SkeletonData->bones[0].name : "";
    c.Check(boneCount2 == boneCount && firstBone2 == firstBone, "skeleton not modified");

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
