#include "Pure/TestSupport.hpp"

#include "Animation/CharacterAnimationController.hpp"
#include "Animation/ConstantSemanticMotionSource.hpp"
#include "Animation/MobilityController.hpp"
#include "Assets/Animation.hpp"

#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <memory>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat) { return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }
static bool Near(float a, float b, float eps = 0.02f) { return std::fabs(a-b) <= eps; }

static AnimationClip MakeClip(float durationSec)
{
    AnimationClip clip;
    clip.Name = "test_clip";
    clip.TicksPerSecond = 1.0;
    clip.Duration = durationSec;
    // one track so it's valid
    AnimationTrack tr;
    tr.NodeIndex = 0; tr.NodeName = "Node0";
    tr.PositionKeys.push_back({0.0, glm::vec3(0,0,0)});
    tr.PositionKeys.push_back({durationSec, glm::vec3(1,0,0)});
    clip.Tracks.push_back(tr);
    return clip;
}

int main()
{
    PureTest::Checks c;

    c.Section("A - Playback advances time");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl;
        ctrl.BindPlayer(&player);
        c.Check(ctrl.PlayClip(&clip), "play clip");
        c.Check(ctrl.IsPlaying(), "is playing");
        c.Check(Near(ctrl.GetCurrentTime(), 0.0f), "time 0");
        ctrl.Update(0.5f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.5f), "time 0.5");
        ctrl.Update(0.25f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.75f), "time 0.75");
    }

    c.Section("B - Pause keeps time constant");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        ctrl.PlayClip(&clip);
        ctrl.Update(0.5f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.5f), "advanced");
        ctrl.Pause();
        c.Check(ctrl.IsPaused(), "paused");
        ctrl.Update(0.5f);
        ctrl.Update(0.5f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.5f), "time unchanged");
    }

    c.Section("C - Resume continues from paused time");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        ctrl.PlayClip(&clip);
        ctrl.Update(0.4f);
        ctrl.Pause();
        ctrl.Update(1.0f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.4f), "still paused");
        ctrl.Resume();
        c.Check(ctrl.IsPlaying(), "playing again");
        ctrl.Update(0.2f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.6f), "continued from 0.4");
    }

    c.Section("D - Seek repositions and does not fire intermediate events");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        int fired = 0;
        ctrl.SetEventCallback([&](const AnimationEventNotification&){ fired++; });
        ctrl.AddEvent({"mid", 0.5f, "p", true});
        ctrl.PlayClip(&clip);
        c.Check(ctrl.Seek(1.0f), "seek ok");
        c.Check(Near(ctrl.GetCurrentTime(), 1.0f), "time at seek target");
        c.Check(fired == 0, "no intermediate event on seek");
        // now seek back and play across event - should fire
        ctrl.Seek(0.0f);
        ctrl.Update(0.6f);
        c.Check(fired == 1, "event fires on crossing after seek");
    }

    c.Section("E - Duration");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(1.5f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        ctrl.PlayClip(&clip);
        c.Check(Near(ctrl.GetDuration(), 1.5f), "duration 1.5");
        // invalid clip
        AnimationPlayer p2; AnimationClip bad; bad.Name="bad"; bad.TicksPerSecond=0; bad.Duration=1;
        CharacterAnimationController c2; c2.BindPlayer(&p2);
        c.Check(!c2.PlayClip(&bad), "invalid clip rejected");
        c.Check(Near(c2.GetDuration(), 0.0f), "duration 0 when invalid");
    }

    c.Section("F - Layer weight delegates to MobilityController");
    {
        MobilityController mobility;
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Left), glm::quat(1,0,0,0));
        mobility.AddSource("base", std::make_shared<ConstantSemanticMotionSource>("base", pose), 0.8f, 0, true);
        CharacterAnimationController ctrl;
        ctrl.BindMobilityController(&mobility);
        auto w = ctrl.GetLayerWeight("base");
        c.Check(w.has_value() && Near(*w, 0.8f, 0.001f), "initial weight");
        c.Check(ctrl.SetLayerWeight("base", 0.25f), "set weight");
        auto w2 = ctrl.GetLayerWeight("base");
        c.Check(w2.has_value() && Near(*w2, 0.25f, 0.001f), "updated weight");
        // invalid
        c.Check(!ctrl.SetLayerWeight("base", -1.0f), "negative rejected");
        c.Check(!ctrl.SetLayerWeight("base", 2.0f), " >1 rejected");
        auto w3 = ctrl.GetLayerWeight("base");
        c.Check(w3.has_value() && Near(*w3, 0.25f, 0.001f), "weight unchanged after invalid");
        c.Check(!ctrl.SetLayerWeight("missing", 0.5f), "missing layer rejected");
    }

    c.Section("G - Event fires once on crossing (frame tolerance)");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        std::vector<AnimationEventNotification> events;
        ctrl.SetEventCallback([&](const AnimationEventNotification& n){ events.push_back(n); });
        c.Check(ctrl.AddEvent({"footstep", 0.5f, "left", true}), "add event");
        ctrl.PlayClip(&clip);
        ctrl.Update(0.48f);
        c.Check(events.empty(), "not fired before crossing");
        ctrl.Update(0.04f); // now 0.52, crosses 0.5
        c.Check(events.size() == 1, "fired once");
        if (!events.empty()) {
            c.Check(events[0].EventId == "footstep", "event id");
            c.Check(Near(events[0].EventTimeSeconds, 0.5f, 0.001f), "marked time");
            c.Check(Near(events[0].CurrentTimeSeconds, 0.52f, 0.02f), "current time at detection");
            c.Check(std::fabs(events[0].CurrentTimeSeconds - 0.5f) <= (1.0f/60.0f + 0.05f), "within a frame-ish tolerance");
        }
        ctrl.Update(0.1f);
        c.Check(events.size() == 1, "not duplicated");
    }

    c.Section("H - Multiple events and same-instant events");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        std::vector<std::string> fired;
        ctrl.SetEventCallback([&](const AnimationEventNotification& n){ fired.push_back(n.EventId); });
        ctrl.AddEvent({"a", 0.2f, "", true});
        ctrl.AddEvent({"b", 0.5f, "", true});
        ctrl.AddEvent({"c", 0.5f, "", true}); // same time
        ctrl.AddEvent({"d", 0.8f, "", true});
        ctrl.PlayClip(&clip);
        ctrl.Update(1.0f); // crosses all
        c.Check(fired.size() == 4, "all fired");
        c.Check(fired[0] == "a", "a first");
        c.Check((fired[1] == "b" && fired[2] == "c") || (fired[1]=="c"&&fired[2]=="b"), "b/c at same time");
        c.Check(fired[3] == "d", "d last");
    }

    c.Section("I - Pause prevents event, resume allows it");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        int fired = 0;
        ctrl.SetEventCallback([&](const AnimationEventNotification&){ fired++; });
        ctrl.AddEvent({"hit", 0.5f, "", true});
        ctrl.PlayClip(&clip);
        ctrl.Update(0.4f);
        ctrl.Pause();
        ctrl.Update(0.2f); // would cross if playing
        c.Check(fired == 0, "not fired while paused");
        ctrl.Resume();
        ctrl.Update(0.2f); // crosses 0.5
        c.Check(fired == 1, "fired after resume");
    }

    c.Section("J - Determinism");
    {
        auto run = [&](){
            AnimationPlayer player;
            AnimationClip clip = MakeClip(2.0f);
            CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
            std::vector<float> times;
            std::vector<std::string> ids;
            ctrl.SetEventCallback([&](const AnimationEventNotification& n){ ids.push_back(n.EventId); times.push_back(n.CurrentTimeSeconds); });
            ctrl.AddEvent({"e1", 0.3f, "", true});
            ctrl.AddEvent({"e2", 0.7f, "", true});
            ctrl.PlayClip(&clip);
            for (int i=0;i<10;i++) ctrl.Update(0.1f);
            return std::pair{ids, times};
        };
        auto a = run();
        auto b = run();
        c.Check(a.first == b.first, "same event ids");
        bool sameTimes = a.second.size() == b.second.size();
        for (size_t i=0; sameTimes && i<a.second.size(); ++i) sameTimes = Near(a.second[i], b.second[i], 0.0001f);
        c.Check(sameTimes, "same times");
    }

    c.Section("K - Stop resets and allows replay");
    {
        AnimationPlayer player;
        AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        int fired = 0;
        ctrl.SetEventCallback([&](const AnimationEventNotification&){ fired++; });
        ctrl.AddEvent({"x", 0.5f, "", true});
        ctrl.PlayClip(&clip);
        ctrl.Update(0.6f);
        c.Check(fired == 1, "fired");
        ctrl.Stop();
        c.Check(Near(ctrl.GetCurrentTime(), 0.0f), "time reset");
        ctrl.PlayClip(&clip);
        ctrl.Update(0.6f);
        c.Check(fired == 2, "fired again after replay");
    }

    c.Section("L - State machine mode (PlayState/Pause/Resume/Seek/Duration)");
    {
        AnimationStateMachine sm;
        AnimationClip idle = MakeClip(2.0f); idle.Name = "idle";
        AnimationClip walk = MakeClip(1.0f); walk.Name = "walk";
        sm.SetClip(AnimationState::Idle, &idle);
        sm.SetClip(AnimationState::Walk, &walk);
        CharacterAnimationController ctrl;
        ctrl.BindStateMachine(&sm);
        c.Check(ctrl.PlayState(AnimationState::Idle), "play idle");
        c.Check(ctrl.IsPlaying(), "playing");
        c.Check(Near(ctrl.GetDuration(), 2.0f), "idle duration");
        ctrl.Update(0.5f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.5f), "advanced");
        ctrl.Pause();
        ctrl.Update(0.5f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.5f), "paused holds time");
        ctrl.Resume();
        ctrl.Update(0.25f);
        c.Check(Near(ctrl.GetCurrentTime(), 0.75f), "resumed");
        c.Check(ctrl.Seek(0.1f), "seek ok");
        c.Check(Near(ctrl.GetCurrentTime(), 0.1f), "seeked");
        c.Check(ctrl.PlayState(AnimationState::Walk), "play walk");
        c.Check(Near(ctrl.GetDuration(), 1.0f), "walk duration");
    }

    c.Section("M - No event duplication / fired once per crossing");
    {
        AnimationPlayer player; AnimationClip clip = MakeClip(2.0f);
        CharacterAnimationController ctrl; ctrl.BindPlayer(&player);
        int fired = 0; ctrl.SetEventCallback([&](const AnimationEventNotification&){ fired++; });
        ctrl.AddEvent({"m", 0.3f, "", true});
        ctrl.PlayClip(&clip);
        for (int i=0;i<20;i++) ctrl.Update(0.05f); // passes 0.3 once
        c.Check(fired == 1, "fired exactly once");
        // seeking back and crossing again should fire again (policy: seek resets fired state)
        ctrl.Seek(0.0f);
        ctrl.Update(0.4f);
        c.Check(fired == 2, "fires again after seek+crossing");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
