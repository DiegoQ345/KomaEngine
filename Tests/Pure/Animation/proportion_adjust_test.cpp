#include "Pure/TestSupport.hpp"

#include "Animation/MotionProportionAdjuster.hpp"
#include "Animation/MotionClip.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/vec3.hpp>
#include <cmath>
#include <iostream>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat){ return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }

static MotionJointSample JS(const char* role, Laterality lat, glm::vec3 pos){
    MotionJointSample s; s.Joint = RK(role,lat); s.Position = pos; return s;
}

static MotionClip MakeWalkClip(float scale=1.0f)
{
    // Simple synthetic walk: 21 frames, 30fps, ground at y=0.
    // Legs: hip at y=1.0*scale, knee at 0.5*scale, ankle at 0.0 when in support.
    // Left and right alternate support/swing.
    MotionClip clip;
    clip.Name = "walk_test";
    clip.Units.Unit = DistanceUnit::Meters;
    clip.Units.MetersPerUnit = 1.0;
    clip.Units.UnitProvenance = MetadataProvenance::ExplicitUser;
    const int N=21;
    for(int i=0;i<N;i++){
        float t = (float)i / (N-1); // 0..1
        double ts = i * (1.0/30.0);
        MotionFrame f; f.TimestampSeconds = ts;
        // pelvis/root moves forward
        float rootX = t * 1.0f * scale;
        float pelvisY = 1.0f * scale;
        f.Root = MotionRootSample{}; f.Root->Position = glm::vec3(rootX, pelvisY, 0);

        // phase: left support for first half, right support for second half (simple)
        bool leftSupport = (i <= 10);
        bool rightSupport = (i >= 10);
        float swingLift = 0.08f * scale; // 8cm swing lift

        float lAnkleY = leftSupport ? 0.0f : swingLift * std::sin((float)(i-10) / 10.0f * 3.14159265f);
        float rAnkleY = rightSupport ? 0.0f : swingLift * std::sin((float)(i) / 10.0f * 3.14159265f);
        // keep support exactly on ground
        if (leftSupport) lAnkleY = 0.0f;
        if (rightSupport) rAnkleY = 0.0f;

        // hips
        glm::vec3 hipL(rootX + 0.1f*scale, pelvisY - 0.0f,  0.05f*scale);
        glm::vec3 hipR(rootX - 0.1f*scale, pelvisY - 0.0f, -0.05f*scale);
        // knees (midway, slight forward)
        glm::vec3 kneeL(rootX + 0.1f*scale, 0.5f*scale + lAnkleY*0.3f, 0.05f*scale + 0.02f*scale);
        glm::vec3 kneeR(rootX - 0.1f*scale, 0.5f*scale + rAnkleY*0.3f, -0.05f*scale + 0.02f*scale);
        // ankles
        glm::vec3 ankL(rootX + 0.1f*scale, lAnkleY, 0.05f*scale);
        glm::vec3 ankR(rootX - 0.1f*scale, rAnkleY, -0.05f*scale);

        f.Joints.push_back(JS("Pelvis", Laterality::Center, glm::vec3(rootX, pelvisY, 0)));
        f.Joints.push_back(JS("Hip", Laterality::Left, hipL));
        f.Joints.push_back(JS("Hip", Laterality::Right, hipR));
        f.Joints.push_back(JS("Knee", Laterality::Left, kneeL));
        f.Joints.push_back(JS("Knee", Laterality::Right, kneeR));
        f.Joints.push_back(JS("Ankle", Laterality::Left, ankL));
        f.Joints.push_back(JS("Ankle", Laterality::Right, ankR));
        clip.Frames.push_back(std::move(f));
    }
    return clip;
}

static float AnkleY(const MotionFrame& f, Laterality lat){
    for (auto& j: f.Joints) if (j.Joint.Role==SemanticRoles::Ankle && j.Joint.Lat==lat && j.Position) return j.Position->y;
    return NAN;
}
static float HipY(const MotionFrame& f, Laterality lat){
    for (auto& j: f.Joints) if (j.Joint.Role==SemanticRoles::Hip && j.Joint.Lat==lat && j.Position) return j.Position->y;
    return NAN;
}

int main(){
    PureTest::Checks c;

    c.Section("A. Identity proportions");
    {
        auto clip = MakeWalkClip(1.0f);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.5f; cfg.TargetLeftShinLength=0.5f;
        cfg.TargetRightThighLength=0.5f; cfg.TargetRightShinLength=0.5f;
        cfg.GroundHeight = 0.0f; cfg.AutoDetectGroundHeight=false;
        auto res = AdjustMotionClipProportions(clip, cfg);
        c.Check(res.Report.Ok, "ok");
        float maxErr=0;
        for (size_t i=0;i<clip.Frames.size();++i){
            maxErr = std::max(maxErr, std::abs(AnkleY(res.Clip.Frames[i], Laterality::Left)-AnkleY(clip.Frames[i],Laterality::Left)));
            maxErr = std::max(maxErr, std::abs(AnkleY(res.Clip.Frames[i], Laterality::Right)-AnkleY(clip.Frames[i],Laterality::Right)));
        }
        c.Check(maxErr < 0.02f, "identity keeps feet near original (<2cm)");
    }

    c.Section("B. Rig +20% taller (acceptance)");
    {
        auto clip = MakeWalkClip(1.0f);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.6f; cfg.TargetLeftShinLength=0.6f; // +20%
        cfg.TargetRightThighLength=0.6f; cfg.TargetRightShinLength=0.6f;
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        cfg.SupportHeightEpsilon=0.02f; cfg.SupportVerticalSpeedEpsilon=0.5f;
        auto res = AdjustMotionClipProportions(clip, cfg);
        c.Check(res.Report.Ok, "ok");
        c.Check(std::abs(res.Report.LeftThigh.AutoRatio - 1.2f) < 0.01f, "left thigh ratio 1.2");
        c.Check(std::abs(res.Report.LeftShin.AutoRatio - 1.2f) < 0.01f, "left shin ratio 1.2");

        // support intervals: left support frames 0..10, right support 10..20
        float maxSupportErrL=0, maxSupportErrR=0;
        for (size_t i=0;i<res.Clip.Frames.size();++i){
            bool lSup = res.Report.LeftPhasePerFrame[i]==FootContactPhase::Support;
            bool rSup = res.Report.RightPhasePerFrame[i]==FootContactPhase::Support;
            float ly = AnkleY(res.Clip.Frames[i], Laterality::Left);
            float ry = AnkleY(res.Clip.Frames[i], Laterality::Right);
            if (lSup) { maxSupportErrL = std::max(maxSupportErrL, std::abs(ly - 0.0f)); std::cout<<"  [SUPPORT L +"<<20<<"%] frame="<<i<<" y="<<ly<<" err="<<std::abs(ly)<<"\\n"; }
            if (rSup) { maxSupportErrR = std::max(maxSupportErrR, std::abs(ry - 0.0f)); std::cout<<"  [SUPPORT R +"<<20<<"%] frame="<<i<<" y="<<ry<<" err="<<std::abs(ry)<<"\\n"; }
        }
        std::cout << "  [MAX SUPPORT ERR +20%] L="<<maxSupportErrL<<" R="<<maxSupportErrR<<"\\n";
        c.Check(maxSupportErrL < 0.02f, "left foot support <2cm (+20%)");
        c.Check(maxSupportErrR < 0.02f, "right foot support <2cm (+20%)");
    }

    c.Section("C. Rig -20% shorter (acceptance)");
    {
        auto clip = MakeWalkClip(1.0f);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.4f; cfg.TargetLeftShinLength=0.4f; // -20%
        cfg.TargetRightThighLength=0.4f; cfg.TargetRightShinLength=0.4f;
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        cfg.SupportHeightEpsilon=0.02f; cfg.SupportVerticalSpeedEpsilon=0.5f;
        auto res = AdjustMotionClipProportions(clip, cfg);
        c.Check(res.Report.Ok, "ok");
        float maxSupportErrL=0, maxSupportErrR=0;
        for (size_t i=0;i<res.Clip.Frames.size();++i){
            bool lSup = res.Report.LeftPhasePerFrame[i]==FootContactPhase::Support;
            bool rSup = res.Report.RightPhasePerFrame[i]==FootContactPhase::Support;
            float ly = AnkleY(res.Clip.Frames[i], Laterality::Left);
            float ry = AnkleY(res.Clip.Frames[i], Laterality::Right);
            if (lSup) { maxSupportErrL = std::max(maxSupportErrL, std::abs(ly - 0.0f)); std::cout<<"  [SUPPORT L -"<<20<<"%] frame="<<i<<" y="<<ly<<" err="<<std::abs(ly)<<"\\n"; }
            if (rSup) { maxSupportErrR = std::max(maxSupportErrR, std::abs(ry - 0.0f)); std::cout<<"  [SUPPORT R -"<<20<<"%] frame="<<i<<" y="<<ry<<" err="<<std::abs(ry)<<"\\n"; }
        }
        std::cout << "  [MAX SUPPORT ERR -20%] L="<<maxSupportErrL<<" R="<<maxSupportErrR<<"\\n";
        c.Check(maxSupportErrL < 0.02f, "left foot support <2cm (-20%)");
        c.Check(maxSupportErrR < 0.02f, "right foot support <2cm (-20%)");
    }

    c.Section("D. Manual multipliers");
    {
        auto clip = MakeWalkClip(1.0f);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.5f; cfg.TargetLeftShinLength=0.5f;
        cfg.TargetRightThighLength=0.5f; cfg.TargetRightShinLength=0.5f;
        cfg.LeftThighMultiplier = 1.1f; // only left thigh
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        auto res = AdjustMotionClipProportions(clip, cfg);
        c.Check(std::abs(res.Report.LeftThigh.EffectiveRatio - 1.1f) < 0.001f, "left thigh effective ratio");
        c.Check(std::abs(res.Report.LeftShin.EffectiveRatio - 1.0f) < 0.001f, "left shin unaffected");
        c.Check(std::abs(res.Report.RightThigh.EffectiveRatio - 1.0f) < 0.001f, "right thigh unaffected");
    }

    c.Section("E. Asymmetry");
    {
        auto clip = MakeWalkClip(1.0f);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.6f; cfg.TargetLeftShinLength=0.6f; // left +20%
        cfg.TargetRightThighLength=0.4f; cfg.TargetRightShinLength=0.4f; // right -20%
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        cfg.SupportHeightEpsilon=0.02f; cfg.SupportVerticalSpeedEpsilon=0.5f;
        auto res = AdjustMotionClipProportions(clip, cfg);
        c.Check(std::abs(res.Report.LeftThigh.AutoRatio - 1.2f) < 0.01f, "left ratio 1.2");
        c.Check(std::abs(res.Report.RightThigh.AutoRatio - 0.8f) < 0.01f, "right ratio 0.8");
        c.Check(std::abs(res.Report.LeftThigh.AutoRatio - res.Report.RightThigh.AutoRatio) > 0.1f, "asymmetry preserved");
    }

    c.Section("G. Swing not flattened");
    {
        auto clip = MakeWalkClip(1.0f);
        // find a swing frame for left (later frames)
        int swingFrame = 15;
        float origSwingY = AnkleY(clip.Frames[swingFrame], Laterality::Left);
        c.Check(origSwingY > 0.01f, "original swing lifted");
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.6f; cfg.TargetLeftShinLength=0.6f;
        cfg.TargetRightThighLength=0.6f; cfg.TargetRightShinLength=0.6f;
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        cfg.SupportHeightEpsilon=0.02f; cfg.SupportVerticalSpeedEpsilon=0.5f;
        auto res = AdjustMotionClipProportions(clip, cfg);
        float newSwingY = AnkleY(res.Clip.Frames[swingFrame], Laterality::Left);
        std::cout << "  [SWING] origY="<<origSwingY<<" newY="<<newSwingY<<"\\n";
        c.Check(newSwingY > 0.005f, "swing not flattened to ground");
    }

    c.Section("H. Invalid data / no silent invention");
    {
        auto clip = MakeWalkClip(1.0f);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.0f; cfg.TargetLeftThighLength=0.5f; // invalid source
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        auto res = AdjustMotionClipProportions(clip, cfg);
        c.Check(!res.Report.LeftThigh.Valid, "invalid source length reported");
        c.Check(!res.Report.Diagnostics.empty(), "diagnostics present");

        // NaN multiplier
        SegmentProportionConfig bad = cfg;
        bad.LeftThighMultiplier = NAN;
        auto res2 = AdjustMotionClipProportions(clip, bad);
        c.Check(!res2.Report.LeftThigh.Valid, "NaN multiplier rejected");
    }

    c.Section("I. Non-destructive + deterministic");
    {
        auto clip = MakeWalkClip(1.0f);
        float origY = AnkleY(clip.Frames[0], Laterality::Left);
        SegmentProportionConfig cfg;
        cfg.SourceLeftThighLength=0.5f; cfg.SourceLeftShinLength=0.5f;
        cfg.SourceRightThighLength=0.5f; cfg.SourceRightShinLength=0.5f;
        cfg.TargetLeftThighLength=0.6f; cfg.TargetLeftShinLength=0.6f;
        cfg.TargetRightThighLength=0.6f; cfg.TargetRightShinLength=0.6f;
        cfg.GroundHeight=0.0f; cfg.AutoDetectGroundHeight=false;
        auto r1 = AdjustMotionClipProportions(clip, cfg);
        auto r2 = AdjustMotionClipProportions(clip, cfg);
        c.Check(AnkleY(clip.Frames[0], Laterality::Left) == origY, "original unchanged");
        c.Check(r1.Report.DetectedGroundHeight == r2.Report.DetectedGroundHeight, "deterministic ground");
        bool same=true;
        for(size_t i=0;i<r1.Clip.Frames.size();++i){ if(std::abs(AnkleY(r1.Clip.Frames[i],Laterality::Left)-AnkleY(r2.Clip.Frames[i],Laterality::Left))>1e-6f) same=false; }
        c.Check(same, "deterministic output");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
