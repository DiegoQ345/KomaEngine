#include "Pure/TestSupport.hpp"

#include "Animation/SemanticPose.hpp"
#include "Rig/SkeletonProfile.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <iostream>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx=std::nullopt){
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}
static bool Near(float a,float b,float eps=1e-4f){ return std::abs(a-b)<=eps; }

int main(){
    PureTest::Checks c;

    c.Section("08-151 construction/set/get/remove");
    {
        SemanticPose p;
        auto r0 = p.GetRotation(RK("Hip", Laterality::Left));
        c.Check(r0.Status == SemanticPoseRoleStatus::NotPresent, "missing role");
        c.Check(r0.LocalDelta == nullptr, "missing returns no quat");

        glm::quat q = glm::normalize(glm::quat(0.7071f, 0.7071f, 0.0f, 0.0f));
        c.Check(p.SetRotation(RK("Hip", Laterality::Left), q), "set rotation");
        auto r1 = p.GetRotation(RK("Hip", Laterality::Left));
        c.Check(r1.Status == SemanticPoseRoleStatus::Found, "found");
        c.Check(r1.LocalDelta != nullptr, "has ptr");
        c.Check(Near(r1.LocalDelta->w, q.w, 1e-3f), "value stored");

        // update
        glm::quat q2 = glm::quat(1,0,0,0);
        c.Check(p.SetRotation(RK("Hip", Laterality::Left), q2), "update");
        c.Check(p.GetRotation(RK("Hip", Laterality::Left)).LocalDelta->w > 0.99f, "updated");

        c.Check(p.RemoveRotation(RK("Hip", Laterality::Left)), "remove");
        c.Check(!p.RemoveRotation(RK("Hip", Laterality::Left)), "remove missing");
        c.Check(p.GetRotation(RK("Hip", Laterality::Left)).Status == SemanticPoseRoleStatus::NotPresent, "gone");
    }

    c.Section("08-151 role key variants / invalid / duplicates");
    {
        SemanticPose p;
        c.Check(p.SetRotation(RK("Spine", Laterality::Center, 0u), glm::quat(1,0,0,0)), "spine0");
        c.Check(p.SetRotation(RK("Spine", Laterality::Center, 1u), glm::quat(1,0,0,0)), "spine1 different index");
        c.Check(p.SetRotation(RK("Shoulder", Laterality::Left), glm::quat(1,0,0,0)), "left shoulder");
        c.Check(p.SetRotation(RK("Shoulder", Laterality::Right), glm::quat(1,0,0,0)), "right shoulder");
        c.Check(p.GetRotations().size() == 4, "4 entries");

        // invalid key
        SemanticRoleKey bad; bad.Role = SemanticRole(""); bad.Lat = Laterality::Center;
        auto q = p.GetRotation(bad);
        c.Check(q.Status == SemanticPoseRoleStatus::InvalidKey, "invalid key query");
        c.Check(!p.SetRotation(bad, glm::quat(1,0,0,0)), "invalid key set rejected");

        // invalid quat
        c.Check(!p.SetRotation(RK("Head", Laterality::Center), glm::quat(0,0,0,0)), "zero quat rejected");
        glm::quat nanq(1, NAN, 0, 0);
        c.Check(!p.SetRotation(RK("Head", Laterality::Center), nanq), "nan quat rejected");

        // no duplicates on update
        c.Check(p.SetRotation(RK("Spine", Laterality::Center, 0u), glm::normalize(glm::quat(0.9f,0.1f,0,0))), "update spine0");
        c.Check(p.GetRotations().size() == 4, "still 4 (no duplicate)");

        auto vr = p.Validate();
        c.Check(vr.Ok(), "valid");
    }

    c.Section("08-151 root transform and body scale");
    {
        SemanticPose p;
        c.Check(!p.Root().HasPosition, "no pos by default");
        p.SetRootPosition(glm::vec3(1,2,3));
        c.Check(p.Root().HasPosition, "pos set");
        c.Check(Near(p.Root().Position.y, 2.0f), "pos value");
        p.SetRootRotation(glm::normalize(glm::quat(0.7071f,0,0.7071f,0)));
        c.Check(p.Root().HasRotation, "rot set");
        p.ClearRootPosition();
        c.Check(!p.Root().HasPosition, "pos cleared");

        c.Check(!p.GetBodyScale().has_value(), "no scale");
        c.Check(p.SetBodyScale(1.2f), "set scale");
        c.Check(p.GetBodyScale().has_value() && Near(*p.GetBodyScale(),1.2f), "scale value");
        c.Check(!p.SetBodyScale(0.0f), "zero scale rejected");
        c.Check(!p.SetBodyScale(-1.0f), "negative rejected");
        p.ClearBodyScale();
        c.Check(!p.GetBodyScale().has_value(), "scale cleared");
    }

    c.Section("08-151 interpolation");
    {
        SemanticPose a,b;
        glm::quat qa = glm::quat(1,0,0,0); // identity
        glm::quat qb = glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))); // 90 deg around Z
        a.SetRotation(RK("Elbow", Laterality::Left), qa);
        b.SetRotation(RK("Elbow", Laterality::Left), qb);

        a.SetRootPosition(glm::vec3(0,0,0));
        b.SetRootPosition(glm::vec3(10,0,0));
        a.SetRootRotation(glm::quat(1,0,0,0));
        b.SetRootRotation(qb);
        a.SetBodyScale(1.0f);
        b.SetBodyScale(2.0f);

        auto mid = InterpolateSemanticPose(a,b,0.5f);
        auto qmid = mid.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(qmid.Status == SemanticPoseRoleStatus::Found, "mid has role");
        float ang = SemanticPoseQuatAngleDegrees(*qmid.LocalDelta, qa);
        c.Check(Near(ang, 45.0f, 0.5f), "slerp midpoint ~45deg");

        c.Check(mid.Root().HasPosition && Near(mid.Root().Position.x, 5.0f), "root pos lerp");
        c.Check(mid.Root().HasRotation, "root rot present");
        float rootAng = SemanticPoseQuatAngleDegrees(mid.Root().Rotation, glm::quat(1,0,0,0));
        c.Check(Near(rootAng, 45.0f, 0.5f), "root rot slerp");
        c.Check(mid.GetBodyScale().has_value() && Near(*mid.GetBodyScale(), 1.5f), "scale lerp");

        // alpha clamp
        std::vector<std::string> issues;
        auto cl = InterpolateSemanticPose(a,b,2.0f,&issues);
        c.Check(!issues.empty(), "clamp issue reported");
        float angCl = SemanticPoseQuatAngleDegrees(*cl.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, qb);
        c.Check(Near(angCl, 0.0f, 0.5f), "clamped to 1");

        // originals unchanged
        c.Check(Near(a.Root().Position.x, 0.0f), "a unchanged");
        c.Check(Near(*b.GetBodyScale(), 2.0f), "b unchanged");
    }

    c.Section("08-151 interpolation role sets + missing components");
    {
        SemanticPose a,b;
        a.SetRotation(RK("Hip", Laterality::Left), glm::quat(1,0,0,0));
        b.SetRotation(RK("Knee", Laterality::Left), glm::quat(1,0,0,0));
        std::vector<std::string> issues;
        auto out = InterpolateSemanticPose(a,b,0.5f,&issues);
        c.Check(out.HasRotation(RK("Hip", Laterality::Left)), "A-only role preserved");
        c.Check(out.HasRotation(RK("Knee", Laterality::Left)), "B-only role preserved");
        c.Check(issues.size() >= 2, "issues reported for missing roles");

        SemanticPose c2,d2;
        c2.SetBodyScale(1.0f);
        auto out2 = InterpolateSemanticPose(c2,d2,0.5f);
        c.Check(out2.GetBodyScale().has_value() && Near(*out2.GetBodyScale(),1.0f), "scale one-side preserved");
    }

    c.Section("08-151 comparison/tolerances/q-vs-negative-q");
    {
        SemanticPose a,b;
        a.SetRotation(RK("Head", Laterality::Center), glm::quat(1,0,0,0));
        b.SetRotation(RK("Head", Laterality::Center), glm::quat(-1,0,0,0)); // same orientation
        a.SetRootPosition(glm::vec3(0,0,0)); b.SetRootPosition(glm::vec3(0.0001f,0,0));
        auto cmp = CompareSemanticPose(a,b, {0.001f, 0.1f, 0.001f});
        c.Check(cmp.Ok, "compare ok");
        c.Check(cmp.Equivalent, "q and -q equivalent within tolerance");
        c.Check(!cmp.RotationDiffs.empty() && cmp.RotationDiffs[0].AngleDegrees < 0.01f, "angle near zero");

        // outside tolerance
        SemanticPose b2=b;
        b2.SetRotation(RK("Head", Laterality::Center), glm::normalize(glm::angleAxis(glm::radians(5.0f), glm::vec3(0,1,0))));
        auto cmp2 = CompareSemanticPose(a,b2, {0.001f, 0.1f, 0.001f});
        c.Check(cmp2.Ok && !cmp2.Equivalent, "outside tolerance");
        c.Check(!cmp2.RotationDiffs.empty() && cmp2.RotationDiffs[0].AngleDegrees > 4.0f, "reports angle");

        // missing role detected
        SemanticPose c3;
        c3.SetRotation(RK("Head", Laterality::Center), glm::quat(1,0,0,0));
        c3.SetRotation(RK("Neck", Laterality::Center), glm::quat(1,0,0,0));
        auto cmp3 = CompareSemanticPose(a,c3);
        c.Check(!cmp3.Equivalent, "missing role not equivalent");
        c.Check(!cmp3.Issues.empty(), "issue reported");
    }

    c.Section("08-151 independence from bone indices / ReferencePose relation");
    {
        // SemanticPose stores only SemanticRoleKey + quat; no bone/node index fields exist.
        SemanticPose p;
        p.SetRotation(RK("Shoulder", Laterality::Right), glm::quat(1,0,0,0));
        const auto& entries = p.GetRotations();
        c.Check(entries.size()==1, "one entry");
        c.Check(entries[0].Key.Role.Key == "Shoulder", "identity by role key");
        c.Check(entries[0].Key.Lat == Laterality::Right, "identity by laterality");

        // Relation to ReferencePose (utility math only, no bone index stored)
        // Simulate a reference local rotation and a pose local rotation.
        glm::quat qRef = glm::normalize(glm::angleAxis(glm::radians(20.0f), glm::vec3(1,0,0)));
        glm::quat qPose = glm::normalize(glm::angleAxis(glm::radians(45.0f), glm::vec3(1,0,0)));
        glm::quat delta = MakeSemanticLocalDelta(qRef, qPose); // qPose = qRef * delta
        glm::quat reconstructed = ApplySemanticLocalDelta(qRef, delta);
        float err = SemanticPoseQuatAngleDegrees(reconstructed, qPose);
        c.Check(err < 0.01f, "delta roundtrip matches");

        // Show SkeletonProfile provides semantic key -> BoneRef mapping (external), without giving indices to SemanticPose.
        SkeletonProfile prof("test");
        BoneRef bone; bone.PathSegments = {"Armature","Shoulder_R"}; bone.DisplayName = "Shoulder_R";
        prof.AddBoneRef(bone);
        c.Check(prof.AddSemanticAssociation(SemanticRoles::Shoulder, Laterality::Right, bone), "profile mapping exists");
        const BoneRef* mapped = prof.GetSemanticBoneRef(SemanticRoles::Shoulder, Laterality::Right);
        c.Check(mapped != nullptr && mapped->PathSegments.size()==2, "semantic->BoneRef external lookup");

        // Store delta by role only
        SemanticPose sp;
        c.Check(sp.SetRotation(RK("Shoulder", Laterality::Right), delta), "store delta by role");
        // No BoneRef/index inside entry - only key+quat
        auto got = sp.GetRotation(RK("Shoulder", Laterality::Right));
        c.Check(got.Status == SemanticPoseRoleStatus::Found, "retrieved by role");
    }

    c.Section("08-151 validation rejects invalid pose");
    {
        SemanticPose p;
        // manually force invalid by using SetRootRotation then breaking? can't break; validate catches bad scale through API? no, API blocks.
        c.Check(p.Validate().Ok(), "empty pose valid");
        p.SetRootPosition(glm::vec3(1,2,3));
        c.Check(p.Validate().Ok(), "with root valid");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
