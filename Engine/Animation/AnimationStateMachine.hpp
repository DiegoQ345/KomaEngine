#pragma once

#include "AnimationBlender.hpp"
#include "AnimationEvaluator.hpp"
#include "AnimationPlayer.hpp"
#include "Core/Logger.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

enum class AnimationState
{
    Idle,
    Walk,
    Run
};

class AnimationStateMachine
{
public:
    bool SetClip(AnimationState state, const KomaEngine::AnimationClip* clip)
    {
        if (!IsValidState(state) || clip == nullptr)
            return false;
        m_Clips[StateIndex(state)] = clip;
        return true;
    }

    const KomaEngine::AnimationClip* GetClip(AnimationState state) const
    {
        return IsValidState(state) ? m_Clips[StateIndex(state)] : nullptr;
    }

    bool HasClip(AnimationState state) const
    {
        return GetClip(state) != nullptr;
    }

    AnimationState GetCurrentState() const { return m_CurrentState; }

    bool SetState(AnimationState state)
    {
        if (!IsValidState(state))
            return false;
        CancelTransition();
        if (state == m_CurrentState)
        {
            // Same state: if stopped/finished (not playing, not paused), (re)start it.
            if (!m_Player.IsPlaying() && !m_Player.IsPaused() && !m_TransitionActive)
            {
                const KomaEngine::AnimationClip* clip = GetClip(state);
                if (!IsPlayableClip(clip, state))
                    return false;
                m_Player.SetClip(clip);
                m_Player.SetLoop(true);
                m_Player.Play();
            }
            return true;
        }

        const KomaEngine::AnimationClip* clip = GetClip(state);
        if (!IsPlayableClip(clip, state))
            return false;

        const bool loop = m_Player.IsLooping();
        const float speed = m_Player.GetSpeed();
        if (!ConfigurePlayer(m_Player, clip, loop, speed))
            return false;

        m_CurrentState = state;
        RefreshPose();
        return true;
    }

    bool BeginTransition(AnimationState state, float duration)
    {
        if (!IsValidState(state) || !std::isfinite(duration) || duration < 0.0f)
            return false;
        if (state == m_CurrentState)
        {
            CancelTransition();
            return true;
        }

        const KomaEngine::AnimationClip* clip = GetClip(state);
        if (!IsPlayableClip(clip, state))
            return false;
        if (duration == 0.0f)
            return SetState(state);

        CancelTransition();
        const bool loop = m_Player.IsLooping();
        const float speed = m_Player.GetSpeed();
        const KomaEngine::AnimationClip* sourceClip = GetClip(m_CurrentState);
        if (sourceClip != nullptr && !m_Player.HasClip())
            ConfigurePlayer(m_Player, sourceClip, loop, speed);
        m_TransitionPlayer.emplace();
        if (!ConfigurePlayer(*m_TransitionPlayer, clip, loop, speed))
        {
            m_TransitionPlayer.reset();
            return false;
        }

        m_TransitionFrom = m_CurrentState;
        m_TransitionTo = state;
        m_TransitionDuration = duration;
        m_TransitionTime = 0.0f;
        m_TransitionActive = true;
        RefreshBlendedPose();
        return true;
    }

    void Update(float deltaTime)
    {
        if (!std::isfinite(deltaTime) || deltaTime <= 0.0f)
            return;

        const bool advanceTransition = m_Player.IsPlaying() && m_Player.GetSpeed() > 0.0f;
        m_Player.Update(deltaTime);
        if (!m_TransitionActive || !m_TransitionPlayer.has_value())
        {
            RefreshPose();
            return;
        }

        m_TransitionPlayer->Update(deltaTime);
        if (advanceTransition)
            m_TransitionTime = std::min(m_TransitionTime + deltaTime, m_TransitionDuration);

        RefreshBlendedPose();

        if (m_TransitionTime >= m_TransitionDuration)
            FinishTransition();
    }

    void Pause()
    {
        m_Player.Pause();
        if (m_TransitionPlayer.has_value())
            m_TransitionPlayer->Pause();
    }

    void Resume()
    {
        if (m_Player.IsPaused())
            m_Player.Play();
        if (m_TransitionPlayer.has_value() && m_TransitionPlayer->IsPaused())
            m_TransitionPlayer->Play();
    }

    void Stop()
    {
        m_Player.Stop();
        if (m_TransitionPlayer.has_value())
            m_TransitionPlayer->Stop();
        m_Pose.clear();
    }

    bool SetTime(float seconds)
    {
        return m_Player.SetTime(seconds);
    }

    float GetTime() const { return m_Player.GetTime(); }
    float GetDuration() const { return m_Player.GetDuration(); }
    bool IsPlaying() const { return m_Player.IsPlaying(); }
    bool IsPaused() const { return m_Player.IsPaused(); }

    void SetLoop(bool enabled)
    {
        m_Player.SetLoop(enabled);
        if (m_TransitionPlayer.has_value())
            m_TransitionPlayer->SetLoop(enabled);
    }

    bool SetSpeed(float speed)
    {
        if (!m_Player.SetSpeed(speed))
            return false;
        if (m_TransitionPlayer.has_value())
            m_TransitionPlayer->SetSpeed(speed);
        return true;
    }

    const AnimationPlayer& GetPlayer() const { return m_Player; }

    const AnimationPlayer* GetTransitionPlayer() const
    {
        return m_TransitionPlayer.has_value() ? &*m_TransitionPlayer : nullptr;
    }

    bool IsTransitioning() const { return m_TransitionActive; }

    AnimationState GetTargetState() const
    {
        return m_TransitionActive ? m_TransitionTo : m_CurrentState;
    }

    float GetTransitionWeight() const
    {
        if (!m_TransitionActive || m_TransitionDuration <= 0.0f)
            return 0.0f;
        return std::clamp(m_TransitionTime / m_TransitionDuration, 0.0f, 1.0f);
    }

    const std::vector<EvaluatedAnimationTrack>& GetPose() const { return m_Pose; }

    const std::vector<EvaluatedAnimationTrack>& GetBlendResult() const { return m_Blender.GetResult(); }

private:
    static bool IsValidState(AnimationState state)
    {
        return state == AnimationState::Idle || state == AnimationState::Walk || state == AnimationState::Run;
    }

    static std::size_t StateIndex(AnimationState state)
    {
        return static_cast<std::size_t>(state);
    }

    static std::string StateName(AnimationState state)
    {
        switch (state)
        {
            case AnimationState::Idle: return "Idle";
            case AnimationState::Walk: return "Walk";
            case AnimationState::Run: return "Run";
        }
        return "(invalid)";
    }

    bool IsPlayableClip(const KomaEngine::AnimationClip* clip, AnimationState state) const
    {
        if (clip == nullptr)
        {
            Logger::Warning("AnimationStateMachine: no clip configured for state " + StateName(state));
            return false;
        }
        AnimationPlayer validation;
        if (!validation.SetClip(clip))
        {
            Logger::Warning("AnimationStateMachine: invalid clip for state " + StateName(state));
            return false;
        }
        return true;
    }

    static bool ConfigurePlayer(
        AnimationPlayer& player,
        const KomaEngine::AnimationClip* clip,
        bool loop,
        float speed
    )
    {
        player.SetClip(clip);
        player.SetLoop(loop);
        player.SetSpeed(speed);
        player.Play();
        return true;
    }

    void CancelTransition()
    {
        m_TransitionActive = false;
        m_TransitionPlayer.reset();
        m_TransitionTime = 0.0f;
        m_TransitionDuration = 0.0f;
        m_TransitionFrom = m_CurrentState;
        m_TransitionTo = m_CurrentState;
    }

    void RefreshPose()
    {
        if (m_Player.HasClip())
            m_Pose = m_Evaluator.Evaluate(m_Player);
        else
            m_Pose.clear();
    }

    void RefreshBlendedPose()
    {
        if (!m_TransitionPlayer.has_value())
        {
            RefreshPose();
            return;
        }
        const std::vector<EvaluatedAnimationTrack> from = m_Evaluator.Evaluate(m_Player);
        const std::vector<EvaluatedAnimationTrack> to = m_Evaluator.Evaluate(*m_TransitionPlayer);
        m_Blender.SetWeight(GetTransitionWeight());
        m_Blender.Blend(from, to);
        m_Pose = m_Blender.GetResult();
    }

    void FinishTransition()
    {
        const KomaEngine::AnimationClip* target = GetClip(m_TransitionTo);
        const float targetTime = m_TransitionPlayer.has_value() ? m_TransitionPlayer->GetTime() : 0.0f;
        const bool loop = m_Player.IsLooping();
        const float speed = m_Player.GetSpeed();
        ConfigurePlayer(m_Player, target, loop, speed);
        if (targetTime > 0.0f)
            m_Player.SetTime(targetTime);
        m_CurrentState = m_TransitionTo;
        CancelTransition();
        RefreshPose();
    }

    std::array<const KomaEngine::AnimationClip*, 3> m_Clips{};
    AnimationState m_CurrentState = AnimationState::Idle;
    AnimationPlayer m_Player;
    AnimationEvaluator m_Evaluator;
    AnimationBlender m_Blender;
    std::vector<EvaluatedAnimationTrack> m_Pose;
    std::optional<AnimationPlayer> m_TransitionPlayer;
    AnimationState m_TransitionFrom = AnimationState::Idle;
    AnimationState m_TransitionTo = AnimationState::Idle;
    float m_TransitionDuration = 0.0f;
    float m_TransitionTime = 0.0f;
    bool m_TransitionActive = false;
};
