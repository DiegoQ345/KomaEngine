#pragma once

#include "Animation/MotionClip.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-154: Proportion/segment-length adjustment for motion retargeting (non-destructive).
    //
    // Scope:
    // - Adjusts leg segment lengths (thigh/shin) and root/hip vertical translation.
    // - Preserves foot ground contact during support phases for walk-like clips.
    // - Per-segment editable multipliers. No IK/full-body, no physics.
    //
    // Model:
    //   L_source = |p_child - p_parent|
    //   L_target = |p_child_ref - p_parent_ref| (provided by caller)
    //   r = L_target / L_source
    //   L_effective = L_source * r * m   (m = manual multiplier, default 1)
    //
    // Application (per frame, per leg chain Hip->Knee->Ankle):
    //   - Compute source segment directions from observed positions.
    //   - Rebuild knee/ankle from hip using effective lengths along observed directions.
    //   - Compute vertical hip/root correction so support ankle stays on ground plane.
    //   - Support detection: ankle near ground height AND low vertical speed (configurable thresholds).
    //   - Swing: hip correction from support/overall is applied, but swing foot is NOT clamped to ground
    //     (preserves natural swing trajectory).
    //
    // Non-destructive: returns adjusted copy; original clip unchanged.
    // Does not apply NormalizeMotionBodyScale; does not set BodyScaleApplied.

    enum class LegSide : std::uint8_t { Left = 0, Right = 1 };

    enum class FootContactPhase : std::uint8_t
    {
        Unknown = 0,
        Support,
        Swing
    };

    struct SegmentProportionConfig
    {
        // Manual multipliers (editable). Default 1.0 = keep target proportion.
        float LeftThighMultiplier = 1.0f;
        float LeftShinMultiplier = 1.0f;
        float RightThighMultiplier = 1.0f;
        float RightShinMultiplier = 1.0f;

        // Optional target lengths (meters/clip units, same unit as positions). If not set, ratio defaults to 1.0.
        std::optional<float> SourceLeftThighLength;
        std::optional<float> SourceLeftShinLength;
        std::optional<float> SourceRightThighLength;
        std::optional<float> SourceRightShinLength;
        std::optional<float> TargetLeftThighLength;
        std::optional<float> TargetLeftShinLength;
        std::optional<float> TargetRightThighLength;
        std::optional<float> TargetRightShinLength;

        // Contact detection
        float GroundHeight = 0.0f;
        bool AutoDetectGroundHeight = true;
        float SupportHeightEpsilon = 0.02f; // meters/units: ankle considered on ground if |y-ground| <= eps
        float SupportVerticalSpeedEpsilon = 0.2f; // units/sec

        // Safety
        float MinSegmentLength = 1e-4f;
        float MinRatio = 0.1f;
        float MaxRatio = 10.0f;
    };

    struct SegmentProportionDiagnostic
    {
        std::string Message;
        std::string Context;
    };

    struct SegmentEffectiveScale
    {
        float SourceLength = 0.0f;
        float TargetLength = 0.0f;
        float AutoRatio = 1.0f;
        float ManualMultiplier = 1.0f;
        float EffectiveRatio = 1.0f;
        bool Valid = false;
    };

    struct MotionProportionAdjustmentReport
    {
        SegmentEffectiveScale LeftThigh;
        SegmentEffectiveScale LeftShin;
        SegmentEffectiveScale RightThigh;
        SegmentEffectiveScale RightShin;
        float DetectedGroundHeight = 0.0f;
        std::vector<SegmentProportionDiagnostic> Diagnostics;
        std::vector<FootContactPhase> LeftPhasePerFrame;
        std::vector<FootContactPhase> RightPhasePerFrame;
        bool Ok = false;
    };

    struct MotionProportionAdjustmentResult
    {
        MotionClip Clip;
        MotionProportionAdjustmentReport Report;
    };

    inline bool MPA_IsFinite(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
    inline bool MPA_IsFinite(float v) { return std::isfinite(v); }

    inline std::optional<glm::vec3> MPA_GetJointPos(const MotionFrame& f, const Rig::SemanticRole& role, Rig::Laterality lat)
    {
        for (const auto& j : f.Joints)
        {
            if (j.Joint.Role == role && j.Joint.Lat == lat && j.Position.has_value())
                return j.Position;
        }
        return std::nullopt;
    }

    inline void MPA_SetJointPos(MotionFrame& f, const Rig::SemanticRole& role, Rig::Laterality lat, const glm::vec3& p)
    {
        for (auto& j : f.Joints)
        {
            if (j.Joint.Role == role && j.Joint.Lat == lat)
            {
                j.Position = p;
                return;
            }
        }
        MotionJointSample s;
        s.Joint = Rig::SemanticRoleKey(role, lat, std::nullopt);
        s.Position = p;
        f.Joints.push_back(std::move(s));
    }

    inline float MPA_SegmentLen(const glm::vec3& a, const glm::vec3& b) { return glm::length(b-a); }

    inline float MPA_ResolveEffectiveRatio(std::optional<float> srcLen, std::optional<float> tgtLen,
                                           float manualMul, const SegmentProportionConfig& cfg,
                                           SegmentEffectiveScale& out, const char* name,
                                           std::vector<SegmentProportionDiagnostic>& diags)
    {
        out.ManualMultiplier = manualMul;
        out.EffectiveRatio = 1.0f;
        out.AutoRatio = 1.0f;
        out.Valid = false;
        if (!MPA_IsFinite(manualMul) || manualMul <= 0.0f) {
            diags.push_back({"Invalid manual multiplier (must be finite and > 0)", name});
            return 1.0f;
        }
        if (!srcLen.has_value() || !tgtLen.has_value()) {
            // No measured/provided lengths: use manual multiplier only (identity auto ratio).
            out.AutoRatio = 1.0f;
            out.EffectiveRatio = manualMul;
            out.Valid = true;
            if (manualMul != 1.0f)
                diags.push_back({"No source/target length pair; using manual multiplier only", name});
            return out.EffectiveRatio;
        }
        out.SourceLength = *srcLen;
        out.TargetLength = *tgtLen;
        if (!MPA_IsFinite(out.SourceLength) || !MPA_IsFinite(out.TargetLength) || out.SourceLength <= cfg.MinSegmentLength || out.TargetLength <= cfg.MinSegmentLength) {
            diags.push_back({"Invalid/degenerate source or target segment length", name});
            return 1.0f;
        }
        float r = out.TargetLength / out.SourceLength;
        if (!MPA_IsFinite(r) || r < cfg.MinRatio || r > cfg.MaxRatio) {
            diags.push_back({"Segment ratio out of allowed bounds", name});
            return 1.0f;
        }
        out.AutoRatio = r;
        out.EffectiveRatio = r * manualMul;
        if (!MPA_IsFinite(out.EffectiveRatio) || out.EffectiveRatio <= 0.0f) {
            diags.push_back({"Invalid effective ratio", name});
            out.EffectiveRatio = 1.0f;
            return 1.0f;
        }
        out.Valid = true;
        return out.EffectiveRatio;
    }

    inline std::optional<float> MPA_Median(std::vector<float> v)
    {
        if (v.empty()) return std::nullopt;
        std::sort(v.begin(), v.end());
        return v[v.size()/2];
    }

    inline std::optional<float> MPA_MeasureAverageSegmentLength(const MotionClip& clip,
        const Rig::SemanticRole& a, Rig::Laterality latA,
        const Rig::SemanticRole& b, Rig::Laterality latB)
    {
        std::vector<float> samples;
        for (const auto& f : clip.Frames) {
            auto pa = MPA_GetJointPos(f, a, latA);
            auto pb = MPA_GetJointPos(f, b, latB);
            if (!pa || !pb) continue;
            if (!MPA_IsFinite(*pa) || !MPA_IsFinite(*pb)) continue;
            float l = MPA_SegmentLen(*pa, *pb);
            if (std::isfinite(l) && l > 1e-5f) samples.push_back(l);
        }
        return MPA_Median(std::move(samples));
    }

    inline FootContactPhase MPA_DetectPhase(const MotionClip& clip, size_t frameIndex, Rig::Laterality lat,
                                            float groundHeight, float heightEps, float speedEps)
    {
        auto p = MPA_GetJointPos(clip.Frames[frameIndex], Rig::SemanticRoles::Ankle, lat);
        if (!p.has_value() || !MPA_IsFinite(*p)) return FootContactPhase::Unknown;
        const float h = p->y - groundHeight;
        bool nearGround = std::abs(h) <= heightEps;
        // vertical speed
        float vy = 0.0f;
        bool hasVy = false;
        if (frameIndex + 1 < clip.Frames.size()) {
            auto p2 = MPA_GetJointPos(clip.Frames[frameIndex+1], Rig::SemanticRoles::Ankle, lat);
            if (p2 && MPA_IsFinite(*p2)) {
                double dt = clip.Frames[frameIndex+1].TimestampSeconds - clip.Frames[frameIndex].TimestampSeconds;
                if (dt > 1e-9) { vy = static_cast<float>((p2->y - p->y) / dt); hasVy = true; }
            }
        } else if (frameIndex > 0) {
            auto p0 = MPA_GetJointPos(clip.Frames[frameIndex-1], Rig::SemanticRoles::Ankle, lat);
            if (p0 && MPA_IsFinite(*p0)) {
                double dt = clip.Frames[frameIndex].TimestampSeconds - clip.Frames[frameIndex-1].TimestampSeconds;
                if (dt > 1e-9) { vy = static_cast<float>((p->y - p0->y) / dt); hasVy = true; }
            }
        }
        bool slow = (!hasVy) ? true : (std::abs(vy) <= speedEps);
        if (nearGround && slow) return FootContactPhase::Support;
        return FootContactPhase::Swing;
    }

    inline MotionProportionAdjustmentResult AdjustMotionClipProportions(const MotionClip& input, const SegmentProportionConfig& cfg)
    {
        MotionProportionAdjustmentResult out;
        out.Clip = input; // non-destructive copy
        auto& report = out.Report;

        if (input.Frames.empty()) {
            report.Diagnostics.push_back({"Empty clip", "frames"});
            report.Ok = false;
            return out;
        }

        // Resolve source lengths (from clip) if not provided.
        auto srcLThighL = cfg.SourceLeftThighLength.has_value() ? cfg.SourceLeftThighLength : MPA_MeasureAverageSegmentLength(input, Rig::SemanticRoles::Hip, Rig::Laterality::Left, Rig::SemanticRoles::Knee, Rig::Laterality::Left);
        auto srcLShinL  = cfg.SourceLeftShinLength.has_value()  ? cfg.SourceLeftShinLength  : MPA_MeasureAverageSegmentLength(input, Rig::SemanticRoles::Knee, Rig::Laterality::Left, Rig::SemanticRoles::Ankle, Rig::Laterality::Left);
        auto srcRThighL = cfg.SourceRightThighLength.has_value()? cfg.SourceRightThighLength: MPA_MeasureAverageSegmentLength(input, Rig::SemanticRoles::Hip, Rig::Laterality::Right, Rig::SemanticRoles::Knee, Rig::Laterality::Right);
        auto srcRShinL  = cfg.SourceRightShinLength.has_value() ? cfg.SourceRightShinLength : MPA_MeasureAverageSegmentLength(input, Rig::SemanticRoles::Knee, Rig::Laterality::Right, Rig::SemanticRoles::Ankle, Rig::Laterality::Right);

        const float rLThigh = MPA_ResolveEffectiveRatio(srcLThighL, cfg.TargetLeftThighLength, cfg.LeftThighMultiplier, cfg, report.LeftThigh, "LeftThigh", report.Diagnostics);
        const float rLShin  = MPA_ResolveEffectiveRatio(srcLShinL,  cfg.TargetLeftShinLength,  cfg.LeftShinMultiplier,  cfg, report.LeftShin,  "LeftShin",  report.Diagnostics);
        const float rRThigh = MPA_ResolveEffectiveRatio(srcRThighL, cfg.TargetRightThighLength, cfg.RightThighMultiplier, cfg, report.RightThigh, "RightThigh", report.Diagnostics);
        const float rRShin  = MPA_ResolveEffectiveRatio(srcRShinL,  cfg.TargetRightShinLength,  cfg.RightShinMultiplier,  cfg, report.RightShin,  "RightShin",  report.Diagnostics);

        // Ground height
        float ground = cfg.GroundHeight;
        if (cfg.AutoDetectGroundHeight) {
            std::vector<float> ankleYs;
            for (const auto& f : input.Frames) {
                for (auto lat : {Rig::Laterality::Left, Rig::Laterality::Right}) {
                    auto a = MPA_GetJointPos(f, Rig::SemanticRoles::Ankle, lat);
                    if (a && MPA_IsFinite(*a)) ankleYs.push_back(a->y);
                }
            }
            if (!ankleYs.empty()) {
                std::sort(ankleYs.begin(), ankleYs.end());
                // Use a low percentile (10%) as ground reference to be robust.
                size_t idx = std::min(ankleYs.size()-1, ankleYs.size()/10);
                ground = ankleYs[idx];
            } else {
                report.Diagnostics.push_back({"No ankle positions to detect ground; using configured GroundHeight", "ground"});
            }
        }
        report.DetectedGroundHeight = ground;

        // Phase detection on original clip
        report.LeftPhasePerFrame.resize(input.Frames.size(), FootContactPhase::Unknown);
        report.RightPhasePerFrame.resize(input.Frames.size(), FootContactPhase::Unknown);
        for (size_t i=0;i<input.Frames.size();++i) {
            report.LeftPhasePerFrame[i] = MPA_DetectPhase(input, i, Rig::Laterality::Left, ground, cfg.SupportHeightEpsilon, cfg.SupportVerticalSpeedEpsilon);
            report.RightPhasePerFrame[i] = MPA_DetectPhase(input, i, Rig::Laterality::Right, ground, cfg.SupportHeightEpsilon, cfg.SupportVerticalSpeedEpsilon);
        }

        // Per-frame adjustment
        for (size_t i=0;i<input.Frames.size();++i) {
            const auto& src = input.Frames[i];
            auto& dst = out.Clip.Frames[i];

            struct LegAdjust { bool ok=false; float deltaY=0.0f; bool support=false; };
            auto processLeg = [&](Rig::Laterality lat, float rThigh, float rShin, FootContactPhase phase) -> LegAdjust {
                LegAdjust la;
                auto hip = MPA_GetJointPos(src, Rig::SemanticRoles::Hip, lat);
                auto knee = MPA_GetJointPos(src, Rig::SemanticRoles::Knee, lat);
                auto ankle = MPA_GetJointPos(src, Rig::SemanticRoles::Ankle, lat);
                if (!hip || !knee || !ankle) return la;
                if (!MPA_IsFinite(*hip) || !MPA_IsFinite(*knee) || !MPA_IsFinite(*ankle)) return la;
                glm::vec3 vThigh = *knee - *hip;
                glm::vec3 vShin = *ankle - *knee;
                float lThigh = glm::length(vThigh);
                float lShin = glm::length(vShin);
                if (!(lThigh > cfg.MinSegmentLength) || !(lShin > cfg.MinSegmentLength)) return la;
                glm::vec3 dThigh = vThigh / lThigh;
                glm::vec3 dShin = vShin / lShin;

                glm::vec3 hipNew = *hip; // horizontal preserved; vertical adjusted later by global delta
                glm::vec3 kneeNew = hipNew + dThigh * (lThigh * rThigh);
                glm::vec3 ankleNew = kneeNew + dShin * (lShin * rShin);

                // We will apply vertical delta globally; store the rebuilt positions relative to hip
                // but we need to know how much deltaY is required for support.
                la.ok = true;
                la.support = (phase == FootContactPhase::Support);
                // If support: ankleNew.y + deltaY must equal ground (preserve contact)
                // => deltaY = ground - ankleNew.y
                if (la.support) {
                    la.deltaY = ground - ankleNew.y;
                } else {
                    la.deltaY = 0.0f;
                }

                // store temporarily in dst? We'll do two-pass: first compute delta, second apply.
                // Temporarily stash rebuilt (without delta) by writing to dst joints.
                MPA_SetJointPos(dst, Rig::SemanticRoles::Hip, lat, hipNew);
                MPA_SetJointPos(dst, Rig::SemanticRoles::Knee, lat, kneeNew);
                MPA_SetJointPos(dst, Rig::SemanticRoles::Ankle, lat, ankleNew);
                return la;
            };

            LegAdjust left = processLeg(Rig::Laterality::Left, rLThigh, rLShin, report.LeftPhasePerFrame[i]);
            LegAdjust right = processLeg(Rig::Laterality::Right, rRThigh, rRShin, report.RightPhasePerFrame[i]);

            // Compute global vertical delta (applied to root/hips and both legs).
            float deltaY = 0.0f;
            if (left.support && right.support) deltaY = 0.5f * (left.deltaY + right.deltaY);
            else if (left.support) deltaY = left.deltaY;
            else if (right.support) deltaY = right.deltaY;
            else {
                // swing/swing (flight): keep average to avoid sudden pops; use 0 or average of both needed-to-ground.
                if (left.ok && right.ok) deltaY = 0.5f * ((ground - MPA_GetJointPos(dst, Rig::SemanticRoles::Ankle, Rig::Laterality::Left)->y) +
                                                         (ground - MPA_GetJointPos(dst, Rig::SemanticRoles::Ankle, Rig::Laterality::Right)->y));
                else if (left.ok) deltaY = ground - MPA_GetJointPos(dst, Rig::SemanticRoles::Ankle, Rig::Laterality::Left)->y;
                else if (right.ok) deltaY = ground - MPA_GetJointPos(dst, Rig::SemanticRoles::Ankle, Rig::Laterality::Right)->y;
            }
            if (!MPA_IsFinite(deltaY)) deltaY = 0.0f;

            auto applyDelta = [&](Rig::Laterality lat) {
                auto hip = MPA_GetJointPos(dst, Rig::SemanticRoles::Hip, lat);
                auto knee = MPA_GetJointPos(dst, Rig::SemanticRoles::Knee, lat);
                auto ankle = MPA_GetJointPos(dst, Rig::SemanticRoles::Ankle, lat);
                if (hip && MPA_IsFinite(*hip)) { hip->y += deltaY; MPA_SetJointPos(dst, Rig::SemanticRoles::Hip, lat, *hip); }
                if (knee && MPA_IsFinite(*knee)) { knee->y += deltaY; MPA_SetJointPos(dst, Rig::SemanticRoles::Knee, lat, *knee); }
                if (ankle && MPA_IsFinite(*ankle)) {
                    // For support foot, force exact ground contact after adjustment.
                    ankle->y += deltaY;
                    bool support = (lat == Rig::Laterality::Left) ? (report.LeftPhasePerFrame[i] == FootContactPhase::Support) : (report.RightPhasePerFrame[i] == FootContactPhase::Support);
                    if (support) ankle->y = ground; // preserve contact
                    MPA_SetJointPos(dst, Rig::SemanticRoles::Ankle, lat, *ankle);
                }
            };
            if (left.ok) applyDelta(Rig::Laterality::Left);
            if (right.ok) applyDelta(Rig::Laterality::Right);

            // Adjust root/pelvis position vertically by same delta (horizontal preserved)
            if (dst.Root.has_value() && dst.Root->Position.has_value() && MPA_IsFinite(*dst.Root->Position)) {
                dst.Root->Position->y += deltaY;
            }
            // also Pelvis joint if present
            auto pelvis = MPA_GetJointPos(dst, Rig::SemanticRoles::Pelvis, Rig::Laterality::Center);
            if (pelvis && MPA_IsFinite(*pelvis)) { pelvis->y += deltaY; MPA_SetJointPos(dst, Rig::SemanticRoles::Pelvis, Rig::Laterality::Center, *pelvis); }

            // For swing feet, ensure we didn't flatten trajectory: we already rebuilt from adjusted hip
            // and only clamped support feet. Swing feet keep their reconstructed height.
        }

        report.Ok = true;
        return out;
    }
}
