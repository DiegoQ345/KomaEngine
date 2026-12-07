#pragma once

#include "Animation/MotionClip.hpp"
#include "Core/Transform.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-155: Root motion control for MotionClip playback.
    // - Separates root translation/rotation from pose.
    // - InPlace: removes accumulated root displacement from pose; entity stays.
    // - ApplyToEntity: applies incremental root displacement to entity Transform.
    // - Supports vertical lock, ground-height adjustment, irregular timestamps, looping.
    //
    // Space assumption (explicit): MotionClip root position/rotation are treated as the clip's
    // root motion in clip/local motion space. Entity Transform is world/local entity transform as
    // represented by Core::Transform (translation + rotation quat + scale, model = T*R*S).
    // Incremental entity application composes in entity-local motion space:
    //   entityPos += entityRot * deltaPosLocal
    //   entityRot  = entityRot * deltaRotLocal
    // This is deterministic and avoids absolute-root summation.

    enum class RootMotionMode : std::uint8_t
    {
        InPlace = 0,
        ApplyToEntity = 1
    };

    struct RootMotionConfig
    {
        RootMotionMode Mode = RootMotionMode::InPlace;
        bool LockVertical = false;      // if true, ignore root Y translation delta
        bool ApplyGroundHeight = false; // if true, enforce entity Y = GroundHeight after apply
        float GroundHeight = 0.0f;

        // Which components to extract/apply
        bool ExtractTranslation = true;
        bool ExtractRotation = true;
    };

    struct RootMotionSample
    {
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f,0.0f,0.0f,0.0f};
        bool HasPosition = false;
        bool HasRotation = false;
        double TimestampSeconds = 0.0;
        bool Valid = false;
    };

    struct RootMotionEvaluation
    {
        // Pose root to use after root-motion extraction (for in-place / neutralized pose)
        std::optional<MotionRootSample> PoseRoot;
        // Entity delta to apply this step (ApplyToEntity mode)
        glm::vec3 EntityPositionDelta{0.0f};
        glm::quat EntityRotationDelta{1.0f,0.0f,0.0f,0.0f};
        bool HasEntityPositionDelta = false;
        bool HasEntityRotationDelta = false;
        // Diagnostics
        bool UsedRootMotion = false;
        bool LoopWrapped = false;
        std::string Note;
    };

    inline bool RM_IsFinite(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
    inline bool RM_IsFinite(const glm::quat& q) { return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z); }
    inline bool RM_IsNorm(const glm::quat& q) { if(!RM_IsFinite(q)) return false; float l=glm::length(q); return std::isfinite(l)&&l>1e-6f; }
    inline glm::quat RM_N(const glm::quat& q) { return glm::normalize(q); }

    // Sample root from a frame (no interpolation, direct).
    inline RootMotionSample SampleRootFromFrame(const MotionFrame& frame)
    {
        RootMotionSample s;
        s.TimestampSeconds = frame.TimestampSeconds;
        if (frame.Root.has_value()) {
            if (frame.Root->Position.has_value() && RM_IsFinite(*frame.Root->Position)) {
                s.Position = *frame.Root->Position; s.HasPosition = true;
            }
            if (frame.Root->Rotation.has_value() && RM_IsNorm(*frame.Root->Rotation)) {
                s.Rotation = RM_N(*frame.Root->Rotation); s.HasRotation = true;
            }
        }
        s.Valid = true;
        return s;
    }

    // Find frame indices around time. Returns (i0,i1,alpha). Assumes frames sorted by timestamp.
    inline bool FindMotionClipFrameSpan(const MotionClip& clip, double timeSeconds, std::size_t& i0, std::size_t& i1, float& alpha)
    {
        if (clip.Frames.empty()) return false;
        if (clip.Frames.size() == 1) { i0=0; i1=0; alpha=0.0f; return true; }
        // clamp
        if (timeSeconds <= clip.Frames.front().TimestampSeconds) { i0=0; i1=0; alpha=0.0f; return true; }
        if (timeSeconds >= clip.Frames.back().TimestampSeconds) { i0=clip.Frames.size()-1; i1=i0; alpha=0.0f; return true; }
        // linear scan (clips usually small; deterministic)
        for (std::size_t i=0; i+1 < clip.Frames.size(); ++i) {
            double t0 = clip.Frames[i].TimestampSeconds;
            double t1 = clip.Frames[i+1].TimestampSeconds;
            if (timeSeconds >= t0 && timeSeconds <= t1) {
                i0=i; i1=i+1;
                double dt = t1-t0;
                alpha = (dt > 1e-12) ? static_cast<float>((timeSeconds - t0) / dt) : 0.0f;
                alpha = std::clamp(alpha, 0.0f, 1.0f);
                return true;
            }
        }
        i0=clip.Frames.size()-1; i1=i0; alpha=0.0f; return true;
    }

    inline RootMotionSample SampleRootAtTime(const MotionClip& clip, double timeSeconds)
    {
        RootMotionSample s;
        s.TimestampSeconds = timeSeconds;
        if (clip.Frames.empty()) { s.Valid=false; return s; }
        std::size_t i0=0,i1=0; float a=0.0f;
        if (!FindMotionClipFrameSpan(clip, timeSeconds, i0, i1, a)) { s.Valid=false; return s; }
        const auto s0 = SampleRootFromFrame(clip.Frames[i0]);
        const auto s1 = SampleRootFromFrame(clip.Frames[i1]);
        s.Valid = true;
        if (s0.HasPosition || s1.HasPosition) {
            glm::vec3 p0 = s0.HasPosition ? s0.Position : glm::vec3(0.0f);
            glm::vec3 p1 = s1.HasPosition ? s1.Position : p0;
            // if one missing, hold the existing one
            if (s0.HasPosition && s1.HasPosition) s.Position = p0 + (p1-p0)*a;
            else s.Position = s0.HasPosition ? p0 : p1;
            s.HasPosition = s0.HasPosition || s1.HasPosition;
        }
        if (s0.HasRotation || s1.HasRotation) {
            glm::quat r0 = s0.HasRotation ? s0.Rotation : glm::quat(1,0,0,0);
            glm::quat r1 = s1.HasRotation ? s1.Rotation : r0;
            if (s0.HasRotation && s1.HasRotation) s.Rotation = RM_N(glm::slerp(RM_N(r0), RM_N(r1), a));
            else s.Rotation = RM_N(s0.HasRotation ? r0 : r1);
            s.HasRotation = s0.HasRotation || s1.HasRotation;
        }
        return s;
    }

    class RootMotionController
    {
    public:
        void SetConfig(const RootMotionConfig& cfg) { m_Config = cfg; }
        const RootMotionConfig& GetConfig() const { return m_Config; }

        void Reset()
        {
            m_HasPrev = false;
            m_Prev = {};
            m_AccumulatedPosition = glm::vec3(0.0f);
            m_AccumulatedRotation = glm::quat(1,0,0,0);
            m_LastTime = 0.0;
        }

        const glm::vec3& GetAccumulatedPosition() const { return m_AccumulatedPosition; }
        const glm::quat& GetAccumulatedRotation() const { return m_AccumulatedRotation; }

        // Evaluate root motion for a clip at a given playback time.
        // looped: whether playback is looping (affects wrap detection).
        // clipDurationSeconds: duration of clip; if <=0 derived from clip frames.
        RootMotionEvaluation Evaluate(const MotionClip& clip, double timeSeconds, bool looped, double clipDurationSeconds = -1.0)
        {
            RootMotionEvaluation out;
            if (clip.Frames.empty()) { out.Note = "Empty clip"; return out; }

            double duration = clipDurationSeconds;
            if (!(duration > 1e-9)) {
                duration = clip.Frames.back().TimestampSeconds - clip.Frames.front().TimestampSeconds;
                if (!(duration > 1e-9) && clip.Frames.size() > 1) duration = 1e-9;
            }

            // Normalize time for looping
            double sampleTime = timeSeconds;
            bool wrapped = false;
            if (looped && duration > 1e-9) {
                // detect wrap relative to previous
                if (m_HasPrev && timeSeconds + 1e-9 < m_LastTime) {
                    wrapped = true; // caller wrapped time
                }
                // keep sampleTime within [start, start+duration]
                double start = clip.Frames.front().TimestampSeconds;
                double rel = timeSeconds - start;
                rel = std::fmod(rel, duration);
                if (rel < 0) rel += duration;
                sampleTime = start + rel;
            } else {
                // clamp
                double start = clip.Frames.front().TimestampSeconds;
                double end = clip.Frames.back().TimestampSeconds;
                sampleTime = std::clamp(timeSeconds, start, end);
                if (m_HasPrev && looped && timeSeconds < m_LastTime - 1e-9) wrapped = true;
            }

            RootMotionSample cur = SampleRootAtTime(clip, sampleTime);
            out.LoopWrapped = wrapped;

            // Build neutralized pose root (for InPlace we remove root translation/rotation components)
            if (cur.HasPosition || cur.HasRotation) {
                MotionRootSample poseRoot;
                if (cur.HasPosition) poseRoot.Position = cur.Position;
                if (cur.HasRotation) poseRoot.Rotation = cur.Rotation;
                if (m_Config.Mode == RootMotionMode::InPlace) {
                    // remove extracted components: keep non-extracted, zero extracted
                    if (m_Config.ExtractTranslation) poseRoot.Position = glm::vec3(0.0f);
                    if (m_Config.ExtractRotation) poseRoot.Rotation = glm::quat(1,0,0,0);
                } else {
                    // ApplyToEntity: remove extracted components from pose (so not double applied)
                    if (m_Config.ExtractTranslation) poseRoot.Position = glm::vec3(0.0f);
                    if (m_Config.ExtractRotation) poseRoot.Rotation = glm::quat(1,0,0,0);
                }
                out.PoseRoot = poseRoot;
            }

            if (!m_HasPrev) {
                // First sample: establish reference, no delta
                m_Prev = cur;
                m_HasPrev = true;
                m_LastTime = timeSeconds;
                out.Note = "Initialized";
                out.UsedRootMotion = cur.HasPosition || cur.HasRotation;
                return out;
            }

            // Compute delta
            glm::vec3 dpos(0.0f);
            glm::quat drot(1,0,0,0);
            bool hasDpos = false;
            bool hasDrot = false;

            if (m_Config.ExtractTranslation && cur.HasPosition && m_Prev.HasPosition) {
                dpos = cur.Position - m_Prev.Position;
                // If wrapped in loop, add the delta from prev->clipEnd and clipStart->cur
                if (wrapped) {
                    // compute wrap delta: (end - prev) + (cur - start)
                    double startT = clip.Frames.front().TimestampSeconds;
                    double endT = clip.Frames.back().TimestampSeconds;
                    RootMotionSample sStart = SampleRootAtTime(clip, startT);
                    RootMotionSample sEnd = SampleRootAtTime(clip, endT);
                    if (sStart.HasPosition && sEnd.HasPosition) {
                        dpos = (sEnd.Position - m_Prev.Position) + (cur.Position - sStart.Position);
                        out.Note = "Loop wrap";
                    }
                }
                if (m_Config.LockVertical) dpos.y = 0.0f;
                hasDpos = RM_IsFinite(dpos);
                if (!hasDpos) { dpos = glm::vec3(0.0f); }
            }

            if (m_Config.ExtractRotation && cur.HasRotation && m_Prev.HasRotation) {
                glm::quat prevR = RM_N(m_Prev.Rotation);
                glm::quat curR = RM_N(cur.Rotation);
                if (wrapped) {
                    double startT = clip.Frames.front().TimestampSeconds;
                    double endT = clip.Frames.back().TimestampSeconds;
                    RootMotionSample sStart = SampleRootAtTime(clip, startT);
                    RootMotionSample sEnd = SampleRootAtTime(clip, endT);
                    if (sStart.HasRotation && sEnd.HasRotation) {
                        glm::quat d1 = RM_N(glm::inverse(prevR) * RM_N(sEnd.Rotation)); // prev->end
                        glm::quat d2 = RM_N(glm::inverse(RM_N(sStart.Rotation)) * curR); // start->cur
                        drot = RM_N(d2 * d1); // apply d1 then d2
                        hasDrot = true;
                    } else {
                        drot = RM_N(glm::inverse(prevR) * curR);
                        hasDrot = true;
                    }
                } else {
                    drot = RM_N(glm::inverse(prevR) * curR);
                    hasDrot = RM_IsNorm(drot);
                }
                if (!hasDrot) drot = glm::quat(1,0,0,0);
            }

            out.EntityPositionDelta = dpos;
            out.EntityRotationDelta = RM_N(drot);
            out.HasEntityPositionDelta = hasDpos;
            out.HasEntityRotationDelta = hasDrot;
            out.UsedRootMotion = hasDpos || hasDrot;

            if (m_Config.Mode == RootMotionMode::ApplyToEntity) {
                m_AccumulatedPosition += dpos;
                m_AccumulatedRotation = RM_N(m_AccumulatedRotation * out.EntityRotationDelta);
            }

            m_Prev = cur;
            m_HasPrev = true;
            m_LastTime = timeSeconds;
            return out;
        }

        // Convenience: apply evaluation result to an entity Transform.
        static void ApplyToTransform(const RootMotionEvaluation& eval, const RootMotionConfig& cfg, Transform& transform)
        {
            if (cfg.Mode != RootMotionMode::ApplyToEntity) return;
            if (eval.HasEntityPositionDelta) {
                glm::vec3 delta = eval.EntityPositionDelta;
                // delta is in clip/root local space; apply in entity orientation space
                glm::vec3 worldDelta = transform.GetRotation() * delta;
                transform.SetPosition(transform.GetPosition() + worldDelta);
            }
            if (eval.HasEntityRotationDelta) {
                transform.SetRotation(RM_N(transform.GetRotation() * eval.EntityRotationDelta));
            }
            if (cfg.ApplyGroundHeight) {
                glm::vec3 p = transform.GetPosition();
                p.y = cfg.GroundHeight;
                transform.SetPosition(p);
            } else if (cfg.LockVertical) {
                // lock vertical: keep Y unchanged by root delta - but we already zeroed Y in delta.
                // ensure no drift from ground adjustment; nothing extra needed.
            }
        }

    private:
        RootMotionConfig m_Config;
        bool m_HasPrev = false;
        RootMotionSample m_Prev;
        double m_LastTime = 0.0;
        glm::vec3 m_AccumulatedPosition{0.0f};
        glm::quat m_AccumulatedRotation{1,0,0,0};
    };
}
