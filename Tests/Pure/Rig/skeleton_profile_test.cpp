#include "Pure/TestSupport.hpp"

#include "Rig/AuxiliaryBone.hpp"
#include "Rig/BoneRef.hpp"
#include "Rig/BoneType.hpp"
#include "Rig/SkeletonProfile.hpp"
#include "Rig/SkeletonProfileValidator.hpp"

#include <limits>

#include <string>
#include <vector>

namespace PureTest
{
    void RunSkeletonProfileTests(Checks& checks)
    {
        checks.Section("Rig - SkeletonProfile/BoneRef data model");

        // 1. Creation from code
        KomaEngine::Rig::SkeletonProfile profile("HumanoidA");
        checks.Check(profile.Name == "HumanoidA", "profile: name set on construction");

        // 2. Metadata
        profile.Id = "profile.humanoid.a";
        profile.Description = "Test humanoid profile";
        profile.Author = "KomaEngineTests";
        checks.Check(profile.Id == "profile.humanoid.a", "profile: id set/read");
        checks.Check(profile.Description == "Test humanoid profile", "profile: description set/read");
        checks.Check(profile.Author == "KomaEngineTests", "profile: author set/read");

        // 3. Version
        checks.Check(profile.Version.Major == 1 && profile.Version.Minor == 0, "profile: default version 1.0");
        profile.Version.Major = 2;
        profile.Version.Minor = 3;
        checks.Check(profile.Version.Major == 2 && profile.Version.Minor == 3, "profile: version set/read");
        KomaEngine::Rig::SkeletonProfileVersion v23{2, 3};
        KomaEngine::Rig::SkeletonProfileVersion v10{1, 0};
        checks.Check(profile.Version == v23, "profile: version equality");
        checks.Check(profile.Version != v10, "profile: version inequality");

        // 4. Create several BoneRefs
        KomaEngine::Rig::BoneRef hips({"Root", "Hips"}, "Hips");
        KomaEngine::Rig::BoneRef spine({"Root", "Hips", "Spine"}, "Spine");
        KomaEngine::Rig::BoneRef leftArm({"Root", "Hips", "Spine", "LeftArm"}, "Arm");
        KomaEngine::Rig::BoneRef rightArm({"Root", "Hips", "Spine", "RightArm"}, "Arm"); // same display name, different path

        checks.Check(hips.IsValid(), "boneref: hips valid");
        checks.Check(spine.IsValid(), "boneref: spine valid");
        checks.Check(leftArm.IsValid(), "boneref: leftArm valid");
        checks.Check(rightArm.IsValid(), "boneref: rightArm valid");

        // 5. Store in profile
        profile.AddBoneRef(hips);
        profile.AddBoneRef(spine);
        profile.AddBoneRef(leftArm);
        profile.AddBoneRef(rightArm);
        checks.Check(profile.BoneRefs.size() == 4, "profile: 4 bone refs stored");

        // 6. Hierarchical paths preserved
        checks.Check(profile.BoneRefs[2].PathSegments.size() == 4, "boneref: path segment count preserved");
        checks.Check(profile.BoneRefs[2].PathSegments[0] == "Root", "boneref: segment 0 preserved");
        checks.Check(profile.BoneRefs[2].PathSegments[3] == "LeftArm", "boneref: leaf segment preserved");
        checks.Check(profile.BoneRefs[2].ToPathString() == "Root/Hips/Spine/LeftArm", "boneref: ToPathString");
        checks.Check(profile.BoneRefs[2].LeafName() == "LeftArm", "boneref: LeafName");

        // 7. Same display name, different paths
        checks.Check(leftArm.DisplayName == rightArm.DisplayName, "boneref: same display name");
        checks.Check(leftArm.PathSegments != rightArm.PathSegments, "boneref: different paths");
        checks.Check(leftArm != rightArm, "boneref: different identity despite same display name");

        // 8. Identity by path
        KomaEngine::Rig::BoneRef leftArmCopy({"Root", "Hips", "Spine", "LeftArm"}, "DifferentDisplayName");
        checks.Check(leftArm == leftArmCopy, "boneref: identity by path ignores display name");
        checks.Check(profile.HasBoneRef(leftArmCopy), "profile: HasBoneRef uses path identity");
        const KomaEngine::Rig::BoneRef* found = profile.FindBoneRefByPath({"Root", "Hips", "Spine", "RightArm"});
        checks.Check(found != nullptr && found->DisplayName == "Arm", "profile: FindBoneRefByPath returns ref");

        // 9. Empty/invalid paths
        KomaEngine::Rig::BoneRef empty;
        checks.Check(!empty.IsValid(), "boneref: default empty is invalid");
        checks.Check(empty.ToPathString().empty(), "boneref: empty ToPathString");
        checks.Check(empty.LeafName().empty(), "boneref: empty LeafName");

        KomaEngine::Rig::BoneRef emptySegment({"Root", "", "Hand"}, "Bad");
        checks.Check(!emptySegment.IsValid(), "boneref: empty segment is invalid");

        KomaEngine::Rig::BoneRef fromEmpty = KomaEngine::Rig::BoneRef::FromPathString("");
        checks.Check(!fromEmpty.IsValid(), "boneref: FromPathString empty is invalid");

        KomaEngine::Rig::BoneRef fromPath = KomaEngine::Rig::BoneRef::FromPathString("Root/Hips/Spine");
        checks.Check(fromPath.IsValid(), "boneref: FromPathString valid");
        checks.Check(fromPath.PathSegments.size() == 3, "boneref: FromPathString segments");
        checks.Check(fromPath == spine, "boneref: FromPathString identity matches");

        KomaEngine::Rig::BoneRef slashOnly = KomaEngine::Rig::BoneRef::FromPathString("/");
        checks.Check(!slashOnly.IsValid(), "boneref: separator-only path is invalid");

        // --- 08-128 Semantic roles / laterality / indices ---
        checks.Section("Rig - Semantic roles, laterality, indices");

        using namespace KomaEngine::Rig;

        // Base roles exist and are stable
        const auto baseRoles = SemanticRoles::BaseRoles();
        checks.Check(baseRoles.size() == 11, "semantic: 11 base roles");
        checks.Check(SemanticRoles::Pelvis.Key == "Pelvis", "semantic: Pelvis key stable");
        checks.Check(SemanticRoles::Spine.Key == "Spine", "semantic: Spine key stable");
        checks.Check(SemanticRoles::Neck.Key == "Neck", "semantic: Neck key stable");
        checks.Check(SemanticRoles::Head.Key == "Head", "semantic: Head key stable");
        checks.Check(SemanticRoles::Clavicle.Key == "Clavicle", "semantic: Clavicle key stable");
        checks.Check(SemanticRoles::Shoulder.Key == "Shoulder", "semantic: Shoulder key stable");
        checks.Check(SemanticRoles::Elbow.Key == "Elbow", "semantic: Elbow key stable");
        checks.Check(SemanticRoles::Wrist.Key == "Wrist", "semantic: Wrist key stable");
        checks.Check(SemanticRoles::Hip.Key == "Hip", "semantic: Hip key stable");
        checks.Check(SemanticRoles::Knee.Key == "Knee", "semantic: Knee key stable");
        checks.Check(SemanticRoles::Ankle.Key == "Ankle", "semantic: Ankle key stable");

        SemanticRoleRegistry registry;
        checks.Check(registry.GetBaseRoleCount() == 11, "semantic: registry base count 11");
        checks.Check(registry.IsRegistered(SemanticRoles::Pelvis), "semantic: Pelvis registered");
        checks.Check(registry.IsRegistered(SemanticRoles::Ankle), "semantic: Ankle registered");

        // Custom role registration from client code (no Engine/Rig modification)
        SemanticRole toe{"Toe"};
        checks.Check(!registry.IsRegistered(toe), "semantic: Toe not registered initially");
        checks.Check(registry.RegisterRole(toe), "semantic: register custom role Toe");
        checks.Check(registry.IsRegistered(toe), "semantic: Toe registered after RegisterRole");
        checks.Check(!registry.RegisterRole(toe), "semantic: duplicate RegisterRole rejected");

        // Laterality
        checks.Check(IsValidLaterality(Laterality::Left), "laterality: Left valid");
        checks.Check(IsValidLaterality(Laterality::Right), "laterality: Right valid");
        checks.Check(IsValidLaterality(Laterality::Center), "laterality: Center valid");

        // Associations in SkeletonProfile
        SkeletonProfile rigProfile("RigProfile");
        BoneRef pelvisRef({"Root", "Hips"}, "HipsBone");
        BoneRef spine0Ref({"Root", "Hips", "Spine0"}, "Spine0");
        BoneRef spine1Ref({"Root", "Hips", "Spine0", "Spine1"}, "Spine1");
        BoneRef lClav({"Root", "Hips", "Spine1", "LClav"}, "LClav");
        BoneRef rClav({"Root", "Hips", "Spine1", "RClav"}, "RClav");
        BoneRef cHead({"Root", "Hips", "Spine1", "Neck", "Head"}, "Head");
        BoneRef toeRef({"Root", "Hips", "LLeg", "LFoot", "LToe"}, "ToeBone");

        checks.Check(rigProfile.AddSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center, pelvisRef), "assoc: add Pelvis/Center");
        checks.Check(rigProfile.AddSemanticAssociation(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{0u}, spine0Ref), "assoc: add Spine[0]/Center");
        checks.Check(rigProfile.AddSemanticAssociation(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{1u}, spine1Ref), "assoc: add Spine[1]/Center");
        checks.Check(rigProfile.AddSemanticAssociation(SemanticRoles::Clavicle, Laterality::Left, lClav), "assoc: add Clavicle/Left");
        checks.Check(rigProfile.AddSemanticAssociation(SemanticRoles::Clavicle, Laterality::Right, rClav), "assoc: add Clavicle/Right");
        checks.Check(rigProfile.AddSemanticAssociation(SemanticRoles::Head, Laterality::Center, cHead), "assoc: add Head/Center");

        // Query by role+laterality+index
        const BoneRef* s0 = rigProfile.GetSemanticBoneRef(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{0u});
        const BoneRef* s1 = rigProfile.GetSemanticBoneRef(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{1u});
        checks.Check(s0 != nullptr && *s0 == spine0Ref, "assoc: Spine[0] returns correct BoneRef");
        checks.Check(s1 != nullptr && *s1 == spine1Ref, "assoc: Spine[1] returns correct BoneRef");
        checks.Check(rigProfile.HasSemanticAssociation(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{0u}), "assoc: Has Spine[0]");
        checks.Check(rigProfile.HasSemanticAssociation(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{1u}), "assoc: Has Spine[1]");

        // Query by role+laterality (all indices)
        auto spines = rigProfile.FindSemanticAssociationsByRoleAndLaterality(SemanticRoles::Spine, Laterality::Center);
        checks.Check(spines.size() == 2, "assoc: role+laterality returns both Spine indices");

        // Lateralidad distinguishes
        const BoneRef* lc = rigProfile.GetSemanticBoneRef(SemanticRoles::Clavicle, Laterality::Left);
        const BoneRef* rc = rigProfile.GetSemanticBoneRef(SemanticRoles::Clavicle, Laterality::Right);
        const BoneRef* cc = rigProfile.GetSemanticBoneRef(SemanticRoles::Clavicle, Laterality::Center);
        checks.Check(lc != nullptr && *lc == lClav, "assoc: Clavicle Left correct");
        checks.Check(rc != nullptr && *rc == rClav, "assoc: Clavicle Right correct");
        checks.Check(cc == nullptr, "assoc: Clavicle Center not found");

        // Custom role used in association
        checks.Check(rigProfile.AddSemanticAssociation(toe, Laterality::Left, toeRef), "assoc: add custom Toe/Left");
        const BoneRef* toeFound = rigProfile.GetSemanticBoneRef(toe, Laterality::Left);
        checks.Check(toeFound != nullptr && *toeFound == toeRef, "assoc: custom Toe/Left query correct");

        // Nonexistent
        checks.Check(!rigProfile.HasSemanticAssociation(SemanticRoles::Knee, Laterality::Left), "assoc: nonexistent Has returns false");
        checks.Check(rigProfile.GetSemanticBoneRef(SemanticRoles::Knee, Laterality::Left) == nullptr, "assoc: nonexistent Get returns nullptr");

        // Duplicate policy: Add rejects same key
        BoneRef other({"Root", "Other"}, "Other");
        checks.Check(!rigProfile.AddSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center, other), "assoc: duplicate Add rejected");
        const BoneRef* pelvisAfter = rigProfile.GetSemanticBoneRef(SemanticRoles::Pelvis, Laterality::Center);
        checks.Check(pelvisAfter != nullptr && *pelvisAfter == pelvisRef, "assoc: duplicate Add did not overwrite");

        // Set replaces explicitly
        BoneRef pelvis2({"Root", "Hips2"}, "Hips2");
        checks.Check(rigProfile.SetSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center, pelvis2), "assoc: Set replaces existing");
        const BoneRef* pelvisAfterSet = rigProfile.GetSemanticBoneRef(SemanticRoles::Pelvis, Laterality::Center);
        checks.Check(pelvisAfterSet != nullptr && *pelvisAfterSet == pelvis2, "assoc: Set overwrote value");

        // Query without index behavior: no-index key is distinct from indexed keys
        checks.Check(!rigProfile.HasSemanticAssociation(SemanticRoles::Spine, Laterality::Center), "assoc: Spine/Center (no index) distinct from Spine[0]");
        checks.Check(rigProfile.GetSemanticBoneRef(SemanticRoles::Spine, Laterality::Center) == nullptr, "assoc: no-index query does not return indexed");

        // BoneRef name does not alter identity - association stores BoneRef path identity
        const BoneRef* toeFoundAgain = rigProfile.GetSemanticBoneRef(toe, Laterality::Left);
        BoneRef toeRefDifferentName({"Root", "Hips", "LLeg", "LFoot", "LToe"}, "AnotherName");
        checks.Check(toeFoundAgain != nullptr && *toeFoundAgain == toeRefDifferentName, "assoc: BoneRef identity by path in association");

        // --- 08-129 Body groups ---
        checks.Section("Rig - Body groups");

        SkeletonProfile gp("GroupsProfile");

        // Base groups
        const std::size_t createdBase = gp.CreateBaseBodyGroups();
        checks.Check(createdBase == 9, "groups: CreateBaseBodyGroups creates 9");
        checks.Check(gp.BodyGroups.size() == 9, "groups: 9 groups present");
        const auto baseIds = KomaEngine::Rig::BodyGroups::BaseGroupIds();
        checks.Check(baseIds.size() == 9, "groups: 9 base ids defined");
        checks.Check(gp.HasBodyGroup("Torso"), "groups: Torso exists");
        checks.Check(gp.HasBodyGroup("Head"), "groups: Head exists");
        checks.Check(gp.HasBodyGroup("LeftArm"), "groups: LeftArm exists");
        checks.Check(gp.HasBodyGroup("RightArm"), "groups: RightArm exists");
        checks.Check(gp.HasBodyGroup("LeftLeg"), "groups: LeftLeg exists");
        checks.Check(gp.HasBodyGroup("RightLeg"), "groups: RightLeg exists");
        checks.Check(gp.HasBodyGroup("Hands"), "groups: Hands exists");
        checks.Check(gp.HasBodyGroup("Feet"), "groups: Feet exists");
        checks.Check(gp.HasBodyGroup("Accessories"), "groups: Accessories exists");
        const BodyGroup* torso = gp.FindBodyGroup("Torso");
        checks.Check(torso != nullptr && torso->Id == "Torso" && torso->Name == "Torso", "groups: Torso id/name");
        const BodyGroup* la = gp.FindBodyGroup("LeftArm");
        checks.Check(la != nullptr && la->Name == "Left Arm", "groups: LeftArm default visible name");
        checks.Check(gp.CreateBaseBodyGroups() == 0, "groups: CreateBaseBodyGroups idempotent");

        // Create custom group
        checks.Check(gp.CreateBodyGroup("Custom", "Custom Group"), "groups: create custom");
        checks.Check(gp.HasBodyGroup("Custom"), "groups: custom exists");
        checks.Check(!gp.CreateBodyGroup("Custom", "Other"), "groups: duplicate id rejected");
        checks.Check(!gp.CreateBodyGroup("", "NoId"), "groups: empty id rejected");
        checks.Check(!gp.CreateBodyGroup("NoName", ""), "groups: empty name rejected");

        // Rename
        checks.Check(gp.RenameBodyGroup("Custom", "Renamed Group"), "groups: rename ok");
        const BodyGroup* custom = gp.FindBodyGroup("Custom");
        checks.Check(custom != nullptr && custom->Id == "Custom" && custom->Name == "Renamed Group", "groups: rename keeps id, changes name");
        checks.Check(!gp.RenameBodyGroup("Custom", ""), "groups: rename empty name rejected");
        checks.Check(!gp.RenameBodyGroup("Missing", "X"), "groups: rename missing rejected");

        // Remove
        checks.Check(gp.RemoveBodyGroup("Custom"), "groups: remove ok");
        checks.Check(!gp.HasBodyGroup("Custom"), "groups: removed absent");
        checks.Check(!gp.RemoveBodyGroup("Custom"), "groups: remove missing rejected");

        // Add/remove bones
        BoneRef b1({"Root", "Hips", "Spine"}, "Spine");
        BoneRef b2({"Root", "Hips", "Spine", "Chest"}, "Chest");
        BoneRef b3({"Root", "Hips"}, "Hips");
        checks.Check(gp.AddBoneToBodyGroup("Torso", b1), "groups: add bone 1");
        checks.Check(gp.AddBoneToBodyGroup("Torso", b2), "groups: add bone 2");
        checks.Check(gp.AddBoneToBodyGroup("Torso", b3), "groups: add bone 3");
        const std::vector<BoneRef>* torsoBones = gp.GetBodyGroupBones("Torso");
        checks.Check(torsoBones != nullptr && torsoBones->size() == 3, "groups: 3 bones in Torso");
        checks.Check((*torsoBones)[0].ToPathString() == "Root/Hips/Spine", "groups: bone path preserved");
        checks.Check((*torsoBones)[1].ToPathString() == "Root/Hips/Spine/Chest", "groups: bone2 path preserved");

        BoneRef invalidRef;
        checks.Check(!gp.AddBoneToBodyGroup("Torso", invalidRef), "groups: invalid BoneRef rejected");
        BoneRef dupB1({"Root", "Hips", "Spine"}, "DifferentName");
        checks.Check(!gp.AddBoneToBodyGroup("Torso", dupB1), "groups: duplicate path identity rejected");
        checks.Check(torsoBones != nullptr && torsoBones->size() == 3, "groups: duplicate did not grow group");
        checks.Check(!gp.AddBoneToBodyGroup("Missing", b1), "groups: add to missing group rejected");

        checks.Check(gp.RemoveBoneFromBodyGroup("Torso", b2), "groups: remove bone2");
        torsoBones = gp.GetBodyGroupBones("Torso");
        checks.Check(torsoBones != nullptr && torsoBones->size() == 2, "groups: size after remove");
        checks.Check((*torsoBones)[0] == b1 && (*torsoBones)[1] == b3, "groups: remaining bones preserved");
        checks.Check(!gp.RemoveBoneFromBodyGroup("Torso", b2), "groups: remove nonexistent bone rejected");
        checks.Check(!gp.RemoveBoneFromBodyGroup("Missing", b1), "groups: remove from missing group rejected");

        // Independence / same bone in two groups
        BoneRef shared({"Root", "Hips", "Spine", "LHand"}, "LHand");
        checks.Check(gp.AddBoneToBodyGroup("LeftArm", shared), "groups: add shared to LeftArm");
        checks.Check(gp.AddBoneToBodyGroup("Hands", shared), "groups: add same bone to Hands");
        const auto* leftArmBones = gp.GetBodyGroupBones("LeftArm");
        const auto* handsBones = gp.GetBodyGroupBones("Hands");
        checks.Check(leftArmBones != nullptr && handsBones != nullptr, "groups: both groups exist");
        checks.Check(leftArmBones->size() == 1 && handsBones->size() == 1, "groups: same bone in two groups");
        checks.Check((*leftArmBones)[0] == (*handsBones)[0], "groups: shared bone identity same");
        checks.Check(gp.RemoveBoneFromBodyGroup("LeftArm", shared), "groups: remove shared from LeftArm only");
        leftArmBones = gp.GetBodyGroupBones("LeftArm");
        handsBones = gp.GetBodyGroupBones("Hands");
        checks.Check(leftArmBones != nullptr && leftArmBones->empty(), "groups: LeftArm now empty");
        checks.Check(handsBones != nullptr && handsBones->size() == 1, "groups: Hands unaffected");

        // Query nonexistent group
        checks.Check(gp.FindBodyGroup("Nope") == nullptr, "groups: Find missing nullptr");
        checks.Check(gp.GetBodyGroupBones("Nope") == nullptr, "groups: GetBones missing nullptr");

        // Semantic associations unaffected by group modifications
        checks.Check(rigProfile.HasSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center), "groups: semantic Pelvis still exists");
        const BoneRef* pelvisNow = rigProfile.GetSemanticBoneRef(SemanticRoles::Pelvis, Laterality::Center);
        checks.Check(pelvisNow != nullptr && *pelvisNow == pelvis2, "groups: semantic Pelvis value unchanged");
        checks.Check(rigProfile.HasSemanticAssociation(toe, Laterality::Left), "groups: semantic custom Toe still exists");

        // --- 08-130 Manual bone classification ---
        checks.Section("Rig - Bone type classification");

        // Types exist and ToString
        checks.Check(ToString(BoneType::Deform) == "Deform", "bonetype: Deform ToString");
        checks.Check(ToString(BoneType::Twist) == "Twist", "bonetype: Twist ToString");
        checks.Check(ToString(BoneType::Corrective) == "Corrective", "bonetype: Corrective ToString");
        checks.Check(ToString(BoneType::Helper) == "Helper", "bonetype: Helper ToString");
        checks.Check(ToString(BoneType::Secondary) == "Secondary", "bonetype: Secondary ToString");
        checks.Check(ToString(BoneType::Control) == "Control", "bonetype: Control ToString");
        checks.Check(ToString(BoneType::Ignored) == "Ignored", "bonetype: Ignored ToString");
        checks.Check(ToString(BoneType::Unclassified) == "Unclassified", "bonetype: Unclassified ToString");
        checks.Check(!IsClassifiedBoneType(BoneType::Unclassified), "bonetype: Unclassified not classified");
        checks.Check(IsClassifiedBoneType(BoneType::Deform), "bonetype: Deform is classified");

        // Synthetic rig
        SkeletonProfile cp("ClassificationProfile");
        cp.CreateBaseBodyGroups();
        BoneRef cSpine({"Root","Hips","Spine"}, "Spine");
        BoneRef cChest({"Root","Hips","Spine","Chest"}, "Chest");
        BoneRef cUpperArm({"Root","Hips","Spine","Chest","LUpperArm"}, "LUpperArm");
        BoneRef cTwist({"Root","Hips","Spine","Chest","LUpperArm","LUpperArm_Twist"}, "Twist");
        BoneRef cCorrective({"Root","Hips","Spine","Chest","LCorrective"}, "Corr");
        BoneRef cHelper({"Root","Hips","Helper"}, "Helper");
        BoneRef cSecondary({"Root","Hips","Spine","Chest","Cape"}, "Cape");
        BoneRef cControl({"Root","Ctrl"}, "Ctrl");
        BoneRef cIgnored({"Root","Hips","OldBone"}, "Old");
        BoneRef cUnk({"Root","Hips","Spine","Unknown"}, "Unknown");
        BoneRef cShared({"Root","Hips","Spine","Chest","LHand"}, "Hand");
        BoneRef cNoGroup({"Root","Hips","Tail"}, "Tail"); // not in any group

        cp.AddBoneToBodyGroup("Torso", cSpine);
        cp.AddBoneToBodyGroup("Torso", cChest);
        cp.AddBoneToBodyGroup("LeftArm", cUpperArm);
        cp.AddBoneToBodyGroup("LeftArm", cTwist);
        cp.AddBoneToBodyGroup("LeftArm", cShared);
        cp.AddBoneToBodyGroup("Hands", cShared); // shared
        cp.AddBoneToBodyGroup("Torso", cCorrective);
        cp.AddBoneToBodyGroup("Torso", cHelper);
        cp.AddBoneToBodyGroup("Accessories", cSecondary);
        cp.AddBoneToBodyGroup("Torso", cControl);
        cp.AddBoneToBodyGroup("Torso", cIgnored);
        cp.AddBoneToBodyGroup("Torso", cUnk);

        // Default unclassified
        checks.Check(cp.GetBoneType(cSpine) == BoneType::Unclassified, "class: default Unclassified");
        checks.Check(!cp.HasExplicitBoneType(cSpine), "class: default no explicit type");

        // Classify all 7 non-unclassified types
        checks.Check(cp.SetBoneType(cSpine, BoneType::Deform), "class: set Deform");
        checks.Check(cp.SetBoneType(cTwist, BoneType::Twist), "class: set Twist");
        checks.Check(cp.SetBoneType(cCorrective, BoneType::Corrective), "class: set Corrective");
        checks.Check(cp.SetBoneType(cHelper, BoneType::Helper), "class: set Helper");
        checks.Check(cp.SetBoneType(cSecondary, BoneType::Secondary), "class: set Secondary");
        checks.Check(cp.SetBoneType(cControl, BoneType::Control), "class: set Control");
        checks.Check(cp.SetBoneType(cIgnored, BoneType::Ignored), "class: set Ignored");
        checks.Check(cp.GetBoneType(cSpine) == BoneType::Deform, "class: get Deform");
        checks.Check(cp.GetBoneType(cTwist) == BoneType::Twist, "class: get Twist");
        checks.Check(cp.GetBoneType(cCorrective) == BoneType::Corrective, "class: get Corrective");
        checks.Check(cp.GetBoneType(cHelper) == BoneType::Helper, "class: get Helper");
        checks.Check(cp.GetBoneType(cSecondary) == BoneType::Secondary, "class: get Secondary");
        checks.Check(cp.GetBoneType(cControl) == BoneType::Control, "class: get Control");
        checks.Check(cp.GetBoneType(cIgnored) == BoneType::Ignored, "class: get Ignored");
        checks.Check(cp.HasExplicitBoneType(cIgnored), "class: explicit type present");

        // Change classification
        checks.Check(cp.SetBoneType(cSpine, BoneType::Helper), "class: change Deform->Helper");
        checks.Check(cp.GetBoneType(cSpine) == BoneType::Helper, "class: changed type read");
        checks.Check(cp.SetBoneType(cSpine, BoneType::Deform), "class: change back to Deform");

        // Reset to Unclassified
        checks.Check(cp.ClearBoneType(cIgnored), "class: ClearBoneType");
        checks.Check(cp.GetBoneType(cIgnored) == BoneType::Unclassified, "class: cleared is Unclassified");
        checks.Check(!cp.HasExplicitBoneType(cIgnored), "class: cleared no explicit type");
        checks.Check(cp.SetBoneType(cControl, BoneType::Unclassified), "class: SetBoneType Unclassified");
        checks.Check(!cp.HasExplicitBoneType(cControl), "class: Unclassified removes explicit entry");
        checks.Check(cp.ClearBoneType(cUnk), "class: clear already-unclassified ok");
        checks.Check(!cp.HasExplicitBoneType(cUnk), "class: still unclassified");

        // Invalid BoneRef rejected
        BoneRef invalid;
        checks.Check(!cp.SetBoneType(invalid, BoneType::Deform), "class: invalid BoneRef rejected");
        checks.Check(cp.GetBoneType(invalid) == BoneType::Unclassified, "class: invalid Get returns Unclassified");
        checks.Check(!cp.HasExplicitBoneType(invalid), "class: invalid HasExplicit false");

        // Classify bone not in any group
        checks.Check(cp.SetBoneType(cNoGroup, BoneType::Secondary), "class: classify bone not in group");
        checks.Check(cp.GetBoneType(cNoGroup) == BoneType::Secondary, "class: no-group bone type set");
        checks.Check(cp.HasExplicitBoneType(cNoGroup), "class: no-group bone explicit");

        // Identity by path
        BoneRef cSpineOtherName({"Root","Hips","Spine"}, "OtherName");
        checks.Check(cp.GetBoneType(cSpineOtherName) == BoneType::Deform, "class: same path different DisplayName same type");
        BoneRef cSpineDiffPath({"Root","Hips","Spine2"}, "Spine");
        cp.SetBoneType(cSpineDiffPath, BoneType::Twist);
        checks.Check(cp.GetBoneType(cSpine) == BoneType::Deform, "class: different path same DisplayName independent");
        checks.Check(cp.GetBoneType(cSpineDiffPath) == BoneType::Twist, "class: different path keeps own type");

        // Shared bone across groups - unique classification
        checks.Check(cp.SetBoneType(cShared, BoneType::Deform), "class: set shared bone type");
        auto laClass = cp.GetBodyGroupBoneClassifications("LeftArm");
        auto handsClass = cp.GetBodyGroupBoneClassifications("Hands");
        bool laSharedDeform = false, handsSharedDeform = false;
        for (const auto& e : laClass) if (e.Bone == cShared && e.Type == BoneType::Deform) laSharedDeform = true;
        for (const auto& e : handsClass) if (e.Bone == cShared && e.Type == BoneType::Deform) handsSharedDeform = true;
        checks.Check(laSharedDeform, "class: shared bone Deform in LeftArm");
        checks.Check(handsSharedDeform, "class: shared bone Deform in Hands");
        checks.Check(cp.SetBoneType(cShared, BoneType::Control), "class: change shared bone type");
        laClass = cp.GetBodyGroupBoneClassifications("LeftArm");
        handsClass = cp.GetBodyGroupBoneClassifications("Hands");
        bool laSharedCtrl = false, handsSharedCtrl = false;
        for (const auto& e : laClass) if (e.Bone == cShared && e.Type == BoneType::Control) laSharedCtrl = true;
        for (const auto& e : handsClass) if (e.Bone == cShared && e.Type == BoneType::Control) handsSharedCtrl = true;
        checks.Check(laSharedCtrl, "class: shared change reflected in LeftArm");
        checks.Check(handsSharedCtrl, "class: shared change reflected in Hands");

        // Group queries
        auto torsoClass = cp.GetBodyGroupBoneClassifications("Torso");
        checks.Check(torsoClass.size() == 7, "class: Torso has 7 bones with classifications reported");
        auto torsoDeform = cp.GetBodyGroupBonesByType("Torso", BoneType::Deform);
        checks.Check(torsoDeform.size() == 1 && torsoDeform[0].Bone == cSpine, "class: Torso filter Deform");
        auto torsoUnclass = cp.GetBodyGroupUnclassifiedBones("Torso");
        // cChest, cCorrective, cHelper, cControl, cIgnored, cUnk? cChest unclassified, cCorrective classified Corrective, cHelper Helper, cControl cleared, cIgnored cleared, cUnk never classified = 4 unclassified
        checks.Check(torsoUnclass.size() == 4, "class: Torso unclassified count");
        bool hasChestUnc = false, hasControlUnc = false, hasIgnoredUnc = false, hasUnkUnc = false;
        for (const auto& b : torsoUnclass) {
            if (b == cChest) hasChestUnc = true;
            if (b == cControl) hasControlUnc = true;
            if (b == cIgnored) hasIgnoredUnc = true;
            if (b == cUnk) hasUnkUnc = true;
        }
        checks.Check(hasChestUnc && hasControlUnc && hasIgnoredUnc && hasUnkUnc, "class: Torso unclassified members");

        // Classify does not change group membership
        const auto* torsoBonesPtr = cp.GetBodyGroupBones("Torso");
        checks.Check(torsoBonesPtr != nullptr && torsoBonesPtr->size() == 7, "class: group membership unchanged after classifications");

        // Nonexistent group
        checks.Check(cp.GetBodyGroupBoneClassifications("Nope").empty(), "class: nonexistent group classifications empty");
        checks.Check(cp.GetBodyGroupBonesByType("Nope", BoneType::Deform).empty(), "class: nonexistent group by type empty");
        checks.Check(cp.GetBodyGroupUnclassifiedBones("Nope").empty(), "class: nonexistent group unclassified empty");

        // Global queries
        auto allClassified = cp.GetAllClassifiedBones();
        // cSpine Deform, cTwist Twist, cCorrective Corrective, cHelper Helper, cSecondary Secondary, cNoGroup Secondary, cSpineDiffPath Twist, cShared Control = 8
        checks.Check(allClassified.size() == 8, "class: all classified count");
        auto allDeform = cp.GetBonesByType(BoneType::Deform);
        checks.Check(allDeform.size() == 1, "class: global Deform count");
        auto allTwist = cp.GetBonesByType(BoneType::Twist);
        checks.Check(allTwist.size() == 2, "class: global Twist count");
        auto allSecondary = cp.GetBonesByType(BoneType::Secondary);
        checks.Check(allSecondary.size() == 2, "class: global Secondary count");
        auto allUnclassified = cp.GetUnclassifiedBones();
        // known unique: torso 7, leftarm 3 (cUpperArm,cTwist,cShared), hands 1 shared, accessories 1 cSecondary, plus cNoGroup classified, plus cSpineDiffPath classified = 12 known unique
        // classified: cSpine,cTwist,cCorrective,cHelper,cSecondary,cNoGroup,cSpineDiffPath,cShared = 8
        // unclassified: cChest,cUpperArm,cControl,cIgnored,cUnk = 5
        checks.Check(allUnclassified.size() == 5, "class: global unclassified count");
        auto allUnclassByType = cp.GetBonesByType(BoneType::Unclassified);
        checks.Check(allUnclassByType.size() == 5, "class: GetBonesByType(Unclassified) count");

        // No duplicates from group membership
        // cShared is in LeftArm and Hands but should appear once in global classified
        int sharedCount = 0;
        for (const auto& e : allClassified) if (e.Bone == cShared) ++sharedCount;
        checks.Check(sharedCount == 1, "class: shared bone not duplicated in global classified");
        int sharedUncCount = 0;
        for (const auto& b : allUnclassified) if (b == cShared) ++sharedUncCount;
        checks.Check(sharedUncCount == 0, "class: classified shared not in unclassified");

        // Regression: semantic/body groups still behave (spot checks)
        checks.Check(rigProfile.HasSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center), "class: regression semantic still ok");
        checks.Check(gp.HasBodyGroup("Torso"), "class: regression groups still ok");
        // --- 08-131 Semantic role assignment direct/inverse ---
        checks.Section("Rig - Semantic role assignment direct/inverse");

        SkeletonProfile ap("AssignmentProfile");
        BoneRef headBone({"Root","Spine","Neck","Head"}, "HeadBone");
        BoneRef lElbow({"Root","Spine","LUpperArm","LElbow"}, "LElbow");
        BoneRef rElbow({"Root","Spine","RUpperArm","RElbow"}, "RElbow");
        BoneRef spine0({"Root","Spine0"}, "Spine0");
        BoneRef spine1({"Root","Spine1"}, "Spine1");
        BoneRef multiRoleBone({"Root","Spine","Chest"}, "Chest");

        // 1-3. Head+Center assign, direct query, inverse query
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Head, Laterality::Center, headBone), "sem131: assign Head+Center");
        const BoneRef* headDirect = ap.GetSemanticBoneRef(SemanticRoles::Head, Laterality::Center);
        checks.Check(headDirect != nullptr && *headDirect == headBone, "sem131: direct query Head+Center");
        auto headKeys = ap.GetSemanticKeysForBone(headBone);
        checks.Check(headKeys.size() == 1, "sem131: inverse query size 1");
        checks.Check(headKeys.size() == 1 && headKeys[0].Role == SemanticRoles::Head && headKeys[0].Lat == Laterality::Center && !headKeys[0].Index.has_value(), "sem131: inverse query Head+Center key");

        // 4. Elbow Left/Right different bones
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Elbow, Laterality::Left, lElbow), "sem131: assign Elbow+Left");
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Elbow, Laterality::Right, rElbow), "sem131: assign Elbow+Right");
        const BoneRef* le = ap.GetSemanticBoneRef(SemanticRoles::Elbow, Laterality::Left);
        const BoneRef* re = ap.GetSemanticBoneRef(SemanticRoles::Elbow, Laterality::Right);
        checks.Check(le != nullptr && *le == lElbow, "sem131: Elbow Left direct");
        checks.Check(re != nullptr && *re == rElbow, "sem131: Elbow Right direct");

        // 5. Same role+side with different indices to different bones
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{0u}, spine0), "sem131: Spine[0] assigned");
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{1u}, spine1), "sem131: Spine[1] assigned");
        const BoneRef* ss0 = ap.GetSemanticBoneRef(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{0u});
        const BoneRef* ss1 = ap.GetSemanticBoneRef(SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{1u});
        checks.Check(ss0 != nullptr && *ss0 == spine0, "sem131: Spine[0] direct");
        checks.Check(ss1 != nullptr && *ss1 == spine1, "sem131: Spine[1] direct");

        // 6-7. Key already occupied by another bone -> fails, original intact
        BoneRef otherHead({"Root","OtherHead"}, "OtherHead");
        checks.Check(!ap.AddSemanticAssociation(SemanticRoles::Head, Laterality::Center, otherHead), "sem131: occupied key rejected");
        const BoneRef* headAfterFail = ap.GetSemanticBoneRef(SemanticRoles::Head, Laterality::Center);
        checks.Check(headAfterFail != nullptr && *headAfterFail == headBone, "sem131: original intact after failed add");
        auto headKeysAfterFail = ap.GetSemanticKeysForBone(headBone);
        checks.Check(headKeysAfterFail.size() == 1, "sem131: inverse intact after failed add");

        // 8. Identical association repeated - consistent behavior (Add rejects duplicate key)
        checks.Check(!ap.AddSemanticAssociation(SemanticRoles::Head, Laterality::Center, headBone), "sem131: identical Add rejected consistently");
        checks.Check(ap.GetSemanticBoneRef(SemanticRoles::Head, Laterality::Center) != nullptr, "sem131: identical Add no corruption");

        // 9. Unassigned role query
        checks.Check(ap.GetSemanticBoneRef(SemanticRoles::Knee, Laterality::Left) == nullptr, "sem131: unassigned direct returns nullptr");
        checks.Check(!ap.HasSemanticAssociation(SemanticRoles::Knee, Laterality::Left), "sem131: unassigned Has false");

        // 10. Bone with no roles
        BoneRef lonely({"Root","Lonely"}, "Lonely");
        auto lonelyKeys = ap.GetSemanticKeysForBone(lonely);
        checks.Check(lonelyKeys.empty(), "sem131: bone with no roles returns empty");
        auto lonelyAssocs = ap.FindSemanticAssociationsByBone(lonely);
        checks.Check(lonelyAssocs.empty(), "sem131: bone with no roles associations empty");

        // 11. Same bone multiple different roles, inverse returns all
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, multiRoleBone), "sem131: multi-role Shoulder+Left");
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Clavicle, Laterality::Left, multiRoleBone), "sem131: multi-role Clavicle+Left");
        auto multiKeys = ap.GetSemanticKeysForBone(multiRoleBone);
        checks.Check(multiKeys.size() == 2, "sem131: inverse returns 2 keys");
        bool hasShoulder = false, hasClavicle = false;
        for (const auto& k : multiKeys) {
            if (k.Role == SemanticRoles::Shoulder && k.Lat == Laterality::Left) hasShoulder = true;
            if (k.Role == SemanticRoles::Clavicle && k.Lat == Laterality::Left) hasClavicle = true;
        }
        checks.Check(hasShoulder && hasClavicle, "sem131: inverse contains both roles");

        // 12. Same DisplayName different paths distinguished
        BoneRef nameA1({"Root","A","Bone"}, "SameName");
        BoneRef nameA2({"Root","B","Bone"}, "SameName");
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Hip, Laterality::Left, nameA1), "sem131: Hip+Left nameA1");
        checks.Check(ap.AddSemanticAssociation(SemanticRoles::Hip, Laterality::Right, nameA2), "sem131: Hip+Right nameA2");
        const BoneRef* hipL = ap.GetSemanticBoneRef(SemanticRoles::Hip, Laterality::Left);
        const BoneRef* hipR = ap.GetSemanticBoneRef(SemanticRoles::Hip, Laterality::Right);
        checks.Check(hipL != nullptr && *hipL == nameA1, "sem131: same DisplayName different path Left");
        checks.Check(hipR != nullptr && *hipR == nameA2, "sem131: same DisplayName different path Right");
        auto keysA1 = ap.GetSemanticKeysForBone(nameA1);
        auto keysA2 = ap.GetSemanticKeysForBone(nameA2);
        checks.Check(keysA1.size() == 1 && keysA1[0].Lat == Laterality::Left, "sem131: inverse distinguishes nameA1");
        checks.Check(keysA2.size() == 1 && keysA2[0].Lat == Laterality::Right, "sem131: inverse distinguishes nameA2");

        // 13. Modification/removal consistency
        // SetSemanticAssociation explicit replace: same key, different bone
        BoneRef newHead({"Root","NewHead"}, "NewHead");
        checks.Check(ap.SetSemanticAssociation(SemanticRoles::Head, Laterality::Center, newHead), "sem131: Set replaces explicitly");
        const BoneRef* headAfterSet = ap.GetSemanticBoneRef(SemanticRoles::Head, Laterality::Center);
        checks.Check(headAfterSet != nullptr && *headAfterSet == newHead, "sem131: Set direct updated");
        checks.Check(ap.GetSemanticKeysForBone(headBone).empty(), "sem131: old bone inverse cleared after Set");
        checks.Check(ap.GetSemanticKeysForBone(newHead).size() == 1, "sem131: new bone inverse updated after Set");
        // Remove
        checks.Check(ap.RemoveSemanticAssociation(SemanticRoles::Elbow, Laterality::Left), "sem131: Remove Elbow+Left");
        checks.Check(ap.GetSemanticBoneRef(SemanticRoles::Elbow, Laterality::Left) == nullptr, "sem131: removed direct empty");
        checks.Check(ap.GetSemanticKeysForBone(lElbow).empty(), "sem131: removed inverse empty");
        checks.Check(!ap.RemoveSemanticAssociation(SemanticRoles::Elbow, Laterality::Left), "sem131: remove missing false");
        // Removing one role from multi-role bone keeps other
        checks.Check(ap.RemoveSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left), "sem131: remove one multi-role");
        auto multiAfterRemove = ap.GetSemanticKeysForBone(multiRoleBone);
        checks.Check(multiAfterRemove.size() == 1 && multiAfterRemove[0].Role == SemanticRoles::Clavicle, "sem131: other role remains");

        // Invalid BoneRef inverse query
        BoneRef invalidBone;
        checks.Check(ap.GetSemanticKeysForBone(invalidBone).empty(), "sem131: invalid bone inverse empty");

        // --- 08-132 Deformation chains ---
        checks.Section("Rig - Deformation chains");

        SkeletonProfile dcp("DeformProfile");
        // Arm: Root->Shoulder->UpperArmHelper->Elbow->Wrist
        BoneRef shoulder({"Root","Shoulder"}, "Shoulder");
        BoneRef upperArmHelper({"Root","Shoulder","UpperArmHelper"}, "UpperArmHelper");
        BoneRef elbow({"Root","Shoulder","UpperArmHelper","Elbow"}, "Elbow");
        BoneRef wrist({"Root","Shoulder","UpperArmHelper","Elbow","Wrist"}, "Wrist");
        // Leg: Root->Hip->ThighHelper->Knee->Ankle
        BoneRef hip({"Root","Hip"}, "Hip");
        BoneRef thighHelper({"Root","Hip","ThighHelper"}, "ThighHelper");
        BoneRef knee({"Root","Hip","ThighHelper","Knee"}, "Knee");
        BoneRef ankle({"Root","Hip","ThighHelper","Knee","Ankle"}, "Ankle");

        // Direct-path auxiliaries
        BoneRef armTwist({"Root","Shoulder","UpperArmHelper"}, "ArmTwistAux"); // on Shoulder->Elbow path
        BoneRef forearmCorrective({"Root","Shoulder","UpperArmHelper","Elbow","ForearmCorrective"}, "ForearmCorrective"); // on Elbow->Wrist path
        BoneRef forearmTwist({"Root","Shoulder","UpperArmHelper","Elbow","ForearmTwist"}, "ForearmTwist"); // on Elbow->Wrist path
        // Need ForearmTwist/Corrective to be ancestors of Wrist? Wrist is {Root,Shoulder,UpperArmHelper,Elbow,Wrist}
        // So aux must be prefix of Wrist and descendant of Elbow: {Root,Shoulder,UpperArmHelper,Elbow,X} where X is prefix of Wrist => X must be ... no, wait: Wrist path = [Root,Shoulder,UpperArmHelper,Elbow,Wrist]. A strict ancestor of Wrist on that path would be [Root,Shoulder,UpperArmHelper,Elbow] which is Elbow itself - not strict descendant. There is no intermediate node between Elbow and Wrist in this hierarchy. That means no direct-path aux possible on that segment.
        // Adjust hierarchy: Elbow -> ForearmMid -> Wrist
        BoneRef forearmMid({"Root","Shoulder","UpperArmHelper","Elbow","ForearmMid"}, "ForearmMid");
        BoneRef wrist2({"Root","Shoulder","UpperArmHelper","Elbow","ForearmMid","Wrist"}, "Wrist2");
        BoneRef forearmTwistOk({"Root","Shoulder","UpperArmHelper","Elbow","ForearmMid"}, "ForearmTwistOk"); // on Elbow->Wrist2 path
        BoneRef legTwist({"Root","Hip","ThighHelper"}, "LegTwist"); // on Hip->Knee path
        BoneRef shinCorrective({"Root","Hip","ThighHelper","Knee","ShinMid"}, "ShinCorrective"); // on Knee->Ankle2 path

        // We'll use adjusted hierarchies for tests
        BoneRef wristA({"Root","Shoulder","UpperArmHelper","Elbow","ForearmMid","Wrist"}, "Wrist");
        BoneRef ankleA({"Root","Hip","ThighHelper","Knee","ShinMid","Ankle"}, "Ankle");

        // Classify auxiliaries explicitly
        checks.Check(dcp.SetBoneType(armTwist, BoneType::Twist), "chain: classify armTwist");
        checks.Check(dcp.SetBoneType(forearmTwistOk, BoneType::Twist), "chain: classify forearmTwist");
        checks.Check(dcp.SetBoneType(legTwist, BoneType::Twist), "chain: classify legTwist");
        checks.Check(dcp.SetBoneType(shinCorrective, BoneType::Corrective), "chain: classify shinCorrective");

        // 1. Valid arm chain
        DeformationChain arm;
        arm.Id = "arm.left";
        arm.Name = "Left Arm";
        arm.MainBones = {shoulder, elbow, wristA};
        checks.Check(dcp.AddDeformationChain(arm), "chain: add valid arm chain");

        // 2. Valid leg chain
        DeformationChain leg;
        leg.Id = "leg.left";
        leg.Name = "Left Leg";
        leg.MainBones = {hip, knee, ankleA};
        checks.Check(dcp.AddDeformationChain(leg), "chain: add valid leg chain");

        // 3. Query main bones in order
        const DeformationChain* armQ = dcp.GetDeformationChain("arm.left");
        checks.Check(armQ != nullptr, "chain: arm exists");
        checks.Check(armQ != nullptr && armQ->MainBones.size() == 3, "chain: arm 3 main bones");
        checks.Check(armQ != nullptr && armQ->MainBones[0] == shoulder && armQ->MainBones[1] == elbow && armQ->MainBones[2] == wristA, "chain: arm main bone order");

        // 4. Segments between consecutive main bones
        checks.Check(armQ != nullptr && armQ->Segments.size() == 2, "chain: arm 2 segments");
        checks.Check(armQ != nullptr && armQ->Segments[0].StartBone == shoulder && armQ->Segments[0].EndBone == elbow, "chain: arm seg0");
        checks.Check(armQ != nullptr && armQ->Segments[1].StartBone == elbow && armQ->Segments[1].EndBone == wristA, "chain: arm seg1");

        // 5. Associate Twist auxiliaries
        checks.Check(dcp.AddAuxiliaryToDeformationChainSegment("arm.left", 0, {armTwist, BoneType::Twist, 1.0f}), "chain: add arm twist seg0");
        checks.Check(dcp.AddAuxiliaryToDeformationChainSegment("leg.left", 0, {legTwist, BoneType::Twist, 1.0f}), "chain: add leg twist seg0");

        // 6. Associate Corrective auxiliaries
        checks.Check(dcp.AddAuxiliaryToDeformationChainSegment("leg.left", 1, {shinCorrective, BoneType::Corrective, 1.0f}), "chain: add leg corrective seg1");

        // 7. Recover auxiliaries and weights
        const auto* armSegs = dcp.GetDeformationChainSegments("arm.left");
        checks.Check(armSegs != nullptr && (*armSegs)[0].Auxiliaries.size() == 1, "chain: arm seg0 aux count");
        checks.Check(armSegs != nullptr && (*armSegs)[0].Auxiliaries[0].Bone == armTwist, "chain: arm seg0 aux bone");
        checks.Check(armSegs != nullptr && (*armSegs)[0].Auxiliaries[0].Type == BoneType::Twist, "chain: arm seg0 aux type");
        checks.Check(armSegs != nullptr && (*armSegs)[0].Auxiliaries[0].Weight == 1.0f, "chain: arm seg0 aux weight");

        // 8. Intermediate nodes not included in main chain accepted
        // armTwist/upperArmHelper is between Shoulder and Elbow but not a main bone - chain is valid. Already added.
        checks.Check(dcp.HasDeformationChain("arm.left"), "chain: intermediate nodes allowed");

        // 9. Reject <2 main bones
        DeformationChain tooShort; tooShort.Id="short"; tooShort.Name="Short"; tooShort.MainBones={shoulder};
        checks.Check(!dcp.AddDeformationChain(tooShort), "chain: reject <2 main bones");
        DeformationChain emptyChain; emptyChain.Id="empty"; emptyChain.Name="Empty";
        checks.Check(!dcp.AddDeformationChain(emptyChain), "chain: reject empty main bones");

        // 10. Reject invalid main bone
        DeformationChain badMain; badMain.Id="badmain"; badMain.Name="Bad"; badMain.MainBones={shoulder, BoneRef{}};
        checks.Check(!dcp.AddDeformationChain(badMain), "chain: reject invalid main bone");

        // 11. Reject duplicate main bones
        DeformationChain dupMain; dupMain.Id="dupmain"; dupMain.Name="Dup"; dupMain.MainBones={shoulder, elbow, shoulder};
        checks.Check(!dcp.AddDeformationChain(dupMain), "chain: reject duplicate main bones");

        // 12. Reject order contrary to hierarchy
        DeformationChain rev; rev.Id="rev"; rev.Name="Rev"; rev.MainBones={elbow, shoulder, wristA};
        checks.Check(!dcp.AddDeformationChain(rev), "chain: reject reverse hierarchy order");

        // 13. Reject incompatible branches
        BoneRef leftLegBone({"Root","Hip","ThighHelper","Knee"}, "KneeOther");
        DeformationChain branchMix; branchMix.Id="mix"; branchMix.Name="Mix"; branchMix.MainBones={shoulder, leftLegBone, wristA};
        checks.Check(!dcp.AddDeformationChain(branchMix), "chain: reject incompatible branches");

        // 14. Reject aux without explicit classification
        DeformationChain leg2; leg2.Id="leg2"; leg2.Name="Leg2"; leg2.MainBones={hip,knee,ankleA};
        checks.Check(dcp.AddDeformationChain(leg2), "chain: add leg2 for aux tests");
        BoneRef hip2({"Root2","Hip"}, "Hip2");
        BoneRef thighMid({"Root2","Hip","ThighMid"}, "ThighMid");
        BoneRef knee2({"Root2","Hip","ThighMid","Knee"}, "Knee2");
        DeformationChain leg3; leg3.Id="leg3"; leg3.Name="Leg3"; leg3.MainBones={hip2,knee2};
        checks.Check(dcp.AddDeformationChain(leg3), "chain: add leg3");
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, 1.0f}), "chain: reject aux without explicit classification");

        // 15. Reject aux with incompatible classification
        dcp.SetBoneType(thighMid, BoneType::Deform);
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, 1.0f}), "chain: reject Deform as Twist aux");
        dcp.SetBoneType(thighMid, BoneType::Helper);
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, 1.0f}), "chain: reject Helper as aux");
        dcp.SetBoneType(thighMid, BoneType::Twist);
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Corrective, 1.0f}), "chain: reject Twist classified as Corrective aux type");

        // 16. Reject aux outside valid segment branch
        BoneRef offBranch({"Root2","Hip","OtherBranch","ThighMid"}, "OffBranch");
        dcp.SetBoneType(offBranch, BoneType::Twist);
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {offBranch, BoneType::Twist, 1.0f}), "chain: reject aux outside segment branch");
        // Aux not on direct path to end (sibling/descendant not ancestor of end)
        BoneRef notOnDirect({"Root2","Hip","ThighMid","Side"}, "Side");
        dcp.SetBoneType(notOnDirect, BoneType::Twist);
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {notOnDirect, BoneType::Twist, 1.0f}), "chain: reject aux not on direct path");

        // 17. Reject bad weights
        dcp.SetBoneType(thighMid, BoneType::Twist); // ensure valid type
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, -0.1f}), "chain: reject negative weight");
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, 1.1f}), "chain: reject weight > 1");
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, std::numeric_limits<float>::quiet_NaN()}), "chain: reject NaN weight");
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, std::numeric_limits<float>::infinity()}), "chain: reject infinite weight");

        // 18. Reject sum not matching tolerance
        checks.Check(!dcp.AddAuxiliaryToDeformationChainSegment("leg3", 0, {thighMid, BoneType::Twist, 0.5f}), "chain: reject sum != 1");

        // 19. Failed operation does not modify profile
        const auto* leg3Segs = dcp.GetDeformationChainSegments("leg3");
        checks.Check(leg3Segs != nullptr && (*leg3Segs)[0].Auxiliaries.empty(), "chain: failed ops did not mutate");

        // 20. Duplicate IDs and removal
        DeformationChain dupId; dupId.Id="arm.left"; dupId.Name="Dup"; dupId.MainBones={shoulder,elbow};
        checks.Check(!dcp.AddDeformationChain(dupId), "chain: duplicate id rejected");
        checks.Check(dcp.HasDeformationChain("leg2"), "chain: leg2 exists before remove");
        checks.Check(dcp.RemoveDeformationChain("leg2"), "chain: remove leg2");
        checks.Check(!dcp.HasDeformationChain("leg2"), "chain: leg2 removed");
        checks.Check(!dcp.RemoveDeformationChain("leg2"), "chain: remove missing false");

        // Regression spot checks
        checks.Check(rigProfile.HasSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center), "chain: regression semantic still ok");
        checks.Check(gp.HasBodyGroup("Torso"), "chain: regression body groups still ok");
        checks.Check(cp.GetBoneType(BoneRef({"Root","Hips","Spine"}, "Spine")) == BoneType::Deform, "chain: regression bone type still ok");

        // --- 08-133 Auxiliary bone classification ---
        checks.Section("Rig - Auxiliary bone classification");

        SkeletonProfile axp("AuxProfile");
        axp.CreateBaseBodyGroups();
        // Bones
        BoneRef axTwist({"Root","Arm","Twist"}, "Twist");
        BoneRef axCorrective({"Root","Arm","Corrective"}, "Corrective");
        BoneRef axHair({"Root","Head","Hair"}, "Hair");
        BoneRef axClothing({"Root","Torso","Cloth"}, "Cloth");
        BoneRef axCape({"Root","Torso","Cape"}, "Cape");
        BoneRef axTail({"Root","Hips","Tail"}, "Tail");
        BoneRef axAccessory({"Root","Head","Acc"}, "Acc");
        BoneRef axRefTarget({"Root","Arm","UpperArm"}, "UpperArm");
        BoneRef axRefTarget2({"Root","Arm","LowerArm"}, "LowerArm");

        // Needed for Twist/Corrective compatibility
        checks.Check(axp.SetBoneType(axTwist, BoneType::Twist), "aux: set BoneType Twist");
        checks.Check(axp.SetBoneType(axCorrective, BoneType::Corrective), "aux: set BoneType Corrective");

        // 1-3,4. Register all subtypes and recover
        checks.Check(axp.RegisterAuxiliaryBone(axTwist, AuxiliaryBoneType::Twist), "aux: register Twist");
        checks.Check(axp.RegisterAuxiliaryBone(axCorrective, AuxiliaryBoneType::Corrective), "aux: register Corrective");
        checks.Check(axp.RegisterAuxiliaryBone(axHair, AuxiliaryBoneType::Hair), "aux: register Hair");
        checks.Check(axp.RegisterAuxiliaryBone(axClothing, AuxiliaryBoneType::Clothing), "aux: register Clothing");
        checks.Check(axp.RegisterAuxiliaryBone(axCape, AuxiliaryBoneType::Cape), "aux: register Cape");
        checks.Check(axp.RegisterAuxiliaryBone(axTail, AuxiliaryBoneType::Tail), "aux: register Tail");
        checks.Check(axp.RegisterAuxiliaryBone(axAccessory, AuxiliaryBoneType::Accessory), "aux: register Accessory");
        const auto* axCTwist = axp.GetAuxiliaryBoneClassification(axTwist);
        const auto* axCCorr = axp.GetAuxiliaryBoneClassification(axCorrective);
        const auto* axCHair = axp.GetAuxiliaryBoneClassification(axHair);
        const auto* axCCloth = axp.GetAuxiliaryBoneClassification(axClothing);
        const auto* axCCape = axp.GetAuxiliaryBoneClassification(axCape);
        const auto* axCTail = axp.GetAuxiliaryBoneClassification(axTail);
        const auto* axCAcc = axp.GetAuxiliaryBoneClassification(axAccessory);
        checks.Check(axCTwist && axCTwist->Type == AuxiliaryBoneType::Twist, "aux: Twist type recovered");
        checks.Check(axCCorr && axCCorr->Type == AuxiliaryBoneType::Corrective, "aux: Corrective type recovered");
        checks.Check(axCHair && axCHair->Type == AuxiliaryBoneType::Hair, "aux: Hair type recovered");
        checks.Check(axCCloth && axCCloth->Type == AuxiliaryBoneType::Clothing, "aux: Clothing type recovered");
        checks.Check(axCCape && axCCape->Type == AuxiliaryBoneType::Cape, "aux: Cape type recovered");
        checks.Check(axCTail && axCTail->Type == AuxiliaryBoneType::Tail, "aux: Tail type recovered");
        checks.Check(axCAcc && axCAcc->Type == AuxiliaryBoneType::Accessory, "aux: Accessory type recovered");

        // 5. Reference by BoneRef
        checks.Check(axp.SetAuxiliaryBoneReference(axHair, AuxiliaryBoneReference{axRefTarget}), "aux: set BoneRef reference");
        const auto* cHairRef = axp.GetAuxiliaryBoneClassification(axHair);
        checks.Check(cHairRef && cHairRef->Reference.has_value() && std::holds_alternative<BoneRef>(*cHairRef->Reference), "aux: BoneRef reference stored");
        checks.Check(cHairRef && std::get<BoneRef>(*cHairRef->Reference) == axRefTarget, "aux: BoneRef reference value");

        // 6. Reference by SemanticRoleKey
        SemanticRoleKey shoulderKey{SemanticRoles::Shoulder, Laterality::Left, std::nullopt};
        checks.Check(axp.SetAuxiliaryBoneReference(axClothing, AuxiliaryBoneReference{shoulderKey}), "aux: set SemanticRoleKey reference");
        const auto* cClothRef = axp.GetAuxiliaryBoneClassification(axClothing);
        checks.Check(cClothRef && cClothRef->Reference.has_value() && std::holds_alternative<SemanticRoleKey>(*cClothRef->Reference), "aux: SemanticRoleKey reference stored");
        checks.Check(cClothRef && std::get<SemanticRoleKey>(*cClothRef->Reference) == shoulderKey, "aux: SemanticRoleKey reference value");

        // 7. Same display name different paths distinguished
        BoneRef nameX1({"Root","A","Bone"}, "SameName");
        BoneRef nameX2({"Root","B","Bone"}, "SameName");
        axp.AddBoneRef(nameX1);
        checks.Check(axp.SetAuxiliaryBoneReference(axCape, AuxiliaryBoneReference{nameX1}), "aux: ref to nameX1");
        const auto* cCapeRef = axp.GetAuxiliaryBoneClassification(axCape);
        checks.Check(cCapeRef && std::holds_alternative<BoneRef>(*cCapeRef->Reference) && std::get<BoneRef>(*cCapeRef->Reference) == nameX1, "aux: ref nameX1 resolved to path");
        checks.Check(!(std::get<BoneRef>(*cCapeRef->Reference) == nameX2), "aux: same DisplayName different path distinguished");

        // 8. Change reference
        checks.Check(axp.SetAuxiliaryBoneReference(axHair, AuxiliaryBoneReference{axRefTarget2}), "aux: change reference");
        const auto* cHairRef2 = axp.GetAuxiliaryBoneClassification(axHair);
        checks.Check(cHairRef2 && std::get<BoneRef>(*cHairRef2->Reference) == axRefTarget2, "aux: changed reference value");

        // 9. Remove reference
        checks.Check(axp.ClearAuxiliaryBoneReference(axHair), "aux: clear reference");
        const auto* cHairNoRef = axp.GetAuxiliaryBoneClassification(axHair);
        checks.Check(cHairNoRef && !cHairNoRef->Reference.has_value(), "aux: reference removed");

        // 10. Register auxiliary without reference
        BoneRef axNoRef({"Root","Tail","NoRef"}, "NoRef");
        checks.Check(axp.RegisterAuxiliaryBone(axNoRef, AuxiliaryBoneType::Tail), "aux: register without reference");
        const auto* cNoRef = axp.GetAuxiliaryBoneClassification(axNoRef);
        checks.Check(cNoRef && !cNoRef->Reference.has_value(), "aux: no reference stored");

        // 11-12. Warning for missing reference, classification preserved
        auto diags = axp.GetAuxiliaryReferenceDiagnostics();
        bool noRefWarn = false;
        for (const auto& d : diags) {
            if (d.Bone == axNoRef && d.Reason == AuxiliaryReferenceDiagnosticReason::MissingReference && d.Type == AuxiliaryBoneType::Tail) noRefWarn = true;
        }
        checks.Check(noRefWarn, "aux: missing reference warning");
        checks.Check(axp.HasAuxiliaryBoneClassification(axNoRef), "aux: classification preserved without reference");
        checks.Check(cNoRef && cNoRef->Type == AuxiliaryBoneType::Tail, "aux: subtype preserved without reference");

        // 13. Missing vs unresolvable
        // axClothing has SemanticRoleKey reference to Shoulder+Left, but no semantic association exists in axp - unresolvable
        bool clothUnres = false;
        for (const auto& d : diags) {
            if (d.Bone == axClothing && d.Reason == AuxiliaryReferenceDiagnosticReason::UnresolvableReference) clothUnres = true;
        }
        checks.Check(clothUnres, "aux: unresolvable semantic reference diagnostic");
        bool clothMissing = false;
        for (const auto& d : diags) {
            if (d.Bone == axClothing && d.Reason == AuxiliaryReferenceDiagnosticReason::MissingReference) clothMissing = true;
        }
        checks.Check(!clothMissing, "aux: unresolvable not reported as missing");
        // Now resolve it
        axp.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Left, axRefTarget);
        auto diags2 = axp.GetAuxiliaryReferenceDiagnostics();
        bool clothUnres2 = false;
        for (const auto& d : diags2) if (d.Bone == axClothing && d.Reason == AuxiliaryReferenceDiagnosticReason::UnresolvableReference) clothUnres2 = true;
        checks.Check(!clothUnres2, "aux: resolved semantic reference no longer unresolvable");

        // 14. Secondary group existing
        checks.Check(axp.SetAuxiliaryBoneSecondaryGroup(axHair, std::string("Head")), "aux: set secondary group");
        const auto* cHairGrp = axp.GetAuxiliaryBoneClassification(axHair);
        checks.Check(cHairGrp && cHairGrp->SecondaryGroupId.has_value() && *cHairGrp->SecondaryGroupId == "Head", "aux: secondary group stored");

        // 15. Reject nonexistent group
        checks.Check(!axp.SetAuxiliaryBoneSecondaryGroup(axHair, std::string("NoSuchGroup")), "aux: nonexistent group rejected");
        const auto* cHairGrp2 = axp.GetAuxiliaryBoneClassification(axHair);
        checks.Check(cHairGrp2 && cHairGrp2->SecondaryGroupId.has_value() && *cHairGrp2->SecondaryGroupId == "Head", "aux: group unchanged after reject");

        // 16. Query by subtype
        auto twists = axp.GetAuxiliaryBonesByType(AuxiliaryBoneType::Twist);
        checks.Check(twists.size() == 1 && twists[0]->Bone == axTwist, "aux: query by subtype Twist");
        auto hairs = axp.GetAuxiliaryBonesByType(AuxiliaryBoneType::Hair);
        checks.Check(hairs.size() == 1 && hairs[0]->Bone == axHair, "aux: query by subtype Hair");

        // 17. Query by secondary group
        axp.SetAuxiliaryBoneSecondaryGroup(axCape, std::string("Head"));
        auto headAux = axp.GetAuxiliaryBonesBySecondaryGroup("Head");
        checks.Check(headAux.size() == 2, "aux: query by secondary group count");
        bool hasHairG=false, hasCapeG=false;
        for (const auto* a : headAux) { if (a->Bone == axHair) hasHairG=true; if (a->Bone == axCape) hasCapeG=true; }
        checks.Check(hasHairG && hasCapeG, "aux: query by secondary group members");

        // 18. Reject duplicate registration same BoneRef
        checks.Check(!axp.RegisterAuxiliaryBone(axHair, AuxiliaryBoneType::Clothing), "aux: duplicate BoneRef rejected");
        checks.Check(axp.GetAuxiliaryBoneClassification(axHair)->Type == AuxiliaryBoneType::Hair, "aux: duplicate did not overwrite");

        // 19. Failed operation does not modify profile
        const std::size_t auxCountBefore = axp.GetAllAuxiliaryBoneClassifications().size();
        checks.Check(!axp.RegisterAuxiliaryBone(BoneRef{}, AuxiliaryBoneType::Hair), "aux: invalid bone rejected");
        checks.Check(!axp.SetAuxiliaryBoneReference(axHair, AuxiliaryBoneReference{BoneRef{}}), "aux: invalid BoneRef reference rejected");
        checks.Check(!axp.SetAuxiliaryBoneReference(axHair, AuxiliaryBoneReference{SemanticRoleKey{SemanticRole{}, Laterality::Center}}), "aux: invalid SemanticRoleKey reference rejected");
        checks.Check(axp.GetAllAuxiliaryBoneClassifications().size() == auxCountBefore, "aux: failed ops did not mutate count");
        checks.Check(axp.GetAuxiliaryBoneClassification(axHair)->Type == AuxiliaryBoneType::Hair, "aux: failed ops did not mutate");

        // 20. Twist/Corrective compatibility with BoneType
        BoneRef axTwistBad({"Root","BadTwist"}, "BadTwist");
        checks.Check(!axp.RegisterAuxiliaryBone(axTwistBad, AuxiliaryBoneType::Twist), "aux: Twist aux requires BoneType::Twist");
        axp.SetBoneType(axTwistBad, BoneType::Deform);
        checks.Check(!axp.RegisterAuxiliaryBone(axTwistBad, AuxiliaryBoneType::Twist), "aux: Twist aux incompatible with Deform");
        axp.SetBoneType(axTwistBad, BoneType::Twist);
        checks.Check(axp.RegisterAuxiliaryBone(axTwistBad, AuxiliaryBoneType::Twist), "aux: Twist aux ok with BoneType::Twist");
        BoneRef axCorrBad({"Root","BadCorr"}, "BadCorr");
        checks.Check(!axp.RegisterAuxiliaryBone(axCorrBad, AuxiliaryBoneType::Corrective), "aux: Corrective aux requires BoneType::Corrective");
        axp.SetBoneType(axCorrBad, BoneType::Corrective);
        checks.Check(axp.RegisterAuxiliaryBone(axCorrBad, AuxiliaryBoneType::Corrective), "aux: Corrective aux ok with BoneType::Corrective");
        // Changing subtype also checks
        checks.Check(!axp.SetAuxiliaryBoneType(axTwistBad, AuxiliaryBoneType::Corrective), "aux: cannot change Twist->Corrective without BoneType::Corrective");

        // 21. Other subtypes do not auto-modify BoneType
        BoneRef axHair2({"Root","Hair2"}, "Hair2");
        checks.Check(!axp.HasExplicitBoneType(axHair2), "aux: Hair2 no explicit BoneType before");
        checks.Check(axp.RegisterAuxiliaryBone(axHair2, AuxiliaryBoneType::Hair), "aux: register Hair2");
        checks.Check(!axp.HasExplicitBoneType(axHair2), "aux: Hair2 no auto BoneType");
        checks.Check(axp.GetBoneType(axHair2) == BoneType::Unclassified, "aux: Hair2 remains Unclassified");
        checks.Check(axp.SetAuxiliaryBoneType(axHair2, AuxiliaryBoneType::Clothing), "aux: change Hair2 to Clothing");
        checks.Check(axp.GetBoneType(axHair2) == BoneType::Unclassified, "aux: Clothing does not auto-set BoneType");

        // 22. Existing deformation chains and semantic associations still work
        checks.Check(dcp.HasDeformationChain("arm.left"), "aux: regression deformation chain still exists");
        const auto* armChainReg = dcp.GetDeformationChain("arm.left");
        checks.Check(armChainReg != nullptr && armChainReg->MainBones.size() == 3, "aux: regression deformation chain intact");
        checks.Check(ap.GetSemanticBoneRef(SemanticRoles::Head, Laterality::Center) != nullptr, "aux: regression semantic association still exists");

        // --- 08-134 SkeletonProfile validation ---
        checks.Section("Rig - SkeletonProfile validation");

        auto makeValidProfile = [&]() {
            SkeletonProfile vp("ValidProfile");
            vp.CreateBaseBodyGroups();
            BoneRef v_root({"Root"}, "Root");
            BoneRef v_hips({"Root","Hips"}, "Hips");
            BoneRef v_spine({"Root","Hips","Spine"}, "Spine");
            BoneRef v_chest({"Root","Hips","Spine","Chest"}, "Chest");
            BoneRef v_neck({"Root","Hips","Spine","Chest","Neck"}, "Neck");
            BoneRef v_head({"Root","Hips","Spine","Chest","Neck","Head"}, "Head");
            BoneRef v_lshoulder({"Root","Hips","Spine","Chest","LShoulder"}, "LShoulder");
            BoneRef v_armTwist({"Root","Hips","Spine","Chest","LShoulder","ArmTwist"}, "ArmTwist");
            BoneRef v_lelbow({"Root","Hips","Spine","Chest","LShoulder","ArmTwist","LElbow"}, "LElbow");
            BoneRef v_lwrist({"Root","Hips","Spine","Chest","LShoulder","ArmTwist","LElbow","LWrist"}, "LWrist");
            BoneRef v_auxHair({"Root","Hips","Spine","Chest","Neck","Head","Hair"}, "Hair");

            vp.AddBoneToBodyGroup("Torso", v_hips);
            vp.AddBoneToBodyGroup("Torso", v_spine);
            vp.AddBoneToBodyGroup("Torso", v_chest);
            vp.AddBoneToBodyGroup("Head", v_neck);
            vp.AddBoneToBodyGroup("Head", v_head);
            vp.AddBoneToBodyGroup("LeftArm", v_lshoulder);
            vp.AddBoneToBodyGroup("LeftArm", v_lelbow);
            vp.AddBoneToBodyGroup("LeftArm", v_lwrist);
            vp.AddBoneToBodyGroup("LeftArm", v_armTwist);
            vp.AddBoneToBodyGroup("Head", v_auxHair);

            // Required semantic roles (configured externally)
            vp.AddSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center, v_hips);
            vp.AddSemanticAssociation(SemanticRoles::Head, Laterality::Center, v_head);

            // Explicit classifications for all known bones to avoid unclassified warnings
            for (const BoneRef& b : vp.GetKnownUniqueBoneRefs())
                vp.SetBoneType(b, BoneType::Deform);
            vp.SetBoneType(v_armTwist, BoneType::Twist); // matches aux twist

            // Valid deformation chain
            DeformationChain v_chain;
            v_chain.Id = "arm"; v_chain.Name = "Arm";
            v_chain.MainBones = {v_lshoulder, v_lelbow, v_lwrist};
            vp.AddDeformationChain(v_chain);
            vp.AddAuxiliaryToDeformationChainSegment("arm", 0, {v_armTwist, BoneType::Twist, 1.0f});

            // Auxiliary with valid reference
            vp.RegisterAuxiliaryBone(v_auxHair, AuxiliaryBoneType::Hair, AuxiliaryBoneReference{v_head}, std::string("Head"));

            return vp;
        };

        SkeletonProfileValidationConfig v_cfg;
        v_cfg.RequiredSemanticRoles = {
            SemanticRoleKey{SemanticRoles::Pelvis, Laterality::Center},
            SemanticRoleKey{SemanticRoles::Head, Laterality::Center}
        };
        SkeletonProfileValidator v_validator;

        // Correct profile: zero errors
        SkeletonProfile v_ok = makeValidProfile();
        ValidationResult v_okRes = v_validator.Validate(v_ok, v_cfg);
        checks.Check(!v_okRes.HasErrors(), "val: correct profile no errors");
        checks.Check(v_okRes.IsValid(), "val: correct profile valid");
        checks.Check(v_okRes.ErrorCount() == 0, "val: correct profile error count 0");
        // no deliberate warnings in correct profile
        checks.Check(v_okRes.WarningCount() == 0, "val: correct profile no warnings");

        // Warnings-only profile is valid
        SkeletonProfile v_warnOnly = makeValidProfile();
        BoneRef v_unclass({"Root","Hips","Spine","Chest","Neck","Head","Extra"}, "Extra");
        v_warnOnly.AddBoneToBodyGroup("Head", v_unclass); // known, no BoneType -> warning
        ValidationResult v_warnRes = v_validator.Validate(v_warnOnly, v_cfg);
        checks.Check(!v_warnRes.HasErrors(), "val: warnings-only has no errors");
        checks.Check(v_warnRes.HasWarnings(), "val: warnings-only has warnings");
        checks.Check(v_warnRes.IsValid(), "val: warnings-only is valid");

        // Error profile invalid
        SkeletonProfile v_errOnly = makeValidProfile();
        v_errOnly.RemoveSemanticAssociation(SemanticRoles::Head, Laterality::Center);
        ValidationResult v_errRes = v_validator.Validate(v_errOnly, v_cfg);
        checks.Check(v_errRes.HasErrors(), "val: error profile has errors");
        checks.Check(!v_errRes.IsValid(), "val: error profile invalid");

        // 1. Missing required role - Error identifies role+laterality
        {
            SkeletonProfile p = makeValidProfile();
            p.RemoveSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center);
            ValidationResult r = v_validator.Validate(p, v_cfg);
            bool found = false;
            for (const auto& d : r.GetDiagnostics()) {
                if (d.Code == ValidationCode::RequiredSemanticRoleMissing && d.RoleKey.has_value() &&
                    d.RoleKey->Role == SemanticRoles::Pelvis && d.RoleKey->Lat == Laterality::Center) found = true;
            }
            checks.Check(found, "val: missing required role error with role+laterality");
            checks.Check(!r.IsValid(), "val: missing required role invalidates");
        }

        // 2. Duplicate association - Error identifies key
        // APIs prevent duplicates; public vector is existing model storage (no new mutator added).
        {
            SkeletonProfile p = makeValidProfile();
            const SemanticBoneAssociation* existing = p.FindSemanticAssociation(SemanticRoles::Head, Laterality::Center);
            checks.Check(existing != nullptr, "val: duplicate setup has Head");
            if (existing != nullptr) {
                p.SemanticAssociations.push_back(*existing); // direct field insertion for validation test
            }
            ValidationResult r = v_validator.Validate(p, v_cfg);
            bool found = false;
            for (const auto& d : r.GetDiagnostics()) {
                if (d.Code == ValidationCode::DuplicateSemanticRoleKey && d.RoleKey.has_value() && d.RoleKey->Role == SemanticRoles::Head) found = true;
            }
            checks.Check(found, "val: duplicate semantic key error");
        }

        // 3. Bone inexistente / unresolvable - Error identifies path and structure
        {
            SkeletonProfile p = makeValidProfile();
            BoneRef ghost({"Root","Ghost","Bone"}, "Ghost");
            // Auxiliary BoneRef reference to unknown bone -> UnresolvableBoneReference (4.3) and/or AuxiliaryUnresolvableReference (4.5)
            BoneRef v_auxRef({"Root","Hips","Spine","Chest","Neck","Head","HairRef"}, "HairRef");
            p.SetBoneType(v_auxRef, BoneType::Unclassified); // no explicit, but just to have it
            p.RegisterAuxiliaryBone(v_auxRef, AuxiliaryBoneType::Hair, AuxiliaryBoneReference{ghost}, std::string("Head"));
            // classify to avoid extra noise? HairRef has no explicit BoneType -> will get unclassified warning; that's ok
            ValidationResult r = v_validator.Validate(p, v_cfg);
            bool foundUnres = false;
            for (const auto& d : r.GetDiagnostics()) {
                if ((d.Code == ValidationCode::UnresolvableBoneReference || d.Code == ValidationCode::AuxiliaryUnresolvableReference) &&
                    d.Bone.has_value() && (d.Bone->ToPathString() == ghost.ToPathString() || (d.Message.find("Ghost/Bone") != std::string::npos) || (d.Message.find("Root/Ghost/Bone") != std::string::npos))) foundUnres = true;
                if (d.Code == ValidationCode::AuxiliaryUnresolvableReference && d.Message.find("HairRef") != std::string::npos) foundUnres = true;
            }
            checks.Check(foundUnres, "val: unresolvable bone reference error identifies path/structure");
        }

        // 4. Broken chain - Error identifies chain and problem
        {
            SkeletonProfile p = makeValidProfile();
            DeformationChain bad;
            bad.Id = "broken"; bad.Name = "Broken";
            bad.MainBones = { BoneRef({"Root","Hips","Spine","Chest","LShoulder"}, "LShoulder"), BoneRef({"Root","Hips"}, "Hips") }; // reversed hierarchy
            bad.Segments = { {bad.MainBones[0], bad.MainBones[1], {}} };
            p.DeformationChains.push_back(bad); // direct insertion; APIs prevent invalid chains
            ValidationResult r = v_validator.Validate(p, v_cfg);
            bool found = false;
            for (const auto& d : r.GetDiagnostics()) {
                if (d.Code == ValidationCode::InvalidDeformationChain && d.ChainId.has_value() && *d.ChainId == "broken") found = true;
            }
            checks.Check(found, "val: broken chain error identifies chain");
        }

        // 5. Auxiliary without reference - Warning, does not invalidate alone
        {
            SkeletonProfile p = makeValidProfile();
            BoneRef v_auxNoRef({"Root","Hips","Spine","Chest","Neck","Head","OrphanAux"}, "OrphanAux");
            p.SetBoneType(v_auxNoRef, BoneType::Deform);
            p.RegisterAuxiliaryBone(v_auxNoRef, AuxiliaryBoneType::Clothing);
            ValidationResult r = v_validator.Validate(p, v_cfg);
            bool found = false;
            for (const auto& d : r.GetDiagnostics()) {
                if (d.Code == ValidationCode::AuxiliaryMissingReference && d.Severity == ValidationSeverity::Warning &&
                    d.Bone.has_value() && *d.Bone == v_auxNoRef && d.Message.find("Clothing") != std::string::npos) found = true;
            }
            checks.Check(found, "val: auxiliary missing reference warning with type");
            checks.Check(r.IsValid(), "val: missing aux reference does not invalidate alone");
        }

        // 6. Bone without classification - Warning, identifies path
        {
            SkeletonProfile p = makeValidProfile();
            BoneRef v_noClass({"Root","Hips","Spine","Chest","Neck","Head","UnclassifiedBone"}, "UnclassifiedBone");
            p.AddBoneToBodyGroup("Head", v_noClass);
            ValidationResult r = v_validator.Validate(p, v_cfg);
            bool found = false;
            for (const auto& d : r.GetDiagnostics()) {
                if (d.Code == ValidationCode::BoneUnclassified && d.Severity == ValidationSeverity::Warning &&
                    d.Bone.has_value() && *d.Bone == v_noClass && d.Message.find("Root/Hips/Spine/Chest/Neck/Head/UnclassifiedBone") != std::string::npos) found = true;
            }
            checks.Check(found, "val: unclassified bone warning identifies full path");
            checks.Check(r.IsValid(), "val: unclassified warning does not invalidate alone");
        }

        // Multiple errors
        {
            SkeletonProfile p = makeValidProfile();
            p.RemoveSemanticAssociation(SemanticRoles::Head, Laterality::Center);
            p.RemoveSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center);
            ValidationResult r = v_validator.Validate(p, v_cfg);
            checks.Check(r.ErrorCount() >= 2, "val: multiple errors counted");
        }

        // Multiple warnings
        {
            SkeletonProfile p = makeValidProfile();
            BoneRef w1({"Root","Hips","Spine","Chest","Neck","Head","W1"}, "W1");
            BoneRef w2({"Root","Hips","Spine","Chest","Neck","Head","W2"}, "W2");
            p.AddBoneToBodyGroup("Head", w1);
            p.AddBoneToBodyGroup("Head", w2);
            ValidationResult r = v_validator.Validate(p, v_cfg);
            checks.Check(r.WarningCount() >= 2, "val: multiple warnings counted");
        }

        // Stable codes / full paths / lateral+index config
        {
            SkeletonProfile p = makeValidProfile();
            SkeletonProfileValidationConfig cfg2;
            cfg2.RequiredSemanticRoles = { SemanticRoleKey{SemanticRoles::Spine, Laterality::Center, std::optional<std::uint32_t>{0u}} };
            ValidationResult r = v_validator.Validate(p, cfg2);
            bool found = false;
            for (const auto& d : r.GetDiagnostics()) {
                if (d.Code == ValidationCode::RequiredSemanticRoleMissing && d.Message.find("Spine:Center[0]") != std::string::npos) found = true;
                checks.Check(ToString(d.Code) != "Unknown", "val: stable code string");
            }
            checks.Check(found, "val: required role with index/laterality identified");
        }

        // Deterministic / read-only
        {
            SkeletonProfile p = makeValidProfile();
            auto before = p.SemanticAssociations.size();
            auto beforeChains = p.DeformationChains.size();
            auto beforeAux = p.AuxiliaryBoneClassifications.size();
            ValidationResult r1 = v_validator.Validate(p, v_cfg);
            ValidationResult r2 = v_validator.Validate(p, v_cfg);
            checks.Check(r1.ErrorCount() == r2.ErrorCount(), "val: deterministic error count");
            checks.Check(r1.WarningCount() == r2.WarningCount(), "val: deterministic warning count");
            checks.Check(r1.Diagnostics.size() == r2.Diagnostics.size(), "val: deterministic diag count");
            checks.Check(p.SemanticAssociations.size() == before, "val: validation does not mutate semantics");
            checks.Check(p.DeformationChains.size() == beforeChains, "val: validation does not mutate chains");
            checks.Check(p.AuxiliaryBoneClassifications.size() == beforeAux, "val: validation does not mutate auxiliaries");
        }

        // Regression: roles/groups/types/chains/aux still work
        checks.Check(v_ok.HasSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center), "val: regression semantic ok");
        checks.Check(v_ok.HasBodyGroup("Torso"), "val: regression group ok");
        checks.Check(v_ok.HasExplicitBoneType(BoneRef({"Root","Hips"}, "Hips")), "val: regression type ok");
        checks.Check(v_ok.HasDeformationChain("arm"), "val: regression chain ok");
        checks.Check(v_ok.GetAllAuxiliaryBoneClassifications().size() >= 1, "val: regression aux ok");
    }
}
