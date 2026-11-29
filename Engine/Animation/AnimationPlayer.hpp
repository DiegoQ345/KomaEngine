#pragma once

#include "Assets/Animation.hpp"

#include <cmath>
#include <cstddef>

class AnimationPlayer
{
public:
    bool SetClip(const KomaEngine::AnimationClip* clip)
    {
        m_Clip = clip;
        m_State = State::Stopped;
        m_TimeSeconds = 0.0;
        m_Loop = false;
        m_Speed = 1.0f;
        return HasPlayableClip();
    }

    void Play()
    {
        if (!HasPlayableClip())
            return;
        if (m_State == State::Playing)
            return;
        if (m_State == State::Paused)
        {
            m_State = State::Playing;
            return;
        }
        m_TimeSeconds = 0.0;
        m_State = State::Playing;
    }

    void Pause()
    {
        if (m_State == State::Playing)
            m_State = State::Paused;
    }

    void Stop()
    {
        m_TimeSeconds = 0.0;
        m_State = State::Stopped;
    }

    void Update(float deltaTime)
    {
        if (!std::isfinite(deltaTime) || deltaTime <= 0.0f)
            return;
        if (m_State != State::Playing || !HasPlayableClip())
            return;

        const double duration = GetDuration();
        if (duration <= 0.0)
        {
            m_TimeSeconds = 0.0;
            m_State = State::Finished;
            return;
        }

        const double advanced = static_cast<double>(deltaTime) * static_cast<double>(m_Speed);
        if (!std::isfinite(advanced))
            return;

        double next = m_TimeSeconds + advanced;
        if (!std::isfinite(next))
            next = duration;

        if (m_Loop)
        {
            if (next >= duration)
            {
                const double wrapped = std::fmod(next, duration);
                m_TimeSeconds = std::isfinite(wrapped) && wrapped >= 0.0 ? wrapped : 0.0;
            }
            else
            {
                m_TimeSeconds = next;
            }
            return;
        }

        if (next >= duration)
        {
            m_TimeSeconds = duration;
            m_State = State::Finished;
            return;
        }

        m_TimeSeconds = next;
    }

    void SetLoop(bool enabled)
    {
        m_Loop = enabled;
        if (m_Loop && m_State == State::Finished)
        {
            m_State = State::Playing;
            if (m_TimeSeconds >= GetDuration())
                m_TimeSeconds = 0.0;
        }
    }

    bool IsLooping() const { return m_Loop; }

    bool SetSpeed(float speed)
    {
        if (!std::isfinite(speed) || speed < 0.0f)
            return false;
        m_Speed = speed;
        return true;
    }

    float GetSpeed() const { return m_Speed; }

    bool SetTime(float seconds)
    {
        if (!std::isfinite(seconds) || !HasPlayableClip())
            return false;

        const double duration = GetDuration();
        double clamped = static_cast<double>(seconds);
        if (clamped < 0.0)
            clamped = 0.0;
        if (clamped > duration)
            clamped = duration;

        m_TimeSeconds = clamped;
        if (!m_Loop && clamped >= duration)
        {
            if (m_State != State::Paused)
                m_State = State::Finished;
        }
        else if (m_State == State::Finished || m_State == State::Stopped)
        {
            m_State = State::Stopped;
        }
        return true;
    }

    float GetTime() const { return static_cast<float>(m_TimeSeconds); }

    float GetDuration() const
    {
        if (!HasPlayableClip())
            return 0.0f;
        return static_cast<float>(m_Clip->Duration / m_Clip->TicksPerSecond);
    }

    bool IsPlaying() const { return m_State == State::Playing; }
    bool IsPaused() const { return m_State == State::Paused; }
    bool IsFinished() const { return m_State == State::Finished; }

    bool HasClip() const { return m_Clip != nullptr; }

    const KomaEngine::AnimationClip* GetClip() const { return m_Clip; }

private:
    enum class State
    {
        Stopped,
        Playing,
        Paused,
        Finished
    };

    bool HasPlayableClip() const
    {
        if (m_Clip == nullptr)
            return false;
        if (!std::isfinite(m_Clip->TicksPerSecond) || m_Clip->TicksPerSecond <= 0.0)
            return false;
        if (!std::isfinite(m_Clip->Duration) || m_Clip->Duration <= 0.0)
            return false;
        const double seconds = m_Clip->Duration / m_Clip->TicksPerSecond;
        return std::isfinite(seconds) && seconds > 0.0;
    }

    const KomaEngine::AnimationClip* m_Clip = nullptr;
    State m_State = State::Stopped;
    double m_TimeSeconds = 0.0;
    float m_Speed = 1.0f;
    bool m_Loop = false;
};
