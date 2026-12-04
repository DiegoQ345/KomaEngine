#include "Pure/TestSupport.hpp"

#include "Rig/BoneRef.hpp"
#include "Rig/SemanticRole.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <iostream>
#include <string>
#include <vector>

using namespace KomaEngine::Rig;

namespace
{
    struct RigA
    {
        SkeletonProfile Profile{"RigA"};
        BoneRef Root{{"Root"}, "Root"};
        BoneRef Character{{"Root","Character"}, "Character"};
        BoneRef Spine{{"Root","Character","Spine"}, "Spine"};
        BoneRef LShoulder{{"Root","Character","Spine","LeftShoulder"}, "LeftShoulder"};
        BoneRef LElbow{{"Root","Character","Spine","LeftShoulder","LeftElbow"}, "LeftElbow"};
        BoneRef LWrist{{"Root","Character","Spine","LeftShoulder","LeftElbow","LeftWrist"}, "LeftWrist"};

        RigA()
        {
            Profile.Id = "profile.rig.a";
            Profile.BoneRefs = {Root, Character, Spine, LShoulder, LElbow, LWrist};
            Profile.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, LShoulder);
            Profile.AddSemanticAssociation(SemanticRoles::Elbow, Laterality::Left, LElbow);
            Profile.AddSemanticAssociation(SemanticRoles::Wrist, Laterality::Left, LWrist);
        }
    };

    struct RigB
    {
        SkeletonProfile Profile{"RigB"};
        // Deliberately different: more bones, different names, deeper hierarchy, intermediate nodes, different order.
        BoneRef SceneRoot{{"SceneRoot"}, "SceneRoot"};
        BoneRef GlobalControls{{"SceneRoot","GlobalControls"}, "GlobalControls"};
        BoneRef Avatar{{"SceneRoot","Avatar"}, "Avatar"};
        BoneRef Torso{{"SceneRoot","Avatar","Torso"}, "Torso"};
        BoneRef UpperBody{{"SceneRoot","Avatar","Torso","UpperBody"}, "UpperBody"};
        BoneRef ArmSystem{{"SceneRoot","Avatar","Torso","UpperBody","ArmSystem"}, "ArmSystem"};
        BoneRef LArm01{{"SceneRoot","Avatar","Torso","UpperBody","ArmSystem","L_Arm_01"}, "L_Arm_01"};
        BoneRef LArm02{{"SceneRoot","Avatar","Torso","UpperBody","ArmSystem","L_Arm_01","L_Arm_02"}, "L_Arm_02"};
        BoneRef LArm03{{"SceneRoot","Avatar","Torso","UpperBody","ArmSystem","L_Arm_01","L_Arm_02","L_Arm_03"}, "L_Arm_03"};
        BoneRef ExtraGeo{{"SceneRoot","Avatar","ExtraGeometry"}, "ExtraGeometry"};
        BoneRef AuxNode{{"SceneRoot","Avatar","ExtraGeometry","AuxiliaryNode"}, "AuxiliaryNode"};

        RigB()
        {
            Profile.Id = "profile.rig.b";
            // Insert in a different order than hierarchical/depth order
            Profile.BoneRefs = {ExtraGeo, LArm03, SceneRoot, AuxNode, Torso, LArm01, GlobalControls, ArmSystem, UpperBody, Avatar, LArm02};
            Profile.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, LArm01);
            Profile.AddSemanticAssociation(SemanticRoles::Elbow, Laterality::Left, LArm02);
            Profile.AddSemanticAssociation(SemanticRoles::Wrist, Laterality::Left, LArm03);
        }
    };

    bool ContainsPath(const std::vector<BoneRef>& refs, const BoneRef& b)
    {
        for (const auto& r : refs) if (r == b) return true;
        return false;
    }
}

int main()
{
    PureTest::Checks c;

    RigA a;
    RigB b;

    c.Section("08-136 Rig differences");
    c.Check(a.Profile.BoneRefs.size() != b.Profile.BoneRefs.size(), "different bone counts");
    c.Check(a.Profile.BoneRefs.size() == 6, "RigA bone count 6");
    c.Check(b.Profile.BoneRefs.size() == 11, "RigB bone count 11");
    c.Check(a.LShoulder.LeafName() != b.LArm01.LeafName(), "different bone names (shoulder)");
    c.Check(a.LElbow.LeafName() != b.LArm02.LeafName(), "different bone names (elbow)");
    c.Check(a.LWrist.LeafName() != b.LArm03.LeafName(), "different bone names (wrist)");
    c.Check(a.LWrist.PathSegments.size() != b.LArm03.PathSegments.size(), "different hierarchy depth");
    c.Check(a.Profile.BoneRefs[0] != b.Profile.BoneRefs[0], "different construction/order result possible");

    c.Section("08-136 Semantic queries - same key, different rigs");
    auto checkQuery = [&](const SkeletonProfile& p, const SemanticRole& role, Laterality lat, const BoneRef& expected, const char* name)
    {
        c.Check(p.HasSemanticAssociation(role, lat), std::string(name) + " exists");
        const BoneRef* got = p.GetSemanticBoneRef(role, lat);
        c.Check(got != nullptr, std::string(name) + " returns BoneRef");
        if (got)
        {
            c.Check(*got == expected, std::string(name) + " exact BoneRef/path");
            c.Check(got->PathSegments == expected.PathSegments, std::string(name) + " path segments exact");
        }
        c.Check(ContainsPath(p.BoneRefs, expected), std::string(name) + " resolves in profile bone refs");
    };

    checkQuery(a.Profile, SemanticRoles::Shoulder, Laterality::Left, a.LShoulder, "RigA Shoulder Left");
    checkQuery(a.Profile, SemanticRoles::Elbow, Laterality::Left, a.LElbow, "RigA Elbow Left");
    checkQuery(a.Profile, SemanticRoles::Wrist, Laterality::Left, a.LWrist, "RigA Wrist Left");

    checkQuery(b.Profile, SemanticRoles::Shoulder, Laterality::Left, b.LArm01, "RigB Shoulder Left");
    checkQuery(b.Profile, SemanticRoles::Elbow, Laterality::Left, b.LArm02, "RigB Elbow Left");
    checkQuery(b.Profile, SemanticRoles::Wrist, Laterality::Left, b.LArm03, "RigB Wrist Left");

    c.Section("08-136 No index/name/hardcoded dependency");
    // Same semantic key returns different paths
    const BoneRef* aSh = a.Profile.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Left);
    const BoneRef* bSh = b.Profile.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Left);
    c.Check(aSh != nullptr && bSh != nullptr, "both shoulder refs exist");
    c.Check(aSh && bSh && *aSh != *bSh, "same semantic key yields different rig paths");
    c.Check(aSh && bSh && aSh->LeafName() != bSh->LeafName(), "not dependent on conventional name");
    // Not index based - BoneRefs are in different order; lookup is by semantic key
    c.Check(b.Profile.BoneRefs[1] == b.LArm03, "RigB construction order different (LArm03 at index 1)");
    const BoneRef* bWrist = b.Profile.GetSemanticBoneRef(SemanticRoles::Wrist, Laterality::Left);
    c.Check(bWrist != nullptr && *bWrist == b.LArm03, "semantic lookup independent of array index");

    c.Section("08-136 Order independence");
    // Rebuild RigB with another construction order but same paths/associations
    SkeletonProfile b2("RigB-reordered");
    b2.Id = "profile.rig.b2";
    b2.BoneRefs = {b.LArm02, b.AuxNode, b.LArm01, b.SceneRoot, b.LArm03, b.Avatar, b.GlobalControls, b.Torso, b.UpperBody, b.ArmSystem, b.ExtraGeo};
    b2.AddSemanticAssociation(SemanticRoles::Wrist, Laterality::Left, b.LArm03);
    b2.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, b.LArm01);
    b2.AddSemanticAssociation(SemanticRoles::Elbow, Laterality::Left, b.LArm02);
    checkQuery(b2, SemanticRoles::Shoulder, Laterality::Left, b.LArm01, "RigB reordered Shoulder Left");
    checkQuery(b2, SemanticRoles::Elbow, Laterality::Left, b.LArm02, "RigB reordered Elbow Left");
    checkQuery(b2, SemanticRoles::Wrist, Laterality::Left, b.LArm03, "RigB reordered Wrist Left");

    c.Section("08-136 Profile isolation");
    c.Check(!ContainsPath(a.Profile.BoneRefs, b.LArm01), "RigA does not contain RigB bone");
    c.Check(!ContainsPath(b.Profile.BoneRefs, a.LShoulder), "RigB does not contain RigA bone");
    const BoneRef* bShBefore = b.Profile.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Left);
    c.Check(a.Profile.RemoveSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left), "remove RigA shoulder");
    c.Check(a.Profile.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Left) == nullptr, "RigA shoulder removed");
    const BoneRef* bShAfter = b.Profile.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Left);
    c.Check(bShBefore != nullptr && bShAfter != nullptr && *bShBefore == *bShAfter, "RigB shoulder unaffected by RigA removal");
    // restore A
    c.Check(a.Profile.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, a.LShoulder), "restore RigA shoulder");
    // modify A association
    BoneRef aAlt{{"Root","Alt"}, "Alt"};
    c.Check(a.Profile.SetSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, aAlt), "modify RigA shoulder");
    const BoneRef* bShAfterMod = b.Profile.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Left);
    c.Check(bShAfterMod != nullptr && *bShAfterMod == b.LArm01, "RigB unaffected by RigA modification");
    c.Check(a.Profile.SetSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, a.LShoulder), "restore RigA shoulder original");

    c.Section("08-136 Negative cases");
    c.Check(a.Profile.GetSemanticBoneRef(SemanticRoles::Knee, Laterality::Left) == nullptr, "missing role returns nullptr");
    c.Check(!a.Profile.HasSemanticAssociation(SemanticRoles::Shoulder, Laterality::Right), "missing laterality returns false");
    // Resolving RigA path in RigB context: BoneRef exists in A refs, not in B refs
    c.Check(ContainsPath(a.Profile.BoneRefs, a.LShoulder), "A path in A");
    c.Check(!ContainsPath(b.Profile.BoneRefs, a.LShoulder), "A path not in B");
    c.Check(!ContainsPath(a.Profile.BoneRefs, b.LArm01), "B path not in A");
    // Remove and verify
    SkeletonProfile tmp = a.Profile;
    c.Check(tmp.RemoveSemanticAssociation(SemanticRoles::Elbow, Laterality::Left), "tmp remove elbow");
    c.Check(tmp.GetSemanticBoneRef(SemanticRoles::Elbow, Laterality::Left) == nullptr, "tmp elbow no longer resolves");
    c.Check(a.Profile.GetSemanticBoneRef(SemanticRoles::Elbow, Laterality::Left) != nullptr, "original A elbow still resolves");
    // Change association in one profile, other keeps result
    tmp.SetSemanticAssociation(SemanticRoles::Wrist, Laterality::Left, a.LShoulder);
    const BoneRef* aWrist = a.Profile.GetSemanticBoneRef(SemanticRoles::Wrist, Laterality::Left);
    const BoneRef* tmpWrist2 = tmp.GetSemanticBoneRef(SemanticRoles::Wrist, Laterality::Left);
    c.Check(aWrist != nullptr && *aWrist == a.LWrist, "A wrist unchanged after tmp modification");
    c.Check(tmpWrist2 != nullptr && *tmpWrist2 == a.LShoulder, "tmp wrist modified");

    std::cout << "\n=== 08-136 independence summary ===\n";
    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\nTotal:  " << c.Total() << "\n";
    return c.Failed == 0 ? 0 : 1;
}
