#include "Pure/TestSupport.hpp"

#include "MotionIO/SourceProfile.hpp"
#include "MotionIO/BvhParser.hpp"
#include "Rig/SemanticRole.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Rig;
namespace fs = std::filesystem;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt) {
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}
static bool HasMissingRoleName(const std::vector<SemanticRoleKey>& missing, const char* name) {
    for (auto& m : missing) if (m.Role.Key == name) return true; return false;
}
static SourceJointSample Samp(float x,float y,float z,float conf=1.0f,bool hasPos=true,bool hasConf=true){
    SourceJointSample s; s.Position={x,y,z}; s.Confidence=conf; s.HasPosition=hasPos; s.HasConfidence=hasConf; return s;
}

int main()
{
    PureTest::Checks c;

    c.Section("08-150 build/edit/query");
    {
        SourceProfile p;
        p.Name = "test"; p.SourceFormat = "bvh"; p.Id = "id1"; p.SourceConvention = "conv";
        SourceJointDescriptor j; j.Name = "Hips"; j.SourceIndex = 0; j.OriginalPath = "Hips";
        c.Check(AddSourceJoint(p, j).Ok(), "add joint");
        c.Check(!AddSourceJoint(p, j).Ok(), "duplicate joint rejected");
        SourceJointDescriptor j2; j2.Name = "Spine"; j2.SourceIndex = 1;
        c.Check(AddSourceJoint(p, j2).Ok(), "add second joint");
        auto kHips = j.StableKey();
        c.Check(AssignRole(p, kHips, RK("Pelvis", Laterality::Center)).Ok(), "assign role");
        c.Check(FindMappingByJointKey(p, kHips) != nullptr, "find by key");
        c.Check(FindMappingByJointKey(p, kHips)->Role.has_value(), "mapped has role");
        c.Check(FindMappingByRole(p, RK("Pelvis", Laterality::Center)) != nullptr, "find by role");
        c.Check(GetMappedJoints(p).size() == 1, "mapped count");
        c.Check(GetUnmappedJoints(p).size() == 1, "unmapped count");
        c.Check(ClearRole(p, kHips).Ok(), "clear role");
        c.Check(!FindMappingByJointKey(p, kHips)->Role.has_value(), "role cleared");
        c.Check(AssignRole(p, kHips, RK("Pelvis", Laterality::Center)).Ok(), "reassign");
        c.Check(RemoveSourceJoint(p, j2.StableKey()).Ok(), "remove joint");
        c.Check(FindMappingByJointKey(p, j2.StableKey()) == nullptr, "removed");
    }

    c.Section("08-150 invalid/duplicates/cardinality");
    {
        SourceProfile p; p.Name="t"; p.SourceFormat="bvh";
        SourceJointDescriptor a; a.Name="A"; a.SourceIndex=0;
        SourceJointDescriptor b; b.Name="B"; b.SourceIndex=1;
        AddSourceJoint(p,a); AddSourceJoint(p,b);
        c.Check(!AssignRole(p, a.StableKey(), RK("", Laterality::Center)).Ok(), "invalid role rejected");
        c.Check(!AssignRole(p, "nope", RK("Head", Laterality::Center)).Ok(), "unknown joint rejected");
        c.Check(AssignRole(p, a.StableKey(), RK("Head", Laterality::Center)).Ok(), "assign head");
        c.Check(!AssignRole(p, b.StableKey(), RK("Head", Laterality::Center)).Ok(), "same role to different joint rejected");
        c.Check(AssignRole(p, a.StableKey(), RK("Neck", Laterality::Center)).Ok(), "reassign same joint to different role");
        c.Check(FindMappingByRole(p, RK("Head", Laterality::Center)) == nullptr, "old role gone");
        c.Check(FindMappingByRole(p, RK("Neck", Laterality::Center)) != nullptr, "new role present");

        SourceProfile bad; bad.Name="b"; bad.SourceFormat="bvh";
        SourceJointMapping m1; m1.Joint=a; m1.Role=RK("Head", Laterality::Center); bad.Mappings.push_back(m1);
        SourceJointMapping m2; m2.Joint=b; m2.Role=RK("Head", Laterality::Center); bad.Mappings.push_back(m2);
        c.Check(!ValidateSourceProfile(bad).Ok(), "duplicate role detected by validation");
        SourceProfile bad2; bad2.Name="b"; bad2.SourceFormat="bvh";
        SourceJointMapping m3; m3.Joint=a; bad2.Mappings.push_back(m3);
        SourceJointMapping m4; m4.Joint=a; bad2.Mappings.push_back(m4);
        c.Check(!ValidateSourceProfile(bad2).Ok(), "duplicate joint identity detected");
    }

    c.Section("08-150 MediaPipe template (real mapping + derived/proxy)");
    {
        auto t = MakeMediaPipePoseSourceProfileTemplate();
        c.Check(ValidateSourceProfile(t).Ok(), "mediapipe template validates");
        c.Check(t.SourceFormat == "mediapipe_pose_landmarks", "format");
        c.Check(t.Mappings.size() == 33, "33 landmarks");
        c.Check(GetMappedJoints(t).size() == 12, "12 direct observed mapped");
        c.Check(GetUnmappedJoints(t).size() == 21, "21 unmapped landmarks remain");

        // direct observed assignments
        c.Check(FindMappingByRole(t, RK("Shoulder", Laterality::Left)) != nullptr, "left shoulder direct");
        c.Check(FindMappingByRole(t, RK("Shoulder", Laterality::Right)) != nullptr, "right shoulder direct");
        c.Check(FindMappingByRole(t, RK("Elbow", Laterality::Left)) != nullptr, "left elbow direct");
        c.Check(FindMappingByRole(t, RK("Elbow", Laterality::Right)) != nullptr, "right elbow direct");
        c.Check(FindMappingByRole(t, RK("Wrist", Laterality::Left)) != nullptr, "left wrist direct");
        c.Check(FindMappingByRole(t, RK("Wrist", Laterality::Right)) != nullptr, "right wrist direct");
        c.Check(FindMappingByRole(t, RK("Hip", Laterality::Left)) != nullptr, "left hip direct");
        c.Check(FindMappingByRole(t, RK("Hip", Laterality::Right)) != nullptr, "right hip direct");
        c.Check(FindMappingByRole(t, RK("Knee", Laterality::Left)) != nullptr, "left knee direct");
        c.Check(FindMappingByRole(t, RK("Knee", Laterality::Right)) != nullptr, "right knee direct");
        c.Check(FindMappingByRole(t, RK("Ankle", Laterality::Left)) != nullptr, "left ankle direct");
        c.Check(FindMappingByRole(t, RK("Ankle", Laterality::Right)) != nullptr, "right ankle direct");
        auto ls = FindMappingByRole(t, RK("Shoulder", Laterality::Left));
        c.Check(ls && ls->Joint.Name == "left_shoulder" && ls->Joint.SourceIndex == 11u, "left shoulder identity");
        c.Check(ls && ls->Provenance == SourceMappingProvenance::Observed, "direct mapping provenance observed");

        // derived/proxy assignments for missing base roles
        c.Check(FindDerivedMappingByRole(t, RK("Pelvis", Laterality::Center)) != nullptr, "pelvis derived present");
        c.Check(FindDerivedMappingByRole(t, RK("Head", Laterality::Center)) != nullptr, "head derived present");
        c.Check(FindDerivedMappingByRole(t, RK("Neck", Laterality::Center)) != nullptr, "neck derived present");
        c.Check(FindDerivedMappingByRole(t, RK("Spine", Laterality::Center)) != nullptr, "spine derived present");
        c.Check(FindDerivedMappingByRole(t, RK("Clavicle", Laterality::Left)) != nullptr, "clavicle L derived present");
        c.Check(FindDerivedMappingByRole(t, RK("Clavicle", Laterality::Right)) != nullptr, "clavicle R derived present");

        auto pelvis = FindDerivedMappingByRole(t, RK("Pelvis", Laterality::Center));
        c.Check(pelvis && pelvis->Provenance == SourceMappingProvenance::Derived, "pelvis provenance derived");
        auto head = FindDerivedMappingByRole(t, RK("Head", Laterality::Center));
        c.Check(head && head->Provenance == SourceMappingProvenance::Proxy, "head provenance proxy");
        auto neck = FindDerivedMappingByRole(t, RK("Neck", Laterality::Center));
        c.Check(neck && neck->Provenance == SourceMappingProvenance::Proxy, "neck proxy");
        c.Check(neck && neck->Expression.Op == SourceDerivationOp::Lerp && neck->Expression.ParamT == 0.5f, "neck lerp t=0.5 explicit");

        // all 11 base roles covered by observed OR derived
        auto missing = GetMissingBaseRoles(t);
        c.Check(missing.empty(), "all 11 base roles covered (direct+derived)");

        // no direct role replaced by derived
        c.Check(FindMappingByRole(t, RK("Hip", Laterality::Left)) != nullptr && FindDerivedMappingByRole(t, RK("Hip", Laterality::Left)) == nullptr, "hip remains direct only");

        // copy/edit independence
        SourceProfile copy = t;
        copy.Name = "copy";
        // Head is depended on by Neck; removal should fail while dependents exist.
        c.Check(!RemoveDerivedRoleAssignment(copy, RK("Head", Laterality::Center)).Ok(), "cannot remove derived with dependents");
        c.Check(RemoveDerivedRoleAssignment(copy, RK("Clavicle", Laterality::Left)).Ok(), "remove clavicle L");
        c.Check(RemoveDerivedRoleAssignment(copy, RK("Clavicle", Laterality::Right)).Ok(), "remove clavicle R");
        c.Check(RemoveDerivedRoleAssignment(copy, RK("Neck", Laterality::Center)).Ok(), "remove neck (frees head)");
        c.Check(RemoveDerivedRoleAssignment(copy, RK("Head", Laterality::Center)).Ok(), "remove derived in copy");
        c.Check(FindDerivedMappingByRole(copy, RK("Head", Laterality::Center)) == nullptr, "copy removed");
        c.Check(FindDerivedMappingByRole(t, RK("Head", Laterality::Center)) != nullptr, "original keeps derived");
    }

    c.Section("08-150 derived evaluation (midpoint/lerp/confidence)");
    {
        auto t = MakeMediaPipePoseSourceProfileTemplate();
        std::unordered_map<std::string, SourceJointSample> s;
        // required observed inputs
        s["idx:23|name:left_hip"] = Samp( -1, 0, 0, 0.9f);
        s["idx:24|name:right_hip"] = Samp( 1, 0, 0, 0.8f);
        s["idx:11|name:left_shoulder"] = Samp(-1, 2, 0, 1.0f);
        s["idx:12|name:right_shoulder"] = Samp( 1, 2, 0, 1.0f);
        s["idx:7|name:left_ear"] = Samp(-0.2f, 3, 0, 0.7f);
        s["idx:8|name:right_ear"] = Samp(0.2f, 3, 0, 0.6f);

        auto pelvis = EvaluateDerivedRoleAssignment(t, RK("Pelvis", Laterality::Center), s);
        c.Check(pelvis.Available, "pelvis available");
        c.Check(pelvis.Available && std::abs(pelvis.Position.X) < 1e-5f && std::abs(pelvis.Position.Y) < 1e-5f, "pelvis midpoint");
        c.Check(pelvis.Available && std::abs(pelvis.Confidence - 0.8f) < 1e-5f, "pelvis confidence min");

        auto head = EvaluateDerivedRoleAssignment(t, RK("Head", Laterality::Center), s);
        c.Check(head.Available && std::abs(head.Position.Y - 3.0f) < 1e-5f, "head midpoint");
        c.Check(head.Available && std::abs(head.Confidence - 0.6f) < 1e-5f, "head confidence min");

        auto neck = EvaluateDerivedRoleAssignment(t, RK("Neck", Laterality::Center), s);
        c.Check(neck.Available, "neck available (depends on derived)");
        c.Check(neck.Available && std::abs(neck.Position.Y - 2.5f) < 1e-4f, "neck lerp y");

        auto spine = EvaluateDerivedRoleAssignment(t, RK("Spine", Laterality::Center), s);
        c.Check(spine.Available && std::abs(spine.Position.Y - 1.0f) < 1e-4f, "spine lerp y");

        auto cl = EvaluateDerivedRoleAssignment(t, RK("Clavicle", Laterality::Left), s);
        c.Check(cl.Available && std::abs(cl.Position.X - (-0.5f)) < 1e-4f, "clavicle left lerp x");
    }

    c.Section("08-150 derived missing/confidence/invalid/cycles");
    {
        auto t = MakeMediaPipePoseSourceProfileTemplate();
        std::unordered_map<std::string, SourceJointSample> s;
        s["idx:23|name:left_hip"] = Samp(-1,0,0,0.9f);
        // right hip missing
        auto pelvis = EvaluateDerivedRoleAssignment(t, RK("Pelvis", Laterality::Center), s);
        c.Check(!pelvis.Available, "missing input -> unavailable");
        c.Check(!pelvis.Reason.empty(), "reason provided");

        // low confidence gate
        s["idx:24|name:right_hip"] = Samp(1,0,0,0.1f);
        // set min confidence on a copy
        SourceProfile t2 = t;
        auto* pd = const_cast<SourceDerivedRoleAssignment*>(FindDerivedMappingByRole(t2, RK("Pelvis", Laterality::Center)));
        c.Check(pd != nullptr, "found pelvis");
        if (pd) {
            pd->Expression.MinConfidence = 0.5f;
            auto blocked = EvaluateDerivedRoleAssignment(t2, RK("Pelvis", Laterality::Center), s);
            c.Check(!blocked.Available, "low confidence blocked");
        }

        // invalid param
        SourceProfile bad = t;
        auto* nd = const_cast<SourceDerivedRoleAssignment*>(FindDerivedMappingByRole(bad, RK("Neck", Laterality::Center)));
        if (nd) nd->Expression.ParamT = 2.0f;
        c.Check(!ValidateSourceProfile(bad).Ok(), "invalid param_t rejected");

        // cycle
        SourceProfile cyc; cyc.Name="cyc"; cyc.SourceFormat="test";
        SourceDerivedRoleAssignment a;
        a.Role = RK("Neck", Laterality::Center); a.Provenance=SourceMappingProvenance::Derived; a.Expression.Op=SourceDerivationOp::Midpoint;
        a.Expression.InputJointKeys = {DerivedRoleKey(RK("Head", Laterality::Center)), DerivedRoleKey(RK("Head", Laterality::Center))};
        SourceDerivedRoleAssignment b;
        b.Role = RK("Head", Laterality::Center); b.Provenance=SourceMappingProvenance::Proxy; b.Expression.Op=SourceDerivationOp::Midpoint;
        b.Expression.InputJointKeys = {DerivedRoleKey(RK("Neck", Laterality::Center)), DerivedRoleKey(RK("Neck", Laterality::Center))};
        cyc.DerivedMappings.push_back(a); cyc.DerivedMappings.push_back(b);
        c.Check(!ValidateSourceProfile(cyc).Ok(), "cycle rejected");
    }

    c.Section("08-150 persistence v2 + v1 compat");
    {
        auto t = MakeMediaPipePoseSourceProfileTemplate();
        auto j1 = SerializeSourceProfileToJson(t, true);
        auto j2 = SerializeSourceProfileToJson(t, true);
        c.Check(j1.Ok() && j2.Ok(), "serialize ok");
        c.Check(j1.Value == j2.Value, "deterministic");
        c.Check(j1.Value.find("\"derived_mappings\"") != std::string::npos, "v2 has derived_mappings");
        c.Check(j1.Value.find("\"provenance\"") != std::string::npos, "v2 has provenance");

        auto loaded = DeserializeSourceProfileFromJson(j1.Value);
        c.Check(loaded.Ok(), "load v2 ok");
        if (loaded.Ok()) {
            c.Check(loaded.Value.SchemaVersion == 2, "schema v2");
            c.Check(GetMissingBaseRoles(loaded.Value.Profile).empty(), "loaded covers 11 roles");
            c.Check(FindDerivedMappingByRole(loaded.Value.Profile, RK("Pelvis", Laterality::Center)) != nullptr, "derived preserved");
            c.Check(GetUnmappedJoints(loaded.Value.Profile).size() == 21, "unmapped preserved");
        }

        // v1 compatibility
        const char* v1 = R"({
  "schema": "koma.source_profile",
  "schema_version": 1,
  "name": "legacy",
  "id": "legacy1",
  "source_format": "bvh",
  "source_convention": "old",
  "description": "old profile",
  "mappings": [
    {"joint": {"name":"Hips","source_index":0,"original_path":"Hips","notes":""}, "role": {"role":"Pelvis","laterality":"Center","index":null}}
  ]
})";
        auto lv1 = DeserializeSourceProfileFromJson(v1);
        c.Check(lv1.Ok(), "v1 loads");
        if (lv1.Ok()) {
            c.Check(lv1.Value.SchemaVersion == 1, "v1 schema reported");
            c.Check(FindMappingByRole(lv1.Value.Profile, RK("Pelvis", Laterality::Center)) != nullptr, "v1 mapping preserved");
            c.Check(lv1.Value.Profile.DerivedMappings.empty(), "v1 no derived mappings");
        }

        // unknown field rejected
        std::string bad = j1.Value;
        auto pos = bad.find('{');
        if (pos!=std::string::npos) bad.insert(pos+1, "\n  \"oops\": true,");
        c.Check(!DeserializeSourceProfileFromJson(bad).Ok(), "unknown field rejected");
    }

    c.Section("08-150 BVH 11 roles template still valid");
    {
        fs::path fixture = fs::path("Tests/Data/MotionIO/minimal_11roles.bvh");
        c.Check(fs::exists(fixture), "fixture exists");
        auto parsed = ParseBvhFile(fixture.string());
        c.Check(parsed.Ok(), "fixture parses");
        auto t = MakeMinimalBvh11RolesSourceProfileTemplate();
        c.Check(ValidateSourceProfile(t).Ok(), "bvh template validates");
        c.Check(GetMissingBaseRoles(t).empty(), "bvh covers 11 base roles");
        c.Check(GetUnmappedJoints(t).empty(), "no unmapped");
        c.Check(t.DerivedMappings.empty(), "no derived mappings needed");
    }

    c.Section("08-150 independence");
    {
        SourceProfile p; p.Name="ind"; p.SourceFormat="test";
        SourceJointDescriptor j; j.Name="X"; j.SourceIndex=0;
        AddSourceJoint(p, j);
        AssignRole(p, j.StableKey(), RK("Head", Laterality::Center));
        c.Check(GetMappedJoints(p).size()==1, "works standalone");
        c.Check(FindMappingByRole(p, RK("Head", Laterality::Center))->Joint.Name == "X", "role lookup");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
