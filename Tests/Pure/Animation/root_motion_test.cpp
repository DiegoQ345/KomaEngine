#include "Pure/TestSupport.hpp"

#include "Animation/RootMotionController.hpp"
#include "Animation/MotionClip.hpp"
#include "Core/Transform.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <iostream>
#include <vector>

using namespace KomaEngine::Animation;

static MotionClip MakeLinearRootClip()
{
    MotionClip clip; clip.Name="linear";
    // 0s -> (0,0,0), 0.5s -> (0.5,0,0), 1.0s -> (1,0,0)
    for (int i=0;i<3;i++){
        MotionFrame f; f.TimestampSeconds = i*0.5;
        MotionRootSample r; r.Position = glm::vec3((float)i*0.5f, 0.0f, 0.0f);
        f.Root = r;
        clip.Frames.push_back(f);
    }
    return clip;
}

static MotionClip MakeRotatingRootClip()
{
    // 90 degrees around Y per cycle (1 second), 3 samples
    MotionClip clip; clip.Name="rot";
    for (int i=0;i<3;i++){
        MotionFrame f; f.TimestampSeconds = i*0.5;
        MotionRootSample r;
        float deg = 90.0f * (float)i * 0.5f; // 0,45,90
        r.Rotation = glm::normalize(glm::angleAxis(glm::radians(deg), glm::vec3(0,1,0)));
        f.Root = r;
        clip.Frames.push_back(f);
    }
    return clip;
}

static MotionClip MakeVerticalRootClip()
{
    MotionClip clip; clip.Name="vert";
    for (int i=0;i<3;i++){
        MotionFrame f; f.TimestampSeconds = i*0.5;
        MotionRootSample r; r.Position = glm::vec3((float)i*0.2f, (float)i*0.3f, 0.0f);
        f.Root = r; clip.Frames.push_back(f);
    }
    return clip;
}

static float Len(const glm::vec3& v){ return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z); }

int main(){
    PureTest::Checks c;

    c.Section("1. Extract translation");
    {
        auto clip = MakeLinearRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::InPlace; cfg.ExtractTranslation=true;
        ctrl.SetConfig(cfg);
        auto e0 = ctrl.Evaluate(clip, 0.0, false);
        c.Check(e0.UsedRootMotion, "init has root");
        c.Check(e0.PoseRoot.has_value() && e0.PoseRoot->Position.has_value(), "pose root present");
        c.Check(Len(*e0.PoseRoot->Position) < 1e-5f, "inplace zeroed pos");

        auto e1 = ctrl.Evaluate(clip, 0.5, false);
        c.Check(Len(*e1.PoseRoot->Position) < 1e-5f, "inplace zeroed pos mid");
        Transform ttmp; ttmp.SetPosition(glm::vec3(10,0,0));
        RootMotionController::ApplyToTransform(e1, cfg, ttmp);
        c.Check(std::abs(ttmp.GetPosition().x - 10.0f) < 1e-5f, "inplace apply does not move entity");
        // In InPlace mode controller doesn't accumulate/apply to entity; ApplyToTransform would no-op.
    }

    c.Section("2. Extract rotation");
    {
        auto clip = MakeRotatingRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::InPlace; cfg.ExtractRotation=true;
        ctrl.SetConfig(cfg);
        ctrl.Evaluate(clip, 0.0, false);
        auto e1 = ctrl.Evaluate(clip, 1.0, false);
        c.Check(e1.PoseRoot.has_value() && e1.PoseRoot->Rotation.has_value(), "pose root rot present");
        // neutralized rotation should be identity
        glm::quat id(1,0,0,0);
        float dot = std::abs(glm::dot(glm::normalize(*e1.PoseRoot->Rotation), id));
        c.Check(dot > 0.999f, "rotation neutralized in pose");
    }

    c.Section("3. InPlace entity does not move");
    {
        auto clip = MakeLinearRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::InPlace;
        ctrl.SetConfig(cfg);
        Transform t; t.SetPosition(glm::vec3(5,0,0));
        ctrl.Evaluate(clip, 0.0, false);
        auto e = ctrl.Evaluate(clip, 1.0, false);
        RootMotionController::ApplyToTransform(e, cfg, t);
        c.Check(std::abs(t.GetPosition().x - 5.0f) < 1e-4f, "entity stayed");
        c.Check(std::abs(t.GetPosition().z) < 1e-4f, "z stayed");
    }

    c.Section("4. ApplyToEntity receives displacement");
    {
        auto clip = MakeLinearRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::ApplyToEntity;
        ctrl.SetConfig(cfg);
        Transform t; t.SetPosition(glm::vec3(0,0,0));
        ctrl.Evaluate(clip, 0.0, false);
        auto e = ctrl.Evaluate(clip, 1.0, false);
        RootMotionController::ApplyToTransform(e, cfg, t);
        c.Check(std::abs(t.GetPosition().x - 1.0f) < 1e-3f, "moved 1.0");
    }

    c.Section("5. No double application");
    {
        auto clip = MakeLinearRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::ApplyToEntity;
        ctrl.SetConfig(cfg);
        Transform t;
        ctrl.Evaluate(clip, 0.0, false);
        auto e1 = ctrl.Evaluate(clip, 1.0, false);
        RootMotionController::ApplyToTransform(e1, cfg, t);
        // pose root must be zeroed (not double applied)
        c.Check(e1.PoseRoot.has_value() && e1.PoseRoot->Position.has_value(), "pose root exists");
        c.Check(Len(*e1.PoseRoot->Position) < 1e-5f, "pose root translation removed");
        c.Check(std::abs(t.GetPosition().x - 1.0f) < 1e-3f, "entity moved exactly once");
    }

    c.Section("6. Lock vertical");
    {
        auto clip = MakeVerticalRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::ApplyToEntity; cfg.LockVertical=true;
        ctrl.SetConfig(cfg);
        Transform t; t.SetPosition(glm::vec3(0,2,0));
        ctrl.Evaluate(clip, 0.0, false);
        auto e = ctrl.Evaluate(clip, 1.0, false);
        RootMotionController::ApplyToTransform(e, cfg, t);
        c.Check(std::abs(t.GetPosition().y - 2.0f) < 1e-4f, "Y locked");
        c.Check(std::abs(t.GetPosition().x - 0.4f) < 1e-3f, "X moved");
    }

    c.Section("7. Ground height");
    {
        auto clip = MakeVerticalRootClip();
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::ApplyToEntity; cfg.ApplyGroundHeight=true; cfg.GroundHeight=0.5f;
        ctrl.SetConfig(cfg);
        Transform t; t.SetPosition(glm::vec3(0,0,0));
        ctrl.Evaluate(clip, 0.0, false);
        auto e = ctrl.Evaluate(clip, 1.0, false);
        RootMotionController::ApplyToTransform(e, cfg, t);
        c.Check(std::abs(t.GetPosition().y - 0.5f) < 1e-4f, "ground height enforced");
        c.Check(std::abs(t.GetPosition().x - 0.4f) < 1e-3f, "X still moved");
    }

    c.Section("8. Irregular timestamps");
    {
        MotionClip clip; clip.Name="irr";
        std::vector<double> times = {0.0, 0.1, 0.5, 0.9, 1.0};
        std::vector<float> xs = {0.0f, 0.2f, 0.4f, 0.8f, 1.0f};
        for(size_t i=0;i<times.size();++i){ MotionFrame f; f.TimestampSeconds=times[i]; MotionRootSample r; r.Position=glm::vec3(xs[i],0,0); f.Root=r; clip.Frames.push_back(f);} 
        RootMotionController ctrl; RootMotionConfig cfg; cfg.Mode=RootMotionMode::ApplyToEntity; ctrl.SetConfig(cfg);
        Transform t;
        ctrl.Evaluate(clip, 0.0, false);
        for (double tt : {0.1,0.5,0.9,1.0}) { auto e=ctrl.Evaluate(clip, tt, false); RootMotionController::ApplyToTransform(e,cfg,t); }
        c.Check(std::abs(t.GetPosition().x - 1.0f) < 1e-3f, "irregular timestamps total");
    }

    c.Section("9/10. Loop N cycles accumulated (acceptance)");
    {
        auto clip = MakeLinearRootClip(); // 1.0 unit per cycle
        RootMotionController ctrl;
        RootMotionConfig cfg; cfg.Mode = RootMotionMode::ApplyToEntity; ctrl.SetConfig(cfg);
        Transform t;
        const int N = 5;
        double clipDur = 1.0;
        // simulate playback: step through frames, wrap at end
        double time = 0.0;
        double step = 0.25; // 0.25s steps
        ctrl.Evaluate(clip, 0.0, true, clipDur);
        int cycles=0;
        double prevTime = 0.0;
        // run N cycles
        for (int k=0;k<N*4;k++) {
            time += step;
            if (time >= clipDur - 1e-9) {
                // evaluate at end, then wrap
                auto eEnd = ctrl.Evaluate(clip, clipDur, true, clipDur);
                RootMotionController::ApplyToTransform(eEnd, cfg, t);
                time = time - clipDur;
                cycles++;
                // evaluate at wrapped time
                auto eWrap = ctrl.Evaluate(clip, time, true, clipDur);
                RootMotionController::ApplyToTransform(eWrap, cfg, t);
                prevTime = time;
            } else {
                auto e = ctrl.Evaluate(clip, time, true, clipDur);
                RootMotionController::ApplyToTransform(e, cfg, t);
                prevTime = time;
            }
        }
        float expected = 5.0f;
        float got = t.GetPosition().x;
        float errPct = std::abs(got-expected)/expected*100.0f;
        std::cout << "  [N-CYCLES] expected="<<expected<<" got="<<got<<" err%="<<errPct<<"\\n";
        c.Check(errPct <= 5.0f, "within 5% tolerance");
        c.Check(std::abs(got-expected) < 0.25f, "absolute sanity");

        // InPlace mode same scenario: entity should not move
        RootMotionController ctrl2; cfg.Mode=RootMotionMode::InPlace; ctrl2.SetConfig(cfg);
        Transform t2; t2.SetPosition(glm::vec3(3,0,0));
        time=0.0; ctrl2.Evaluate(clip,0.0,true,clipDur);
        for (int k=0;k<N*4;k++) {
            time += step;
            if (time >= clipDur - 1e-9) {
                auto eEnd = ctrl2.Evaluate(clip, clipDur, true, clipDur);
                RootMotionController::ApplyToTransform(eEnd, cfg, t2);
                time = time - clipDur;
                auto eWrap = ctrl2.Evaluate(clip, time, true, clipDur);
                RootMotionController::ApplyToTransform(eWrap, cfg, t2);
            } else {
                auto e = ctrl2.Evaluate(clip, time, true, clipDur);
                RootMotionController::ApplyToTransform(e, cfg, t2);
            }
        }
        c.Check(std::abs(t2.GetPosition().x - 3.0f) < 1e-3f, "InPlace entity stayed across N cycles");
    }

    c.Section("11. Explicit reset");
    {
        auto clip = MakeLinearRootClip();
        RootMotionController ctrl; RootMotionConfig cfg; cfg.Mode=RootMotionMode::ApplyToEntity; ctrl.SetConfig(cfg);
        Transform t;
        ctrl.Evaluate(clip,0.0,false); auto e=ctrl.Evaluate(clip,1.0,false); RootMotionController::ApplyToTransform(e,cfg,t);
        c.Check(std::abs(t.GetPosition().x-1.0f)<1e-3f, "moved once");
        ctrl.Reset();
        // after reset, next evaluate initializes; no jump
        auto e2 = ctrl.Evaluate(clip,0.0,false);
        c.Check(!e2.HasEntityPositionDelta || Len(e2.EntityPositionDelta)<1e-6f, "reset no delta on init");
    }

    c.Section("12. Clip without root motion");
    {
        MotionClip clip; clip.Name="noroot";
        for(int i=0;i<3;i++){ MotionFrame f; f.TimestampSeconds=i*0.5; clip.Frames.push_back(f);} // no Root
        RootMotionController ctrl; RootMotionConfig cfg; cfg.Mode=RootMotionMode::ApplyToEntity; ctrl.SetConfig(cfg);
        Transform t; t.SetPosition(glm::vec3(7,0,0));
        ctrl.Evaluate(clip,0.0,false); auto e=ctrl.Evaluate(clip,1.0,false); RootMotionController::ApplyToTransform(e,cfg,t);
        c.Check(std::abs(t.GetPosition().x-7.0f)<1e-4f, "no root -> no move");
    }

    c.Section("13. Rotation-only accumulated (cycles)");
    {
        auto clip = MakeRotatingRootClip(); // 90 deg per cycle
        RootMotionController ctrl; RootMotionConfig cfg; cfg.Mode=RootMotionMode::ApplyToEntity; ctrl.SetConfig(cfg);
        Transform t;
        const int N=4; // 4 cycles = 360 deg
        double clipDur=1.0; double time=0.0; double step=0.25;
        ctrl.Evaluate(clip,0.0,true,clipDur);
        for(int k=0;k<N*4;k++){
            time+=step;
            if(time>=clipDur-1e-9){ auto eEnd=ctrl.Evaluate(clip,clipDur,true,clipDur); RootMotionController::ApplyToTransform(eEnd,cfg,t); time=time-clipDur; auto eW=ctrl.Evaluate(clip,time,true,clipDur); RootMotionController::ApplyToTransform(eW,cfg,t);} 
            else { auto e=ctrl.Evaluate(clip,time,true,clipDur); RootMotionController::ApplyToTransform(e,cfg,t);} 
        }
        // 4*90 = 360 degrees -> should be back to identity orientation
        glm::quat id(1,0,0,0);
        float ang = glm::degrees(2.0f*std::acos(std::clamp(std::abs(glm::dot(glm::normalize(t.GetRotation()), id)),0.0f,1.0f)));
        std::cout << "  [ROT CYCLES] 4 cycles angle-from-identity="<<ang<<" deg\\n";
        c.Check(ang < 5.0f, "rotation accumulated without jumps (near identity after 360)");
    }

    c.Section("14. Translation-only / no double-apply check on pose");
    {
        auto clip = MakeLinearRootClip();
        RootMotionController ctrl; RootMotionConfig cfg; cfg.Mode=RootMotionMode::ApplyToEntity; ctrl.SetConfig(cfg);
        ctrl.Evaluate(clip,0.0,false); auto e=ctrl.Evaluate(clip,0.5,false);
        c.Check(e.PoseRoot.has_value(), "pose root present");
        c.Check(e.PoseRoot->Position.has_value() && Len(*e.PoseRoot->Position)<1e-5f, "translation removed from pose");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
