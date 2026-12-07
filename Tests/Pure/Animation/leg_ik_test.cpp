#include "Pure/TestSupport.hpp"

#include "Animation/LegIK.hpp"

#include <cmath>
#include <iostream>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat){ return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }

static LegIKInput MakeLeg(Laterality lat, glm::vec3 hip, glm::vec3 knee, glm::vec3 ankle, bool supported, float groundY, glm::vec3 groundPoint = glm::vec3(0))
{
    LegIKInput l;
    l.HipRole=RK("Hip",lat); l.KneeRole=RK("Knee",lat); l.AnkleRole=RK("Ankle",lat);
    l.HipPos=hip; l.KneePos=knee; l.AnklePos=ankle;
    l.PoleVector = glm::vec3(0,0,1); l.HasPoleVector=true;
    l.Contact.Supported=supported; l.Contact.GroundHeight=groundY; l.Contact.GroundPoint=groundPoint; l.Contact.GroundPoint.y=groundY;
    l.Contact.AnkleToPlantOffset = glm::vec3(0,0,0); // ankle is contact point
    return l;
}

static float MaxAbs(float a,float b){ return std::abs(a)>std::abs(b)?std::abs(a):std::abs(b); }

int main(){
    PureTest::Checks c;

    c.Section("1. Flat ground both supported");
    {
        // Simple vertical legs
        auto L = MakeLeg(Laterality::Left,  { -0.1f, 1.0f, 0}, {-0.1f, 0.5f, 0.05f}, {-0.1f, 0.0f, 0}, true, 0.0f, {-0.1f,0,0});
        auto R = MakeLeg(Laterality::Right, {  0.1f, 1.0f, 0}, { 0.1f, 0.5f, 0.05f}, { 0.1f, 0.0f, 0}, true, 0.0f, { 0.1f,0,0});
        auto r = SolveTwoLegGroundIK(L,R);
        c.Check(r.Ok, "ok");
        c.Check(r.Left.Solved && r.Right.Solved, "solved");
        std::cout << "  [FLAT] Lerr="<<r.Left.ContactError<<" Rerr="<<r.Right.ContactError<<" pelvisDY="<<r.PelvisDeltaY<<"\n";
        c.Check(r.Left.ContactError <= 0.02f, "left contact <=2cm");
        c.Check(r.Right.ContactError <= 0.02f, "right contact <=2cm");
        // lengths preserved
        float L1 = glm::length(L.KneePos-L.HipPos); float L2 = glm::length(L.AnklePos-L.KneePos);
        c.Check(std::abs(glm::length(r.Left.SolvedKneePos-r.Left.SolvedHipPos)-L1) < 0.002f, "L1 preserved");
        c.Check(std::abs(glm::length(r.Left.SolvedAnklePos-r.Left.SolvedKneePos)-L2) < 0.002f, "L2 preserved");
    }

    c.Section("2. Step: different ground heights");
    {
        // left foot on lower ground (y=0), right foot on step (y=0.2)
        auto L = MakeLeg(Laterality::Left,  { -0.1f, 1.0f, 0}, {-0.1f, 0.5f, 0.05f}, {-0.1f, 0.0f, 0}, true, 0.0f, {-0.1f,0,0});
        auto R = MakeLeg(Laterality::Right, {  0.1f, 1.0f, 0}, { 0.1f, 0.5f, 0.05f}, { 0.1f, 0.2f, 0}, true, 0.2f, { 0.1f,0,0.1f});
        // put right ankle target on step
        R.AnklePos = {0.1f, 0.2f, 0.0f};
        auto r = SolveTwoLegGroundIK(L,R);
        std::cout << "  [STEP] ok="<<r.Ok<<" Lerr="<<r.Left.ContactError<<" Rerr="<<r.Right.ContactError<<" pelvisDY="<<r.PelvisDeltaY<<"\n";
        for(auto&d:r.Diagnostics) std::cout << "    diag: "<<d<<"\n";
        c.Check(r.Left.Solved && r.Right.Solved, "solved");
        c.Check(r.Left.ContactError <= 0.02f, "left on floor <=2cm");
        c.Check(r.Right.ContactError <= 0.02f, "right on step <=2cm");
    }

    c.Section("3. Walk cycle on flat plane (synthetic)");
    {
        // Simulate simple walk: hips move forward, feet alternate support/swing.
        float groundY = 0.0f;
        float maxErr = 0.0f;
        int supportFrames = 0;
        for (int frame=0; frame<20; ++frame) {
            float t = frame / 19.0f;
            float hipX = t * 2.0f;
            glm::vec3 hipL = {hipX - 0.1f, 1.0f, 0.0f};
            glm::vec3 hipR = {hipX + 0.1f, 1.0f, 0.0f};
            // left foot: support on even phase
            bool leftSupport = (frame % 4) < 2;
            bool rightSupport = !leftSupport;
            glm::vec3 ankleL = leftSupport ? glm::vec3(hipX - 0.1f, 0.0f, 0.1f) : glm::vec3(hipX - 0.1f, 0.2f, 0.3f);
            glm::vec3 ankleR = rightSupport? glm::vec3(hipX + 0.1f, 0.0f, 0.1f) : glm::vec3(hipX + 0.1f, 0.2f, 0.3f);
            glm::vec3 kneeL = leftSupport ? glm::vec3(hipX - 0.1f, 0.5f, 0.08f) : glm::vec3(hipX - 0.1f, 0.6f, 0.15f);
            glm::vec3 kneeR = rightSupport? glm::vec3(hipX + 0.1f, 0.5f, 0.08f) : glm::vec3(hipX + 0.1f, 0.6f, 0.15f);

            auto L = MakeLeg(Laterality::Left, hipL, kneeL, ankleL, leftSupport, groundY, {ankleL.x,0,ankleL.z});
            auto R = MakeLeg(Laterality::Right, hipR, kneeR, ankleR, rightSupport, groundY, {ankleR.x,0,ankleR.z});
            auto res = SolveTwoLegGroundIK(L,R);
            if (leftSupport) { maxErr = std::max(maxErr, res.Left.ContactError); supportFrames++; c.Check(res.Left.ContactError <= 0.02f, "left support contact"); }
            if (rightSupport){ maxErr = std::max(maxErr, res.Right.ContactError); supportFrames++; c.Check(res.Right.ContactError <= 0.02f, "right support contact"); }
            // swing foot should not be forced to ground
            if (!leftSupport) c.Check(res.Left.Message.find("Swing") != std::string::npos, "left swing");
            if (!rightSupport) c.Check(res.Right.Message.find("Swing") != std::string::npos, "right swing");
        }
        std::cout << "  [WALK] maxSupportErr="<<maxErr<<" supportFrames="<<supportFrames<<"\n";
        c.Check(maxErr <= 0.02f, "max support error <= 2cm");
    }

    c.Section("4. Walk over step (two heights)");
    {
        float maxErr = 0.0f;
        int supportFrames=0;
        for (int frame=0; frame<20; ++frame) {
            float t = frame/19.0f;
            float hipX = t*2.0f;
            glm::vec3 hipL = {hipX - 0.1f, 1.0f, 0.0f};
            glm::vec3 hipR = {hipX + 0.1f, 1.0f, 0.0f};
            bool leftSupport = (frame % 4) < 2;
            bool rightSupport = !leftSupport;
            // left side on lower ground, right side on step at 0.15m
            float groundL = 0.0f;
            float groundR = 0.15f;
            glm::vec3 ankleL = leftSupport ? glm::vec3(hipX - 0.1f, groundL, 0.1f) : glm::vec3(hipX - 0.1f, groundL+0.25f, 0.3f);
            glm::vec3 ankleR = rightSupport? glm::vec3(hipX + 0.1f, groundR, 0.1f) : glm::vec3(hipX + 0.1f, groundR+0.25f, 0.3f);
            glm::vec3 kneeL = {hipX - 0.1f, 0.55f, 0.08f};
            glm::vec3 kneeR = {hipX + 0.1f, 0.60f, 0.08f};
            auto L = MakeLeg(Laterality::Left, hipL, kneeL, ankleL, leftSupport, groundL, {ankleL.x,groundL,ankleL.z});
            auto R = MakeLeg(Laterality::Right, hipR, kneeR, ankleR, rightSupport, groundR, {ankleR.x,groundR,ankleR.z});
            auto res = SolveTwoLegGroundIK(L,R);
            if (leftSupport) { maxErr = std::max(maxErr, res.Left.ContactError); supportFrames++; c.Check(res.Left.ContactError <= 0.02f, "left step contact"); }
            if (rightSupport){ maxErr = std::max(maxErr, res.Right.ContactError); supportFrames++; c.Check(res.Right.ContactError <= 0.02f, "right step contact"); }
            // ensure no foot below its own ground
            if (leftSupport) c.Check(res.Left.SolvedAnklePos.y >= groundL - 0.021f, "left not below ground");
            if (rightSupport) c.Check(res.Right.SolvedAnklePos.y >= groundR - 0.021f, "right not below ground");
        }
        std::cout << "  [STEP WALK] maxSupportErr="<<maxErr<<" supportFrames="<<supportFrames<<"\n";
        c.Check(maxErr <= 0.02f, "max step error <=2cm");
    }

    c.Section("5. Both swing / impossible / invalid");
    {
        auto L = MakeLeg(Laterality::Left,  { -0.1f, 1.0f, 0}, {-0.1f, 0.5f, 0.05f}, {-0.1f, 0.2f, 0}, false, 0.0f);
        auto R = MakeLeg(Laterality::Right, {  0.1f, 1.0f, 0}, { 0.1f, 0.5f, 0.05f}, { 0.1f, 0.2f, 0}, false, 0.0f);
        auto r = SolveTwoLegGroundIK(L,R);
        c.Check(r.Ok, "both swing ok");
        c.Check(r.Left.Message.find("Swing")!=std::string::npos, "swing left");
        c.Check(!r.PelvisAdjusted, "no pelvis adjust");

        // impossible: target too far horizontally
        auto L2 = MakeLeg(Laterality::Left,  { -0.1f, 1.0f, 0}, {-0.1f, 0.5f, 0.0f}, {-0.1f, 0.0f, 0}, true, 0.0f, {-5.0f,0,0});
        auto R2 = MakeLeg(Laterality::Right, {  0.1f, 1.0f, 0}, { 0.1f, 0.5f, 0.0f}, { 0.1f, 0.0f, 0}, true, 0.0f, { 0.1f,0,0});
        auto r2 = SolveTwoLegGroundIK(L2,R2);
        c.Check(!r2.Ok, "impossible reported");
        c.Check(!r2.Diagnostics.empty(), "has diagnostic");

        // invalid
        auto bad = L; bad.HipPos = glm::vec3(NAN);
        auto r3 = SolveTwoLegGroundIK(bad,R);
        c.Check(!r3.Ok, "invalid input");
    }

    c.Section("6. Determinism / no NaN");
    {
        auto L = MakeLeg(Laterality::Left,  { -0.1f, 1.0f, 0}, {-0.1f, 0.5f, 0.05f}, {-0.1f, 0.0f, 0}, true, 0.0f, {-0.1f,0,0});
        auto R = MakeLeg(Laterality::Right, {  0.1f, 1.0f, 0}, { 0.1f, 0.5f, 0.05f}, { 0.1f, 0.0f, 0}, true, 0.0f, { 0.1f,0,0});
        auto a = SolveTwoLegGroundIK(L,R);
        auto b = SolveTwoLegGroundIK(L,R);
        c.Check(std::abs(a.PelvisDeltaY-b.PelvisDeltaY) < 1e-6f, "deterministic pelvis");
        c.Check(std::abs(a.Left.ContactError-b.Left.ContactError) < 1e-6f, "deterministic error");
        c.Check(std::isfinite(a.Left.SolvedAnklePos.y), "finite");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
