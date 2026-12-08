#pragma once

#include "Animation/AnimationPlayer.hpp"
#include "Animation/AnimationStateMachine.hpp"
#include "Animation/MobilityController.hpp"
#include "Assets/Animation.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    struct AnimationEvent
    {
        std::string Id;
        float TimeSeconds = 0.0f;
        std::string Payload;
        bool Enabled = true;
    };

    struct AnimationEventNotification
    {
        std::string EventId;
        std::string Payload;
        float EventTimeSeconds = 0.0f;
        float CurrentTimeSeconds = 0.0f;
        // Source info (one may be empty depending on mode)
        std::string ClipName;
        std::string StateName;
    };

    // 08-163: High-level animation control API.
    //
    // Responsibilities:
    // - Wraps AnimationPlayer / AnimationStateMachine / MobilityController without duplicating them.
    // - Provides play/pause/resume/stop/seek/time/duration/layer-weight controls.
    // - Detects time-marker events when Update() advances playback.
    //
    // Update ownership:
    // - Call Update(deltaTimeSeconds) on this controller as the single advance path for the bound player/state machine.
    // - Do NOT also call Update() directly on the bound AnimationPlayer/AnimationStateMachine during the same tick,
    //   or playback/events will advance twice.
    //
    // Event policy:
    // - Events fire when playback crosses their time in the interval (previousTime, newTime].
    // - No exact-equality comparison is required.
    // - An event fires once per valid crossing. It does not repeat while time stays past the mark.
    // - Pause does not fire events. Resume continues from current time.
    // - Seek repositions time WITHOUT firing intermediate events. Fired-state is reset on Seek so events can fire
    //   again on future crossings (documented policy).
    // - Play (from stopped) / Stop reset playback time and fired-state.
    // - Loop wrap: if playback loops and wraps (prev > new), crossings are evaluated over (prev, duration] U [0, new].
    //
    // Limitations:
    // - Event detection is based on controller-driven Update/Seek/Play/Stop state; external mutation of bound internals
    //   can desynchronize event state.
    // - State-machine transitions use AnimationStateMachine's own timing; events are evaluated against controller time.
    class CharacterAnimationController
    {
    public:
        using EventCallback = std::function<void(const AnimationEventNotification&)>;

        CharacterAnimationController() = default;

        void BindPlayer(AnimationPlayer* player) { m_Player = player; m_StateMachine = nullptr; }
        void BindStateMachine(AnimationStateMachine* sm) { m_StateMachine = sm; m_Player = nullptr; }
        void BindMobilityController(MobilityController* mobility) { m_Mobility = mobility; }

        AnimationPlayer* GetBoundPlayer() const { return m_Player; }
        AnimationStateMachine* GetBoundStateMachine() const { return m_StateMachine; }
        MobilityController* GetBoundMobilityController() const { return m_Mobility; }

        // --- Playback ---
        bool PlayClip(const KomaEngine::AnimationClip* clip)
        {
            if (m_Player == nullptr || clip == nullptr) return false;
            if (!m_Player->SetClip(clip)) return false;
            m_Player->Play();
            ResetFiredEvents();
            m_PrevTime = GetCurrentTime(); // baseline (usually 0)
            m_HasPrevTime = true;
            return true;
        }

        bool PlayState(AnimationState state)
        {
            if (m_StateMachine == nullptr) return false;
            if (!m_StateMachine->SetState(state)) return false;
            ResetFiredEvents();
            m_PrevTime = GetCurrentTime();
            m_HasPrevTime = true;
            return true;
        }

        // Prompt-name alias
        bool Play(const KomaEngine::AnimationClip* clip) { return PlayClip(clip); }

        bool BeginTransition(AnimationState state, float durationSeconds)
        {
            if (m_StateMachine == nullptr) return false;
            return m_StateMachine->BeginTransition(state, durationSeconds);
        }

        void Pause()
        {
            if (m_StateMachine) m_StateMachine->Pause();
            else if (m_Player) m_Player->Pause();
        }

        void Resume()
        {
            if (m_StateMachine) { m_StateMachine->Resume(); return; }
            if (m_Player) m_Player->Play(); // resumes when paused
        }

        void Stop()
        {
            if (m_StateMachine)
            {
                m_StateMachine->Stop();
            }
            else if (m_Player)
            {
                m_Player->Stop();
            }
            ResetFiredEvents();
            m_HasPrevTime = false;
        }

        bool Seek(float timeSeconds)
        {
            if (!std::isfinite(timeSeconds)) return false;
            bool ok = false;
            if (m_StateMachine)
            {
                ok = m_StateMachine->SetTime(timeSeconds);
            }
            else if (m_Player)
            {
                ok = m_Player->SetTime(timeSeconds);
            }
            // Policy: Seek does not emit intermediate events. Reset fired-state so future crossings can fire.
            ResetFiredEvents();
            m_PrevTime = GetCurrentTime();
            m_HasPrevTime = true; // baseline at seek position (no retroactive fire)
            return ok;
        }

        bool SetTime(float timeSeconds) { return Seek(timeSeconds); }

        float GetCurrentTime() const
        {
            if (m_StateMachine) return m_StateMachine->GetPlayer().GetTime();
            if (m_Player) return m_Player->GetTime();
            return 0.0f;
        }

        float GetDuration() const
        {
            if (m_StateMachine) return m_StateMachine->GetPlayer().GetDuration();
            if (m_Player) return m_Player->GetDuration();
            return 0.0f;
        }

        bool IsPlaying() const
        {
            if (m_StateMachine) return m_StateMachine->GetPlayer().IsPlaying();
            if (m_Player) return m_Player->IsPlaying();
            return false;
        }

        bool IsPaused() const
        {
            if (m_StateMachine) return m_StateMachine->GetPlayer().IsPaused();
            if (m_Player) return m_Player->IsPaused();
            return false;
        }

        bool IsStopped() const
        {
            // No explicit stopped accessor on player; derive.
            if (m_StateMachine) {
                const auto& p = m_StateMachine->GetPlayer();
                return !p.IsPlaying() && !p.IsPaused() && p.GetTime() == 0.0f;
            }
            if (m_Player) return !m_Player->IsPlaying() && !m_Player->IsPaused() && m_Player->GetTime() == 0.0f;
            return true;
        }

        // --- Layers (delegates to MobilityController) ---
        bool SetLayerWeight(const std::string& sourceName, float weight)
        {
            if (m_Mobility == nullptr) return false;
            if (!std::isfinite(weight) || weight < 0.0f || weight > 1.0f) return false;
            return m_Mobility->SetWeight(sourceName, weight);
        }

        std::optional<float> GetLayerWeight(const std::string& sourceName) const
        {
            if (m_Mobility == nullptr) return std::nullopt;
            for (const auto& e : m_Mobility->GetEntries())
                if (e.Name == sourceName) return e.Weight;
            return std::nullopt;
        }

        // --- Events ---
        bool AddEvent(AnimationEvent ev)
        {
            if (ev.Id.empty()) return false;
            if (!std::isfinite(ev.TimeSeconds) || ev.TimeSeconds < 0.0f) return false;
            // replace existing with same id
            for (auto& e : m_Events) {
                if (e.Event.Id == ev.Id) { e.Event = std::move(ev); e.Fired = false; return true; }
            }
            m_Events.push_back({std::move(ev), false});
            return true;
        }

        bool RemoveEvent(const std::string& id)
        {
            for (std::size_t i = 0; i < m_Events.size(); ++i)
            {
                if (m_Events[i].Event.Id == id)
                {
                    m_Events.erase(m_Events.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        void ClearEvents() { m_Events.clear(); }

        const std::vector<AnimationEvent> GetEvents() const
        {
            std::vector<AnimationEvent> out;
            out.reserve(m_Events.size());
            for (const auto& e : m_Events) out.push_back(e.Event);
            return out;
        }

        void SetEventCallback(EventCallback cb) { m_Callback = std::move(cb); }
        void ClearEventCallback() { m_Callback = nullptr; }
        // Prompt-name aliases
        bool RegisterAnimationEvent(const AnimationEvent& ev) { return AddEvent(ev); }
        void OnAnimationEvent(EventCallback cb) { SetEventCallback(std::move(cb)); }

        // --- Update ---
        // Advances bound state machine/player and detects events. Single advance path.
        void Update(float deltaTimeSeconds)
        {
            if (!std::isfinite(deltaTimeSeconds) || deltaTimeSeconds <= 0.0f)
                return;

            const float prev = GetCurrentTime();
            const float duration = GetDuration();
            const bool wasPlaying = IsPlaying();

            if (m_StateMachine)
            {
                m_StateMachine->Update(deltaTimeSeconds);
            }
            else if (m_Player)
            {
                m_Player->Update(deltaTimeSeconds);
            }
            else
            {
                return;
            }

            const float next = GetCurrentTime();
            if (!wasPlaying)
            {
                m_PrevTime = next;
                m_HasPrevTime = true;
                return;
            }

            DetectEvents(prev, next, duration);
            m_PrevTime = next;
            m_HasPrevTime = true;
        }

    private:
        struct EventRecord
        {
            AnimationEvent Event;
            bool Fired = false;
        };

        void ResetFiredEvents()
        {
            for (auto& e : m_Events) e.Fired = false;
        }

        bool IsLoopingActive() const
        {
            if (m_StateMachine) return m_StateMachine->GetPlayer().IsLooping();
            if (m_Player) return m_Player->IsLooping();
            return false;
        }

        std::string CurrentClipName() const
        {
            const KomaEngine::AnimationClip* clip = nullptr;
            if (m_StateMachine) clip = m_StateMachine->GetPlayer().GetClip();
            else if (m_Player) clip = m_Player->GetClip();
            return clip ? clip->Name : std::string{};
        }

        std::string CurrentStateName() const
        {
            if (!m_StateMachine) return {};
            switch (m_StateMachine->GetCurrentState())
            {
                case AnimationState::Idle: return "Idle";
                case AnimationState::Walk: return "Walk";
                case AnimationState::Run: return "Run";
            }
            return {};
        }

        void EmitEvent(const EventRecord& rec, float currentTime)
        {
            if (!m_Callback) return;
            AnimationEventNotification n;
            n.EventId = rec.Event.Id;
            n.Payload = rec.Event.Payload;
            n.EventTimeSeconds = rec.Event.TimeSeconds;
            n.CurrentTimeSeconds = currentTime;
            n.ClipName = CurrentClipName();
            n.StateName = CurrentStateName();
            m_Callback(n);
        }

        void DetectRange(float rangeStart, float rangeEnd, float currentTime, bool includeStart)
        {
            // Fires events with t in (rangeStart, rangeEnd] (or [0,rangeEnd] when includeStart).
            struct Candidate { std::size_t Index; float Time; };
            std::vector<Candidate> candidates;
            for (std::size_t i = 0; i < m_Events.size(); ++i)
            {
                auto& e = m_Events[i];
                if (!e.Event.Enabled || e.Fired) continue;
                const float t = e.Event.TimeSeconds;
                const bool hit = includeStart ? (t >= rangeStart && t <= rangeEnd) : (t > rangeStart && t <= rangeEnd);
                if (hit) candidates.push_back({i, t});
            }
            std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
                if (a.Time != b.Time) return a.Time < b.Time;
                return a.Index < b.Index;
            });
            for (const auto& c : candidates)
            {
                auto& e = m_Events[c.Index];
                if (e.Fired || !e.Event.Enabled) continue;
                e.Fired = true;
                EmitEvent(e, currentTime);
            }
        }

        void DetectEvents(float prev, float next, float duration)
        {
            if (!m_HasPrevTime)
            {
                // No baseline (should not happen after Play/Seek which set baseline).
                return;
            }
            if (!std::isfinite(prev) || !std::isfinite(next)) return;

            if (IsLoopingActive() && duration > 0.0f && next < prev)
            {
                // Wrapped around.
                DetectRange(prev, duration, next, false);
                // Reset fired flags for the new loop cycle? Events should fire once per valid crossing.
                // A new loop means crossings in [0,next] are valid again.
                for (auto& e : m_Events) e.Fired = false;
                DetectRange(0.0f, next, next, true);
                return;
            }

            DetectRange(prev, next, next, false);
        }

        AnimationPlayer* m_Player = nullptr;
        AnimationStateMachine* m_StateMachine = nullptr;
        MobilityController* m_Mobility = nullptr;

        std::vector<EventRecord> m_Events;
        EventCallback m_Callback = nullptr;

        float m_PrevTime = 0.0f;
        bool m_HasPrevTime = false;
    };
}
