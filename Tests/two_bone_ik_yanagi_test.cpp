#include "TestSupport.hpp"
#include "Animation/TwoBoneIKSolver.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

namespace {
    static SemanticRoleKey RK(const char* role, Laterality lat){ return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }

    // Build global positions for a bone by walking parent chain using bind local transforms.
    static glm::mat4 GetGlobalBind(const Skeleton& sk, std::size_t boneIndex)
    {
        glm::mat4 g(1.0f);
        // collect chain
        std::vector<std::size_t> chain;
        std::size_t cur = boneIndex;
        while (cur < sk.bones.size()) {
            chain.push_back(cur);
            int p = sk.bones[cur].parentBoneIndex;
            if (p < 0) break;
            cur = static_cast<std::size_t>(p);
        }
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            g = g * sk.bones[*it].localBindTransform;
        }
        return g;
    }

    static glm::vec3 Pos(const glm::mat4& m) { return glm::vec3(m[3]); }

    static bool SolveAndCheck(TestChecks& checks, const Skeleton& sk, const SkeletonProfile& profile,
        const char* label, const SemanticRoleKey& root, const SemanticRoleKey& mid, const SemanticRoleKey& end,
        float targetBendBias)
    {
        auto resolved = ResolveTwoBoneChainFromProfile(profile, root, mid, end);
        checks.Check(resolved.Ok, std::string(label) + ": chain resolved (" + resolved.Error + ")");
        if (!resolved.Ok) return false;

        auto findBoneIdx = [&](const BoneRef& ref)->int{
            // match by path last segment name against skeleton bone names
            if (ref.PathSegments.empty()) return -1;
            const std::string& name = ref.PathSegments.back();
            auto it = sk.nameToIndex.find(name);
            if (it == sk.nameToIndex.end()) return -1;
            return static_cast<int>(it->second);
        };

        int rIdx = findBoneIdx(resolved.RootBone);
        int mIdx = findBoneIdx(resolved.MidBone);
        int eIdx = findBoneIdx(resolved.EndBone);
        checks.Check(rIdx>=0 && mIdx>=0 && eIdx>=0, std::string(label) + ": bone indices found");
        if (rIdx<0||mIdx<0||eIdx<0) return false;

        glm::mat4 gRoot = GetGlobalBind(sk, (size_t)rIdx);
        glm::mat4 gMid  = GetGlobalBind(sk, (size_t)mIdx);
        glm::mat4 gEnd  = GetGlobalBind(sk, (size_t)eIdx);
        glm::vec3 pRoot = Pos(gRoot);
        glm::vec3 pMid  = Pos(gMid);
        glm::vec3 pEnd  = Pos(gEnd);

        float L1 = glm::length(pMid-pRoot);
        float L2 = glm::length(pEnd-pMid);
        checks.Check(L1 > 0.001f && L2 > 0.001f, std::string(label) + ": positive segment lengths");
        std::cout << "  [" << label << "] L1=" << L1 << " L2=" << L2 << " reach=" << (L1+L2) << "\n";
        std::cout << "  [" << label << "] root=" << pRoot.x << "," << pRoot.y << "," << pRoot.z
                  << " mid=" << pMid.x << "," << pMid.y << "," << pMid.z
                  << " end=" << pEnd.x << "," << pEnd.y << "," << pEnd.z << "\n";

        // Reachable target: move end toward a bent position within reach
        glm::vec3 dir = pEnd - pRoot;
        float dirLen = glm::length(dir);
        if (dirLen < 1e-5f) dir = glm::vec3(1,0,0); else dir /= dirLen;
        // construct a reachable target by bending
        glm::vec3 pole = glm::normalize(glm::cross(dir, glm::vec3(0,1,0)));
        if (glm::length(pole) < 0.1f) pole = glm::normalize(glm::cross(dir, glm::vec3(1,0,0)));
        glm::vec3 bend = glm::normalize(pole);
        // Target at 60% reach, offset to create bend
        float reach = L1 + L2;
        glm::vec3 target = pRoot + dir * (reach * 0.55f) + bend * (reach * 0.25f * targetBendBias);
        // ensure reachable
        float td = glm::length(target - pRoot);
        if (td > reach * 0.98f) target = pRoot + glm::normalize(target-pRoot) * (reach * 0.8f);
        if (td < std::abs(L1-L2)*1.05f) target = pRoot + dir * ((std::abs(L1-L2) + reach)*0.5f);

        TwoBoneIKInput in;
        in.RootPos = pRoot; in.MidPos = pMid; in.EndPos = pEnd;
        in.TargetPos = target;
        in.PoleVector = bend; in.HasPoleVector = true;
        auto res = SolveTwoBoneIK(in);
        checks.Check(res.Valid, std::string(label) + ": solved");
        checks.Check(res.Reachable, std::string(label) + ": reachable");
        std::cout << "  [" << label << "] target=" << target.x << "," << target.y << "," << target.z
                  << " solvedEnd=" << res.SolvedEndPos.x << "," << res.SolvedEndPos.y << "," << res.SolvedEndPos.z
                  << " error=" << res.EndEffectorError << "m\n";
        checks.Check(res.EndEffectorError < 0.001f, std::string(label) + ": error < 1mm");
        checks.Check(std::abs(glm::length(res.SolvedMidPos-res.SolvedRootPos)-L1) < 0.001f, std::string(label) + ": L1 preserved");
        checks.Check(std::abs(glm::length(res.SolvedEndPos-res.SolvedMidPos)-L2) < 0.001f, std::string(label) + ": L2 preserved");

        // Out of range
        glm::vec3 farTarget = pRoot + dir * (reach * 1.8f);
        in.TargetPos = farTarget;
        auto res2 = SolveTwoBoneIK(in);
        checks.Check(res2.Valid, std::string(label) + ": out-of-range valid");
        checks.Check(!res2.Reachable, std::string(label) + ": out-of-range not reachable");
        checks.Check(res2.ClampedToMaxReach, std::string(label) + ": clamped max");
        checks.Check(std::isfinite(res2.SolvedEndPos.x) && std::isfinite(res2.SolvedMidPos.x), std::string(label) + ": finite");
        checks.Check(!std::isnan(res2.EndEffectorError), std::string(label) + ": no NaN");
        float extLen = glm::length(res2.SolvedEndPos - res2.SolvedRootPos);
        checks.Check(std::abs(extLen - reach) < 0.002f, std::string(label) + ": extended to max reach");

        return res.EndEffectorError < 0.001f;
    }
}

int main()
{
    TestChecks checks;
    try {
        const std::filesystem::path yanagiPath = "Assets/Models/Yanagi/Yanagi.fbx";
        if (!std::filesystem::exists(yanagiPath)) {
            std::cout << "Yanagi model not found at " << yanagiPath.generic_string() << "; skipping\n";
            std::cout << "two_bone_ik_yanagi_test: PASS checks=0 failures=0 (skipped)\n";
            return 0;
        }

        TestGlContext gl;
        ModelImporter importer;
        Model model = importer.Load(yanagiPath.string());
        checks.Check(model.SkeletonData != nullptr, "yanagi: skeleton loaded");
        if (!model.SkeletonData) {
            std::cout << "two_bone_ik_yanagi_test: FAIL checks="<<checks.Checks<<" failures="<<checks.Failures<<"\n";
            return 1;
        }

        const Skeleton& sk = *model.SkeletonData;
        std::cout << "Yanagi bones (" << sk.bones.size() << "):\n";
        for (size_t i=0;i<sk.bones.size();++i) {
            std::cout << "  ["<<i<<"] " << sk.bones[i].name << " parent=" << sk.bones[i].parentBoneIndex << "\n";
        }

        // Build a test SkeletonProfile using REAL Yanagi bone names (Bip001 naming).
        // We map semantic roles to actual bones present in the model.
        auto makeRef = [&](const std::string& boneName)->BoneRef {
            // Build a path from skeleton hierarchy (root->...->bone) using bone names.
            BoneRef r;
            auto it = sk.nameToIndex.find(boneName);
            if (it == sk.nameToIndex.end()) { r.PathSegments = {boneName}; return r; }
            std::vector<std::string> chain;
            int cur = static_cast<int>(it->second);
            while (cur >= 0 && static_cast<size_t>(cur) < sk.bones.size()) {
                chain.push_back(sk.bones[(size_t)cur].name);
                cur = sk.bones[(size_t)cur].parentBoneIndex;
            }
            std::reverse(chain.begin(), chain.end());
            r.PathSegments = chain;
            return r;
        };

        // Resolve by finding actual bone names in skeleton.
        auto findName = [&](const std::vector<std::string>& candidates)->std::string{
            for (auto& c: candidates) { if (sk.nameToIndex.count(c)) return c; }
            return {};
        };

        SkeletonProfile profile("Yanagi_TestProfile");
        // Left arm
        std::string lShoulder = findName({"Bip001 L UpperArm","Bip001 L Clavicle"});
        std::string lElbow    = findName({"Bip001 L Forearm"});
        std::string lWrist    = findName({"Bip001 L Hand"});
        // Left leg
        std::string lHip      = findName({"Bip001 L Thigh"});
        std::string lKnee     = findName({"Bip001 L Calf"});
        std::string lAnkle    = findName({"Bip001 L Foot"});

        std::cout << "Mapping: LShoulder="<<lShoulder<<" LElbow="<<lElbow<<" LWrist="<<lWrist
                  << " LHip="<<lHip<<" LKnee="<<lKnee<<" LAnkle="<<lAnkle<<"\n";

        bool hasArm = !lShoulder.empty() && !lElbow.empty() && !lWrist.empty();
        bool hasLeg = !lHip.empty() && !lKnee.empty() && !lAnkle.empty();
        checks.Check(hasArm, "yanagi: arm chain bones found");
        checks.Check(hasLeg, "yanagi: leg chain bones found");

        if (hasArm) {
            profile.AddBoneRef(makeRef(lShoulder));
            profile.AddBoneRef(makeRef(lElbow));
            profile.AddBoneRef(makeRef(lWrist));
            profile.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Left, makeRef(lShoulder));
            profile.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Left, makeRef(lElbow));
            profile.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Left, makeRef(lWrist));
        }
        if (hasLeg) {
            profile.AddBoneRef(makeRef(lHip));
            profile.AddBoneRef(makeRef(lKnee));
            profile.AddBoneRef(makeRef(lAnkle));
            profile.AddSemanticAssociation(SemanticRole("Hip"), Laterality::Left, makeRef(lHip));
            profile.AddSemanticAssociation(SemanticRole("Knee"), Laterality::Left, makeRef(lKnee));
            profile.AddSemanticAssociation(SemanticRole("Ankle"), Laterality::Left, makeRef(lAnkle));
        }

        if (hasArm) {
            SolveAndCheck(checks, sk, profile, "Yanagi-Arm(L)", RK("Shoulder",Laterality::Left), RK("Elbow",Laterality::Left), RK("Wrist",Laterality::Left), 1.0f);
        }
        if (hasLeg) {
            SolveAndCheck(checks, sk, profile, "Yanagi-Leg(L)", RK("Hip",Laterality::Left), RK("Knee",Laterality::Left), RK("Ankle",Laterality::Left), 1.0f);
        }

        // Also validate skeleton/profile not mutated
        checks.Check(model.SkeletonData != nullptr, "yanagi: skeleton still present");
        checks.Check(profile.Name == "Yanagi_TestProfile", "yanagi: profile name intact");

    } catch(const std::exception& e) {
        checks.Check(false, std::string("unexpected: ")+e.what());
    }

    std::cout << "two_bone_ik_yanagi_test: " << (checks.Failures==0?"PASS":"FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures==0?0:1;
}
