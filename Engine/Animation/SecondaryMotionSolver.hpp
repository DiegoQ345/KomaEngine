#pragma once

#include "Rig/SecondaryMotionGroup.hpp"
#include "Rig/BoneRef.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-172: Simple secondary-motion solver (rotational spring-damper, fixed timestep).
    // Pure (no OpenGL/Renderer/GLFW/Application). No collisions/cloth/rigid bodies.
    //
    // Contract:
    // - Input "primary pose" = node-local transforms for the hierarchy (already computed by previous stages).
    // - Output = copy of primary pose with secondary rotation applied to configured chain bones.
    // - State is external to SkeletonProfile and owned by caller (SecondaryMotionState).
    // - Solver does NOT accumulate across calls: each evaluation composes dynamic rotation over primary local.
    // - Fixed timestep with accumulator. Variable frame dt is consumed in fixed steps; excess time is preserved.

    struct SecondaryMotionSettings
    {
        float FixedTimeStepSeconds = 1.0f / 60.0f; // constant simulation step
        int MaxSubStepsPerUpdate = 8;               // prevents spiral-of-death
        // Gravity influence scale (dimensionless). 0 disables gravity term.
        // Gravity is applied as a small angular bias in local space (approximation; see report).
        float GravityInfluence = 0.25f;
        // Teleport/discontinuity auto-reset threshold (radians) for primary-target jump. 0 disables auto-detect.
        // Explicit Reset*() is always available and preferred.
        float AutoResetAngleThresholdRadians = 0.0f;
    };

    struct SecondaryMotionBoneState
    {
        glm::quat DynamicLocalRotation{1.0f, 0.0f, 0.0f, 0.0f}; // current simulated local rotation
        glm::vec3 AngularVelocity{0.0f, 0.0f, 0.0f};             // radians/sec, local axis-angle vector
        bool Initialized = false;
    };

    struct SecondaryMotionChainState
    {
        std::string ChainId;
        std::vector<SecondaryMotionBoneState> Bones; // same order as chain config
    };

    struct SecondaryMotionGroupState
    {
        std::string GroupId;
        bool EnabledOverride = true; // runtime enable (ANDed with config Enabled)
        std::vector<SecondaryMotionChainState> Chains;
    };

    struct SecondaryMotionState
    {
        std::vector<SecondaryMotionGroupState> Groups;
        float AccumulatorSeconds = 0.0f;
        bool Initialized = false;

        void Clear()
        {
            Groups.clear();
            AccumulatorSeconds = 0.0f;
            Initialized = false;
        }
    };

    struct SecondaryMotionSolveDiagnostic
    {
        std::string GroupId;
        std::string ChainId;
        std::string Message;
        bool IsError = false;
    };

    struct SecondaryMotionSolveResult
    {
        std::vector<glm::mat4> NodeLocalTransforms; // result (copy of primary with secondary applied)
        bool Ok = true;
        int StepsSimulated = 0;
        std::vector<SecondaryMotionSolveDiagnostic> Diagnostics;
    };

    namespace SecondaryMotionDetail
    {
        inline bool IsFinite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
        inline bool IsFinite(const glm::quat& q) { return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z); }
        inline bool IsFinite(const glm::mat4& m)
        {
            for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) if (!std::isfinite(m[c][r])) return false;
            return true;
        }

        inline glm::quat SafeNormalize(const glm::quat& q)
        {
            const float len = glm::length(q);
            if (!std::isfinite(len) || len <= 1e-6f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            glm::quat n = q / len;
            if (n.w < 0.0f) n = -n; // shortest-path canonical sign
            return n;
        }

        // Rotation vector (axis * angle, radians), shortest path. Angle in [-pi, pi].
        inline glm::vec3 QuatToRotationVector(glm::quat q)
        {
            q = SafeNormalize(q);
            const float w = glm::clamp(q.w, -1.0f, 1.0f);
            const float angle = 2.0f * std::acos(w);
            const float s = std::sqrt(std::max(0.0f, 1.0f - w * w));
            if (s < 1e-5f || angle < 1e-6f)
                return glm::vec3(2.0f * q.x, 2.0f * q.y, 2.0f * q.z);
            return glm::vec3(q.x / s, q.y / s, q.z / s) * angle;
        }

        inline glm::quat RotationVectorToQuat(const glm::vec3& v)
        {
            const float angle = glm::length(v);
            if (!std::isfinite(angle) || angle < 1e-6f)
                return SafeNormalize(glm::quat(1.0f, v.x * 0.5f, v.y * 0.5f, v.z * 0.5f));
            return SafeNormalize(glm::angleAxis(angle, v / angle));
        }

        inline void DecomposeTRS(const glm::mat4& m, glm::vec3& t, glm::quat& r, glm::vec3& s)
        {
            t = glm::vec3(m[3]);
            glm::vec3 col0(m[0]); glm::vec3 col1(m[1]); glm::vec3 col2(m[2]);
            s.x = glm::length(col0); s.y = glm::length(col1); s.z = glm::length(col2);
            const float eps = 1e-6f;
            if (s.x < eps) s.x = 1.0f; if (s.y < eps) s.y = 1.0f; if (s.z < eps) s.z = 1.0f;
            glm::mat3 rotM; rotM[0] = col0 / s.x; rotM[1] = col1 / s.y; rotM[2] = col2 / s.z;
            if (glm::determinant(rotM) < 0.0f) { s.x = -s.x; rotM[0] = -rotM[0]; }
            r = SafeNormalize(glm::quat_cast(rotM));
        }

        inline glm::mat4 ComposeTRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
        {
            const glm::mat4 T = glm::translate(glm::mat4(1.0f), t);
            const glm::mat4 R = glm::mat4_cast(SafeNormalize(r));
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), s);
            return T * R * S;
        }

        // Resolve BoneRef to node index by exact hierarchical path match (root->node) using frame arrays.
        inline std::size_t ResolveBoneRefNodeIndex(
            const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices,
            const Rig::BoneRef& boneRef)
        {
            if (!boneRef.IsValid()) return static_cast<std::size_t>(-1);
            const auto& segs = boneRef.PathSegments;
            std::size_t found = static_cast<std::size_t>(-1);
            std::size_t matchCount = 0;
            const std::size_t n = nodeNames.size();
            if (nodeParentIndices.size() != n) return static_cast<std::size_t>(-1);
            for (std::size_t i = 0; i < n; ++i)
            {
                if (nodeNames[i] != segs.back()) continue;
                bool ok = true;
                std::size_t cur = i;
                for (std::size_t s = segs.size(); s > 0; --s)
                {
                    if (cur >= n || nodeNames[cur] != segs[s - 1]) { ok = false; break; }
                    cur = nodeParentIndices[cur];
                }
                if (ok)
                {
                    ++matchCount;
                    if (matchCount == 1) found = i;
                }
            }
            return (matchCount == 1) ? found : static_cast<std::size_t>(-1);
        }

        inline bool IsValidNodeIndex(std::size_t idx, std::size_t count)
        {
            return idx != static_cast<std::size_t>(-1) && idx < count;
        }
    }

    inline std::size_t ResolveSecondaryMotionBoneRef(
        const std::vector<std::string>& nodeNames,
        const std::vector<std::size_t>& nodeParentIndices,
        const Rig::BoneRef& boneRef)
    {
        return SecondaryMotionDetail::ResolveBoneRefNodeIndex(nodeNames, nodeParentIndices, boneRef);
    }

    class SecondaryMotionSolver
    {
    public:
        explicit SecondaryMotionSolver(SecondaryMotionSettings settings = {}) : m_Settings(settings) {}

        const SecondaryMotionSettings& GetSettings() const { return m_Settings; }
        void SetSettings(const SecondaryMotionSettings& s) { m_Settings = s; }

        // Ensures state matches config. Preserves existing dynamic state when ids match.
        void EnsureState(const std::vector<Rig::SecondaryMotionGroup>& groups, SecondaryMotionState& state) const
        {
            std::vector<SecondaryMotionGroupState> newGroups;
            newGroups.reserve(groups.size());
            for (const auto& g : groups)
            {
                SecondaryMotionGroupState gs;
                gs.GroupId = g.Id;
                const SecondaryMotionGroupState* oldG = FindGroupState(state, g.Id);
                gs.EnabledOverride = oldG ? oldG->EnabledOverride : true;
                gs.Chains.reserve(g.Chains.size());
                for (const auto& ch : g.Chains)
                {
                    SecondaryMotionChainState cs;
                    cs.ChainId = ch.Id;
                    cs.Bones.resize(ch.Bones.size());
                    const SecondaryMotionChainState* oldC = oldG ? FindChainState(*oldG, ch.Id) : nullptr;
                    if (oldC && oldC->Bones.size() == ch.Bones.size()) cs.Bones = oldC->Bones;
                    gs.Chains.push_back(std::move(cs));
                }
                newGroups.push_back(std::move(gs));
            }
            state.Groups = std::move(newGroups);
            state.Initialized = true;
        }

        void ResetAll(
            const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::vector<glm::mat4>& primaryNodeLocals,
            const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices,
            SecondaryMotionState& state) const
        {
            EnsureState(groups, state);
            state.AccumulatorSeconds = 0.0f;
            for (std::size_t gi = 0; gi < groups.size() && gi < state.Groups.size(); ++gi)
                ResetGroupState(groups[gi], primaryNodeLocals, nodeNames, nodeParentIndices, state.Groups[gi]);
            state.Initialized = true;
        }

        bool ResetGroup(
            const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::string& groupId,
            const std::vector<glm::mat4>& primaryNodeLocals,
            const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices,
            SecondaryMotionState& state) const
        {
            EnsureState(groups, state);
            for (std::size_t gi = 0; gi < groups.size(); ++gi)
            {
                if (groups[gi].Id == groupId && gi < state.Groups.size())
                {
                    ResetGroupState(groups[gi], primaryNodeLocals, nodeNames, nodeParentIndices, state.Groups[gi]);
                    return true;
                }
            }
            return false;
        }

        bool ResetChain(
            const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::string& groupId,
            const std::string& chainId,
            const std::vector<glm::mat4>& primaryNodeLocals,
            const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices,
            SecondaryMotionState& state) const
        {
            EnsureState(groups, state);
            for (std::size_t gi = 0; gi < groups.size(); ++gi)
            {
                if (groups[gi].Id != groupId || gi >= state.Groups.size()) continue;
                for (std::size_t ci = 0; ci < groups[gi].Chains.size() && ci < state.Groups[gi].Chains.size(); ++ci)
                {
                    if (groups[gi].Chains[ci].Id == chainId)
                    {
                        ResetChainState(groups[gi].Chains[ci], primaryNodeLocals, nodeNames, nodeParentIndices, state.Groups[gi].Chains[ci]);
                        return true;
                    }
                }
            }
            return false;
        }

        bool SetGroupEnabled(SecondaryMotionState& state, const std::string& groupId, bool enabled) const
        {
            for (auto& g : state.Groups) if (g.GroupId == groupId) { g.EnabledOverride = enabled; return true; }
            return false;
        }
        bool GetGroupEnabled(const SecondaryMotionState& state, const std::string& groupId, bool& out) const
        {
            for (const auto& g : state.Groups) if (g.GroupId == groupId) { out = g.EnabledOverride; return true; }
            return false;
        }

        // Fixed-timestep update. Primary pose is NOT mutated. Result starts as primary copy.
        // Disabled groups (config or runtime): no secondary applied, velocities zeroed, state re-synced to primary (deterministic re-enable).
        SecondaryMotionSolveResult Update(
            const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::vector<glm::mat4>& primaryNodeLocals,
            const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices,
            float deltaTimeSeconds,
            SecondaryMotionState& state) const
        {
            SecondaryMotionSolveResult result;
            result.NodeLocalTransforms = primaryNodeLocals;
            if (primaryNodeLocals.size() != nodeNames.size() || nodeNames.size() != nodeParentIndices.size())
            {
                result.Ok = false;
                result.Diagnostics.push_back({"", "", "node arrays size mismatch", true});
                return result;
            }
            if (!std::isfinite(deltaTimeSeconds) || deltaTimeSeconds < 0.0f)
            {
                result.Ok = false;
                result.Diagnostics.push_back({"", "", "deltaTimeSeconds must be finite and >= 0", true});
                return result;
            }
            if (!(m_Settings.FixedTimeStepSeconds > 0.0f) || !std::isfinite(m_Settings.FixedTimeStepSeconds) || m_Settings.MaxSubStepsPerUpdate < 1)
            {
                result.Ok = false;
                result.Diagnostics.push_back({"", "", "invalid fixed timestep settings", true});
                return result;
            }

            EnsureState(groups, state);
            InitializeUninitialized(groups, primaryNodeLocals, nodeNames, nodeParentIndices, state);

            if (m_Settings.AutoResetAngleThresholdRadians > 0.0f)
                DetectAndResetTeleports(groups, primaryNodeLocals, nodeNames, nodeParentIndices, state, result);

            state.AccumulatorSeconds += deltaTimeSeconds;
            const float h = m_Settings.FixedTimeStepSeconds;
            int steps = 0;
            while (state.AccumulatorSeconds + 1e-6f >= h && steps < m_Settings.MaxSubStepsPerUpdate)
            {
                StepOnce(groups, primaryNodeLocals, nodeNames, nodeParentIndices, h, state);
                state.AccumulatorSeconds -= h;
                ++steps;
            }
            if (steps == m_Settings.MaxSubStepsPerUpdate && state.AccumulatorSeconds > h)
            {
                state.AccumulatorSeconds = std::fmod(state.AccumulatorSeconds, h);
                result.Diagnostics.push_back({"", "", "accumulator clamped after max substeps (spiral-of-death protection)", false});
            }
            result.StepsSimulated = steps;
            ApplyToPose(groups, primaryNodeLocals, nodeNames, nodeParentIndices, state, result);
            return result;
        }

    private:
        SecondaryMotionSettings m_Settings;

        static const SecondaryMotionGroupState* FindGroupState(const SecondaryMotionState& state, const std::string& id)
        { for (const auto& g : state.Groups) if (g.GroupId == id) return &g; return nullptr; }
        static const SecondaryMotionChainState* FindChainState(const SecondaryMotionGroupState& g, const std::string& id)
        { for (const auto& c : g.Chains) if (c.ChainId == id) return &c; return nullptr; }
        static bool IsGroupActive(const Rig::SecondaryMotionGroup& cfg, const SecondaryMotionGroupState& st)
        { return cfg.Enabled && st.EnabledOverride; }

        void ResetChainState(const Rig::SecondaryMotionChain& chain, const std::vector<glm::mat4>& primaryNodeLocals,
            const std::vector<std::string>& nodeNames, const std::vector<std::size_t>& nodeParentIndices,
            SecondaryMotionChainState& chainState) const
        {
            chainState.ChainId = chain.Id;
            chainState.Bones.assign(chain.Bones.size(), SecondaryMotionBoneState{});
            for (std::size_t bi = 0; bi < chain.Bones.size(); ++bi)
            {
                const std::size_t nodeIdx = ResolveSecondaryMotionBoneRef(nodeNames, nodeParentIndices, chain.Bones[bi]);
                auto& bs = chainState.Bones[bi];
                bs.AngularVelocity = glm::vec3(0.0f);
                bs.Initialized = true;
                if (SecondaryMotionDetail::IsValidNodeIndex(nodeIdx, primaryNodeLocals.size()))
                {
                    glm::vec3 t,s; glm::quat r;
                    SecondaryMotionDetail::DecomposeTRS(primaryNodeLocals[nodeIdx], t, r, s);
                    bs.DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(r);
                }
                else bs.DynamicLocalRotation = glm::quat(1.0f,0,0,0);
            }
        }

        void ResetGroupState(const Rig::SecondaryMotionGroup& group, const std::vector<glm::mat4>& primaryNodeLocals,
            const std::vector<std::string>& nodeNames, const std::vector<std::size_t>& nodeParentIndices,
            SecondaryMotionGroupState& groupState) const
        {
            groupState.GroupId = group.Id;
            groupState.Chains.assign(group.Chains.size(), SecondaryMotionChainState{});
            for (std::size_t ci = 0; ci < group.Chains.size(); ++ci)
                ResetChainState(group.Chains[ci], primaryNodeLocals, nodeNames, nodeParentIndices, groupState.Chains[ci]);
        }

        void InitializeUninitialized(const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::vector<glm::mat4>& primaryNodeLocals, const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices, SecondaryMotionState& state) const
        {
            for (std::size_t gi = 0; gi < groups.size() && gi < state.Groups.size(); ++gi)
            {
                auto& gs = state.Groups[gi]; const auto& g = groups[gi];
                for (std::size_t ci = 0; ci < g.Chains.size() && ci < gs.Chains.size(); ++ci)
                {
                    auto& cs = gs.Chains[ci]; const auto& ch = g.Chains[ci];
                    if (cs.Bones.size() != ch.Bones.size()) cs.Bones.assign(ch.Bones.size(), SecondaryMotionBoneState{});
                    for (std::size_t bi = 0; bi < ch.Bones.size(); ++bi)
                    {
                        auto& bs = cs.Bones[bi]; if (bs.Initialized) continue;
                        const std::size_t nodeIdx = ResolveSecondaryMotionBoneRef(nodeNames, nodeParentIndices, ch.Bones[bi]);
                        bs.AngularVelocity = glm::vec3(0.0f); bs.Initialized = true;
                        if (SecondaryMotionDetail::IsValidNodeIndex(nodeIdx, primaryNodeLocals.size()))
                        { glm::vec3 t,s; glm::quat r; SecondaryMotionDetail::DecomposeTRS(primaryNodeLocals[nodeIdx], t, r, s); bs.DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(r); }
                        else bs.DynamicLocalRotation = glm::quat(1.0f,0,0,0);
                    }
                }
            }
        }

        void DetectAndResetTeleports(const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::vector<glm::mat4>& primaryNodeLocals, const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices, SecondaryMotionState& state,
            SecondaryMotionSolveResult& result) const
        {
            const float threshold = m_Settings.AutoResetAngleThresholdRadians;
            for (std::size_t gi = 0; gi < groups.size() && gi < state.Groups.size(); ++gi)
            {
                bool needsReset = false; const auto& g = groups[gi]; auto& gs = state.Groups[gi];
                for (std::size_t ci = 0; ci < g.Chains.size() && ci < gs.Chains.size() && !needsReset; ++ci)
                {
                    const auto& ch = g.Chains[ci]; auto& cs = gs.Chains[ci];
                    for (std::size_t bi = 0; bi < ch.Bones.size() && bi < cs.Bones.size(); ++bi)
                    {
                        const std::size_t nodeIdx = ResolveSecondaryMotionBoneRef(nodeNames, nodeParentIndices, ch.Bones[bi]);
                        if (!SecondaryMotionDetail::IsValidNodeIndex(nodeIdx, primaryNodeLocals.size())) continue;
                        glm::vec3 t,s; glm::quat targetR; SecondaryMotionDetail::DecomposeTRS(primaryNodeLocals[nodeIdx], t, targetR, s);
                        glm::quat delta = SecondaryMotionDetail::SafeNormalize(glm::inverse(cs.Bones[bi].DynamicLocalRotation) * SecondaryMotionDetail::SafeNormalize(targetR));
                        if (glm::length(SecondaryMotionDetail::QuatToRotationVector(delta)) > threshold) { needsReset = true; break; }
                    }
                }
                if (needsReset)
                {
                    ResetGroupState(g, primaryNodeLocals, nodeNames, nodeParentIndices, gs);
                    result.Diagnostics.push_back({g.Id, "", "group reset due to primary-pose discontinuity (auto)", false});
                }
            }
        }

        void StepOnce(const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::vector<glm::mat4>& primaryNodeLocals, const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices, float h, SecondaryMotionState& state) const
        {
            for (std::size_t gi = 0; gi < groups.size() && gi < state.Groups.size(); ++gi)
            {
                const auto& g = groups[gi]; auto& gs = state.Groups[gi];
                if (!IsGroupActive(g, gs))
                {
                    // Disabled: zero velocities; dynamic rotation is re-synced in ApplyToPose.
                    for (auto& chs : gs.Chains) for (auto& bs : chs.Bones) bs.AngularVelocity = glm::vec3(0.0f);
                    continue;
                }
                const float stiffness = glm::clamp(g.Stiffness, 0.0f, 1.0f);
                const float damping = glm::clamp(g.Damping, 0.0f, 1.0f);
                const float k = stiffness * 120.0f;
                const float c = damping * 2.0f * std::sqrt(std::max(k, 0.0001f)); // near-critical at damping=1

                for (std::size_t ci = 0; ci < g.Chains.size() && ci < gs.Chains.size(); ++ci)
                {
                    const auto& ch = g.Chains[ci]; auto& cs = gs.Chains[ci];
                    for (std::size_t bi = 0; bi < ch.Bones.size() && bi < cs.Bones.size(); ++bi)
                    {
                        const std::size_t nodeIdx = ResolveSecondaryMotionBoneRef(nodeNames, nodeParentIndices, ch.Bones[bi]);
                        if (!SecondaryMotionDetail::IsValidNodeIndex(nodeIdx, primaryNodeLocals.size())) continue;
                        auto& bs = cs.Bones[bi]; if (!bs.Initialized) continue;

                        glm::vec3 t,s; glm::quat targetR; SecondaryMotionDetail::DecomposeTRS(primaryNodeLocals[nodeIdx], t, targetR, s);
                        targetR = SecondaryMotionDetail::SafeNormalize(targetR);
                        glm::quat currentR = SecondaryMotionDetail::SafeNormalize(bs.DynamicLocalRotation);

                        // Error rotation taking current -> target (shortest path)
                        glm::quat errQ = SecondaryMotionDetail::SafeNormalize(glm::inverse(currentR) * targetR);
                        glm::vec3 errVec = SecondaryMotionDetail::QuatToRotationVector(errQ);

                        // Gravity approximation (documented): angular bias rotating local +Y toward gravity dir in local space.
                        glm::vec3 gravityBias(0.0f);
                        if (m_Settings.GravityInfluence > 0.0f)
                        {
                            const glm::vec3 gWorld(g.GravityX, g.GravityY, g.GravityZ);
                            const float gLen = glm::length(gWorld);
                            if (gLen > 1e-6f && SecondaryMotionDetail::IsFinite(gWorld))
                            {
                                glm::vec3 gravityDir = gWorld / gLen;
                                glm::vec3 gravityLocal = glm::inverse(targetR) * gravityDir;
                                glm::vec3 axis = glm::cross(glm::vec3(0,1,0), gravityLocal);
                                const float axisLen = glm::length(axis);
                                if (axisLen > 1e-6f)
                                    gravityBias = (axis / axisLen) * (gLen * m_Settings.GravityInfluence * (1.0f - stiffness));
                            }
                        }

                        glm::vec3 angularAcc = (errVec * k) - (bs.AngularVelocity * c) + gravityBias;
                        if (!SecondaryMotionDetail::IsFinite(angularAcc)) angularAcc = glm::vec3(0.0f);
                        bs.AngularVelocity += angularAcc * h;
                        if (!SecondaryMotionDetail::IsFinite(bs.AngularVelocity)) bs.AngularVelocity = glm::vec3(0.0f);

                        glm::quat delta = SecondaryMotionDetail::RotationVectorToQuat(bs.AngularVelocity * h);
                        glm::quat newR = SecondaryMotionDetail::SafeNormalize(currentR * delta);
                        newR = ClampToLimit(targetR, newR, g.Limits.MaxAngleDegrees, bs.AngularVelocity);
                        bs.DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(newR);
                    }
                }
            }
        }

        static glm::quat ClampToLimit(const glm::quat& targetR, const glm::quat& currentR, float maxAngleDegrees, glm::vec3& angularVelocity)
        {
            const float maxRad = glm::radians(glm::clamp(maxAngleDegrees, 0.0f, 180.0f));
            glm::quat delta = SecondaryMotionDetail::SafeNormalize(glm::inverse(SecondaryMotionDetail::SafeNormalize(targetR)) * SecondaryMotionDetail::SafeNormalize(currentR));
            glm::vec3 rv = SecondaryMotionDetail::QuatToRotationVector(delta);
            const float angle = glm::length(rv);
            if (!std::isfinite(angle) || angle <= 1e-6f) return currentR;
            if (angle <= maxRad) return currentR;
            const glm::vec3 axis = rv / angle;
            const float vAlong = glm::dot(angularVelocity, axis);
            if (vAlong > 0.0f) angularVelocity -= axis * vAlong; // remove outward velocity
            return SecondaryMotionDetail::SafeNormalize(SecondaryMotionDetail::SafeNormalize(targetR) * SecondaryMotionDetail::RotationVectorToQuat(axis * maxRad));
        }

        void ApplyToPose(const std::vector<Rig::SecondaryMotionGroup>& groups,
            const std::vector<glm::mat4>& primaryNodeLocals, const std::vector<std::string>& nodeNames,
            const std::vector<std::size_t>& nodeParentIndices, SecondaryMotionState& state,
            SecondaryMotionSolveResult& result) const
        {
            result.NodeLocalTransforms = primaryNodeLocals; // start from primary (no accumulation)
            for (std::size_t gi = 0; gi < groups.size() && gi < state.Groups.size(); ++gi)
            {
                const auto& g = groups[gi]; auto& gs = state.Groups[gi];
                if (!IsGroupActive(g, gs))
                {
                    // Disabled: no residual. Re-sync state to primary so re-enable is deterministic (no old velocity).
                    for (std::size_t ci = 0; ci < g.Chains.size() && ci < gs.Chains.size(); ++ci)
                    {
                        const auto& ch = g.Chains[ci]; auto& cs = gs.Chains[ci];
                        for (std::size_t bi = 0; bi < ch.Bones.size() && bi < cs.Bones.size(); ++bi)
                        {
                            const std::size_t nodeIdx = ResolveSecondaryMotionBoneRef(nodeNames, nodeParentIndices, ch.Bones[bi]);
                            auto& bs = cs.Bones[bi];
                            bs.AngularVelocity = glm::vec3(0.0f);
                            if (SecondaryMotionDetail::IsValidNodeIndex(nodeIdx, primaryNodeLocals.size()))
                            {
                                glm::vec3 t,s; glm::quat r; SecondaryMotionDetail::DecomposeTRS(primaryNodeLocals[nodeIdx], t, r, s);
                                bs.DynamicLocalRotation = SecondaryMotionDetail::SafeNormalize(r);
                                bs.Initialized = true;
                            }
                        }
                    }
                    continue;
                }

                for (std::size_t ci = 0; ci < g.Chains.size() && ci < gs.Chains.size(); ++ci)
                {
                    const auto& ch = g.Chains[ci]; auto& cs = gs.Chains[ci];
                    if (cs.Bones.size() != ch.Bones.size()) continue;
                    for (std::size_t bi = 0; bi < ch.Bones.size(); ++bi)
                    {
                        const std::size_t nodeIdx = ResolveSecondaryMotionBoneRef(nodeNames, nodeParentIndices, ch.Bones[bi]);
                        if (!SecondaryMotionDetail::IsValidNodeIndex(nodeIdx, primaryNodeLocals.size()))
                        {
                            result.Diagnostics.push_back({g.Id, ch.Id, "bone ref did not resolve to node: " + ch.Bones[bi].ToPathString(), true});
                            result.Ok = false;
                            continue;
                        }
                        const auto& bs = cs.Bones[bi]; if (!bs.Initialized) continue;
                        glm::vec3 t,s,prT; glm::quat pr; SecondaryMotionDetail::DecomposeTRS(primaryNodeLocals[nodeIdx], t, pr, s); (void)prT;
                        result.NodeLocalTransforms[nodeIdx] = SecondaryMotionDetail::ComposeTRS(t, bs.DynamicLocalRotation, s);
                        if (!SecondaryMotionDetail::IsFinite(result.NodeLocalTransforms[nodeIdx]))
                        {
                            result.Diagnostics.push_back({g.Id, ch.Id, "non-finite secondary motion result for bone: " + ch.Bones[bi].ToPathString(), true});
                            result.Ok = false;
                            result.NodeLocalTransforms[nodeIdx] = primaryNodeLocals[nodeIdx];
                        }
                    }
                }
            }
        }
    };
}
