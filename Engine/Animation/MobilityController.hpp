#pragma once

#include "Animation/AnimationBlender.hpp"
#include "Animation/ISemanticMotionSource.hpp"
#include "Animation/SemanticBodyMask.hpp"
#include "Animation/SemanticPose.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    struct MobilitySourceEntry
    {
        std::string Name;
        std::shared_ptr<ISemanticMotionSource> Source; // non-null required
        float Weight = 1.0f;
        int Layer = 0;
        bool Enabled = true;
        // 08-162: layer composition options (used when this layer is composed over previous layers).
        SemanticBlendMode Mode = SemanticBlendMode::Override;
        SemanticBodyMask Mask = SemanticBodyMask::FullBody();
    };

    struct MobilityEvaluationDiagnostic
    {
        std::string SourceName;
        std::string Message;
        bool IsError = false;
    };

    struct MobilityEvaluationResult
    {
        SemanticPose Pose;
        bool Ok = true;
        std::vector<MobilityEvaluationDiagnostic> Diagnostics;
    };

    // 08-159: Mobility controller / semantic pose mixer.
    // - Owns registrations (shared_ptr) but does not know concrete source types.
    // - Evaluates sources at explicit absolute time.
    // - Same-layer: weighted blend (normalized weights). Different layers: deterministic override composition.
    //
    // Weight rules:
    // - Enabled sources with finite weight > 0 participate.
    // - Weight == 0: does not contribute.
    // - Negative / NaN / Inf weight: evaluation error (no silent clamp).
    // - If all participating weights in a layer sum to 0: layer contributes nothing (reported).
    // - Weights are normalized within a layer by sum of participating weights.
    //
    // Same-layer blend rules (SemanticPose semantics):
    // - Rotations: SLERP (nlerp/SLERP via glm::slerp) between accumulated and next by normalized factor.
    // - Root position: linear interpolation when present.
    // - Root rotation: SLERP when present.
    // - BodyScale: linear interpolation when present in both participating poses.
    // - Roles missing from a source: source does not contribute that role; if no participating source
    //   provides a role, the role is absent. Missing roles are reported (not invented as identity).
    //
    // Layer composition rules:
    // - Layers evaluated in ascending Layer id, then registration order for determinism.
    // - Per-layer result is blended first, then composed over accumulated result.
    // - Composition is role-override: a later layer's role/root/scale replaces accumulated value when present.
    //   (Simple deterministic stack; not bone masks/advanced blending.)
    class MobilityController
    {
    public:
        bool AddSource(const std::string& name, std::shared_ptr<ISemanticMotionSource> source,
                       float weight = 1.0f, int layer = 0, bool enabled = true)
        {
            if (name.empty() || !source) return false;
            if (FindIndex(name).has_value()) return false;
            if (!IsValidWeight(weight)) return false;
            m_Entries.push_back({name, std::move(source), weight, layer, enabled});
            return true;
        }

        bool RemoveSource(const std::string& name)
        {
            auto idx = FindIndex(name);
            if (!idx.has_value()) return false;
            m_Entries.erase(m_Entries.begin() + static_cast<std::ptrdiff_t>(*idx));
            return true;
        }

        bool SetWeight(const std::string& name, float weight)
        {
            auto idx = FindIndex(name);
            if (!idx.has_value()) return false;
            if (!IsValidWeight(weight)) return false;
            m_Entries[*idx].Weight = weight;
            return true;
        }

        bool SetLayer(const std::string& name, int layer)
        {
            auto idx = FindIndex(name);
            if (!idx.has_value()) return false;
            m_Entries[*idx].Layer = layer;
            return true;
        }

        bool SetEnabled(const std::string& name, bool enabled)
        {
            auto idx = FindIndex(name);
            if (!idx.has_value()) return false;
            m_Entries[*idx].Enabled = enabled;
            return true;
        }

        bool SetMode(const std::string& name, SemanticBlendMode mode)
        {
            auto idx = FindIndex(name);
            if (!idx.has_value()) return false;
            m_Entries[*idx].Mode = mode;
            return true;
        }

        bool SetMask(const std::string& name, const SemanticBodyMask& mask)
        {
            auto idx = FindIndex(name);
            if (!idx.has_value()) return false;
            m_Entries[*idx].Mask = mask;
            return true;
        }

        bool SetLayerMode(int layer, SemanticBlendMode mode)
        {
            bool any = false;
            for (auto& e : m_Entries) { if (e.Layer == layer) { e.Mode = mode; any = true; } }
            return any;
        }

        bool SetLayerMask(int layer, const SemanticBodyMask& mask)
        {
            bool any = false;
            for (auto& e : m_Entries) { if (e.Layer == layer) { e.Mask = mask; any = true; } }
            return any;
        }

        const std::vector<MobilitySourceEntry>& GetEntries() const { return m_Entries; }
        void Clear() { m_Entries.clear(); }

        MobilityEvaluationResult Evaluate(double absoluteTimeSeconds) const
        {
            MobilityEvaluationResult out;
            out.Ok = true;

            if (!std::isfinite(absoluteTimeSeconds))
            {
                out.Ok = false;
                out.Diagnostics.push_back({"", "Invalid evaluation time (non-finite)", true});
                return out;
            }

            // Collect active layer ids in deterministic order.
            std::vector<int> layers;
            for (const auto& e : m_Entries)
            {
                if (!e.Enabled) continue;
                if (std::find(layers.begin(), layers.end(), e.Layer) == layers.end())
                    layers.push_back(e.Layer);
            }
            std::sort(layers.begin(), layers.end());

            bool hasAccum = false;
            SemanticPose accum;

            for (int layer : layers)
            {
                auto layerResult = EvaluateLayer(layer, absoluteTimeSeconds);
                for (auto& d : layerResult.Diagnostics) out.Diagnostics.push_back(std::move(d));
                if (!layerResult.Ok) out.Ok = false;
                if (!layerResult.HasPose) continue;

                // Layer composition settings (deterministic: first enabled contributing entry in this layer).
                SemanticBlendMode layerMode = SemanticBlendMode::Override;
                SemanticBodyMask layerMask = SemanticBodyMask::FullBody();
                float layerWeight = 1.0f;
                bool hasLayerSettings = false;
                for (const auto& e : m_Entries)
                {
                    if (e.Layer != layer || !e.Enabled) continue;
                    if (e.Weight <= 0.0f) continue;
                    layerMode = e.Mode;
                    layerMask = e.Mask;
                    layerWeight = e.Weight; // for single-source layer semantics; multi-source layers use internal normalized blend
                    hasLayerSettings = true;
                    break;
                }
                // If multiple contributing sources exist in layer, treat layer as full-strength composed result
                // (weights already normalized inside layer). This preserves existing behavior.
                {
                    std::size_t contribCount = 0;
                    for (const auto& e : m_Entries) if (e.Layer == layer && e.Enabled && e.Weight > 0.0f) ++contribCount;
                    if (contribCount > 1) layerWeight = 1.0f;
                }
                (void)hasLayerSettings;

                if (!hasAccum)
                {
                    accum = layerResult.Pose;
                    hasAccum = true;
                }
                else
                {
                    accum = BlendSemanticPose(accum, layerResult.Pose, layerMode, layerWeight, layerMask);
                }
            }

            if (hasAccum)
                out.Pose = accum;
            return out;
        }

    private:
        struct LayerEvalResult
        {
            SemanticPose Pose;
            bool HasPose = false;
            bool Ok = true;
            std::vector<MobilityEvaluationDiagnostic> Diagnostics;
        };

        struct WeightedPose
        {
            SemanticPose Pose;
            float Weight = 0.0f;
            std::string Name;
        };

        static bool IsValidWeight(float w)
        {
            return std::isfinite(w) && w >= 0.0f;
        }

        std::optional<std::size_t> FindIndex(const std::string& name) const
        {
            for (std::size_t i = 0; i < m_Entries.size(); ++i)
                if (m_Entries[i].Name == name) return i;
            return std::nullopt;
        }

        static bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && glm::length(q) > 1e-6f;
        }

        static glm::quat SafeNormalize(const glm::quat& q)
        {
            return glm::normalize(q);
        }

        static void ComposeOverride(SemanticPose& base, const SemanticPose& over)
        {
            // Later layer overrides roles present in it.
            for (const auto& r : over.GetRotations())
            {
                base.SetRotation(r.Key, r.LocalDelta);
            }
            if (over.Root().HasPosition) base.SetRootPosition(over.Root().Position);
            if (over.Root().HasRotation) base.SetRootRotation(over.Root().Rotation);
            if (over.GetBodyScale().has_value()) base.SetBodyScale(*over.GetBodyScale());
        }

        LayerEvalResult EvaluateLayer(int layer, double absoluteTimeSeconds) const
        {
            LayerEvalResult out;
            std::vector<WeightedPose> weighted;
            float weightSum = 0.0f;

            for (const auto& e : m_Entries)
            {
                if (e.Layer != layer || !e.Enabled) continue;
                if (!std::isfinite(e.Weight) || e.Weight < 0.0f)
                {
                    out.Ok = false;
                    out.Diagnostics.push_back({e.Name, "Invalid weight (negative/non-finite)", true});
                    continue;
                }
                if (e.Weight == 0.0f)
                {
                    out.Diagnostics.push_back({e.Name, "Weight 0: source skipped", false});
                    continue;
                }
                if (!e.Source)
                {
                    out.Ok = false;
                    out.Diagnostics.push_back({e.Name, "Null source", true});
                    continue;
                }

                SemanticMotionSourceResult sr = e.Source->Evaluate(absoluteTimeSeconds);
                if (!sr.Ok())
                {
                    out.Ok = false;
                    out.Diagnostics.push_back({e.Name, "Source evaluation failed: " + sr.Message, true});
                    continue;
                }
                auto vr = sr.Pose.Validate();
                if (!vr.Ok())
                {
                    out.Ok = false;
                    out.Diagnostics.push_back({e.Name, "Source returned invalid SemanticPose", true});
                    continue;
                }
                weighted.push_back({sr.Pose, e.Weight, e.Name});
                weightSum += e.Weight;
                if (!sr.MissingRoles.empty())
                {
                    out.Diagnostics.push_back({e.Name, "Source reported missing roles", false});
                }
            }

            if (weighted.empty())
            {
                if (weightSum == 0.0f)
                    out.Diagnostics.push_back({"", "Layer has no contributing sources (all disabled/zero weight/failed)", false});
                return out;
            }
            if (!(weightSum > 0.0f) || !std::isfinite(weightSum))
            {
                out.Ok = false;
                out.Diagnostics.push_back({"", "Layer weight sum invalid", true});
                return out;
            }

            // Normalize weights.
            for (auto& wp : weighted) wp.Weight = wp.Weight / weightSum;

            // Blend into accumulator.
            SemanticPose accum = weighted[0].Pose;
            float accumWeight = weighted[0].Weight;

            // For roles not present in first but present in others, we need to include them.
            // Strategy: build union role set; for each role, blend among sources that provide it,
            // using their normalized weights re-normalized over providers.
            // Same for root/scale.
            SemanticPose blended;

            // --- Rotations (union) ---
            std::vector<Rig::SemanticRoleKey> keys;
            for (const auto& wp : weighted)
            {
                for (const auto& r : wp.Pose.GetRotations())
                {
                    bool exists = false;
                    for (const auto& k : keys) if (k == r.Key) { exists = true; break; }
                    if (!exists) keys.push_back(r.Key);
                }
            }
            // Preserve deterministic order by first appearance (above).

            for (const auto& key : keys)
            {
                float sumW = 0.0f;
                for (const auto& wp : weighted) if (wp.Pose.HasRotation(key)) sumW += wp.Weight;
                if (!(sumW > 0.0f)) continue;

                bool has = false;
                glm::quat accQ(1,0,0,0);
                float accW = 0.0f;
                for (const auto& wp : weighted)
                {
                    auto rq = wp.Pose.GetRotation(key);
                    if (rq.Status != SemanticPoseRoleStatus::Found) continue;
                    glm::quat q = SafeNormalize(*rq.LocalDelta);
                    float wn = wp.Weight / sumW;
                    if (!has)
                    {
                        accQ = q;
                        accW = wn;
                        has = true;
                    }
                    else
                    {
                        float newW = accW + wn;
                        float t = (newW > 0.0f) ? (wn / newW) : 0.0f;
                        // Ensure shortest path
                        if (glm::dot(accQ, q) < 0.0f) q = glm::quat(-q.w, -q.x, -q.y, -q.z);
                        accQ = SafeNormalize(glm::slerp(accQ, q, t));
                        accW = newW;
                    }
                }
                if (has && IsFiniteQuat(accQ)) blended.SetRotation(key, accQ);
            }

            // --- Root position ---
            {
                float sumW = 0.0f;
                for (const auto& wp : weighted) if (wp.Pose.Root().HasPosition) sumW += wp.Weight;
                if (sumW > 0.0f)
                {
                    glm::vec3 p(0.0f);
                    for (const auto& wp : weighted)
                        if (wp.Pose.Root().HasPosition) p += wp.Pose.Root().Position * (wp.Weight / sumW);
                    blended.SetRootPosition(p);
                }
            }
            // --- Root rotation ---
            {
                float sumW = 0.0f;
                for (const auto& wp : weighted) if (wp.Pose.Root().HasRotation) sumW += wp.Weight;
                if (sumW > 0.0f)
                {
                    bool has = false; glm::quat accQ(1,0,0,0); float accW = 0.0f;
                    for (const auto& wp : weighted)
                    {
                        if (!wp.Pose.Root().HasRotation) continue;
                        glm::quat q = SafeNormalize(wp.Pose.Root().Rotation);
                        float wn = wp.Weight / sumW;
                        if (!has) { accQ = q; accW = wn; has = true; }
                        else {
                            float newW = accW + wn;
                            float t = (newW > 0.0f) ? (wn / newW) : 0.0f;
                            if (glm::dot(accQ, q) < 0.0f) q = glm::quat(-q.w, -q.x, -q.y, -q.z);
                            accQ = SafeNormalize(glm::slerp(accQ, q, t));
                            accW = newW;
                        }
                    }
                    if (has && IsFiniteQuat(accQ)) blended.SetRootRotation(accQ);
                }
            }
            // --- Body scale ---
            {
                float sumW = 0.0f;
                for (const auto& wp : weighted) if (wp.Pose.GetBodyScale().has_value()) sumW += wp.Weight;
                if (sumW > 0.0f)
                {
                    float s = 0.0f;
                    for (const auto& wp : weighted)
                        if (wp.Pose.GetBodyScale().has_value()) s += (*wp.Pose.GetBodyScale()) * (wp.Weight / sumW);
                    if (std::isfinite(s) && s > 0.0f) blended.SetBodyScale(s);
                }
            }

            out.Pose = blended;
            out.HasPose = true;
            (void)accum; (void)accumWeight;
            return out;
        }

        std::vector<MobilitySourceEntry> m_Entries;
    };
}
