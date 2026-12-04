#include "GlbMotionAdapter.hpp"
#include "Animation/MotionValidation.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>

namespace KomaEngine::MotionIO
{
    using namespace KomaEngine::Animation;

    namespace
    {
        constexpr double kTimeEps = 1e-6;

        double TicksToSeconds(double ticks, double ticksPerSecond)
        {
            if (ticksPerSecond > 0.0 && std::isfinite(ticksPerSecond))
                return ticks / ticksPerSecond;
            // Assimp sometimes provides 0; treat ticks as seconds as conservative fallback.
            return ticks;
        }

        std::string NodeLabel(const KomaEngine::AnimationTrack& t)
        {
            if (!t.NodeName.empty()) return t.NodeName;
            return "NodeIndex:" + std::to_string(t.NodeIndex);
        }

        bool SameTime(double a, double b) { return std::abs(a - b) <= kTimeEps; }

        template<typename KeyT, typename VecT>
        bool FindKeyAtTime(const std::vector<KeyT>& keys, double t, VecT& out)
        {
            // keys assumed sorted by time
            for (const auto& k : keys) {
                if (SameTime(k.Time, t)) { out = k.Value; return true; }
                if (k.Time > t + kTimeEps) break;
            }
            return false;
        }
    }

    MotionIOResult<GlbMotionImportResult> ImportGlbAnimationClip(
        const KomaEngine::AnimationClip& sourceClip,
        const GlbMotionImportOptions& options)
    {
        GlbMotionImportResult out;
        out.Clip.Name = sourceClip.Name.empty() ? "glb_clip" : sourceClip.Name;
        out.Clip.Capabilities.HasTimestamps = true;
        out.Clip.Capabilities.HasConfidence = false;
        if (options.SetGltfCoordinateMetadata)
        {
            out.Clip.Coordinates = EngineMotionCoordinateConvention();
            out.Clip.Units = EngineMotionUnitConvention();
            out.Clip.Capabilities.HasCoordinateMetadata = true;
            out.Clip.Capabilities.HasUnitMetadata = true;
            out.Warnings.push_back("GLB/glTF coordinate metadata set as format-confirmed (RH, +Y up, +Z asset front, meters) assuming Assimp preserved glTF convention. Note: camera view forward is -Z, which is different from asset front.");
        }
        else
        {
            out.Clip.Capabilities.HasCoordinateMetadata = false;
            out.Clip.Capabilities.HasUnitMetadata = false;
        }

        if (sourceClip.Tracks.empty()) {
            return MotionIOResult<GlbMotionImportResult>::Failure(MotionIOErrorCode::ImportFailed, "Animation clip has no tracks", out.Clip.Name);
        }

        const double tps = sourceClip.TicksPerSecond;
        bool tpsFallback = !(tps > 0.0 && std::isfinite(tps));
        if (tpsFallback)
            out.Warnings.push_back("AnimationClip.TicksPerSecond is zero/invalid; treating key times as seconds.");

        // Determine which tracks are relevant (root or mapped)
        struct TrackRef { size_t Index; bool IsRoot; bool IsMapped; MotionJointId JointId; };
        std::vector<TrackRef> refs;
        for (size_t i = 0; i < sourceClip.Tracks.size(); ++i) {
            const auto& t = sourceClip.Tracks[i];
            bool hasKeys = !t.PositionKeys.empty() || !t.RotationKeys.empty() || !t.ScaleKeys.empty();
            bool isRoot = false;
            if (options.RootNodeIndex.has_value()) isRoot = (t.NodeIndex == *options.RootNodeIndex);
            else if (options.RootNodeName.has_value() && !t.NodeName.empty()) isRoot = (t.NodeName == *options.RootNodeName);

            bool isMapped = false;
            MotionJointId jid{};
            auto mapIdx = options.NodeIndexToJointId.find(t.NodeIndex);
            if (mapIdx != options.NodeIndexToJointId.end()) { isMapped = true; jid = mapIdx->second; }
            else {
                auto mapIt = options.NodeNameToJointId.find(t.NodeName);
                if (mapIt != options.NodeNameToJointId.end()) { isMapped = true; jid = mapIt->second; }
            }

            if (isRoot || isMapped) {
                refs.push_back({i, isRoot, isMapped, jid});
                ++out.ImportedTrackCount;
            } else if (hasKeys) {
                out.UnmappedNodes.push_back(NodeLabel(t));
                ++out.SkippedTrackCount;
            }
        }

        if (!out.UnmappedNodes.empty()) {
            std::ostringstream ss;
            ss << "Animated nodes without explicit mapping (not represented in MotionClip joints): ";
            for (size_t i=0;i<out.UnmappedNodes.size();++i) { if(i) ss << ", "; ss << out.UnmappedNodes[i]; }
            out.Warnings.push_back(ss.str());
        }
        if (refs.empty()) {
            out.Warnings.push_back("No tracks mapped to MotionClip (no explicit joint mapping/root configured).");
        }

        // Build union timeline (seconds) from relevant tracks
        std::vector<double> times;
        times.reserve(256);
        for (const auto& r : refs) {
            const auto& t = sourceClip.Tracks[r.Index];
            for (const auto& k : t.PositionKeys) { double s=TicksToSeconds(k.Time,tps); if (std::isfinite(s)) times.push_back(s); }
            for (const auto& k : t.RotationKeys) { double s=TicksToSeconds(k.Time,tps); if (std::isfinite(s)) times.push_back(s); }
            for (const auto& k : t.ScaleKeys)    { double s=TicksToSeconds(k.Time,tps); if (std::isfinite(s)) times.push_back(s); }
        }
        std::sort(times.begin(), times.end());
        std::vector<double> uniq;
        for (double t : times) {
            if (uniq.empty() || (t - uniq.back()) > kTimeEps) uniq.push_back(t);
            else if (t > uniq.back()) uniq.back() = t; // keep later within eps? no, keep stable
        }
        // ensure strictly increasing
        for (size_t i=1;i<uniq.size();++i) {
            if (!(uniq[i] > uniq[i-1])) uniq[i] = std::nextafter(uniq[i-1], std::numeric_limits<double>::infinity());
        }

        bool hasJointPos=false, hasJointRot=false, hasRootPos=false, hasRootRot=false;
        out.Clip.Frames.reserve(uniq.size());

        for (double ts : uniq) {
            MotionFrame f;
            f.TimestampSeconds = ts;
            for (const auto& r : refs) {
                const auto& tr = sourceClip.Tracks[r.Index];
                glm::vec3 pos{}; glm::quat rot{};
                bool hasP = FindKeyAtTime(tr.PositionKeys, ts, pos);
                bool hasR = FindKeyAtTime(tr.RotationKeys, ts, rot);
                // Scale keys are not representable in MotionClip; warn once
                (void)tr.ScaleKeys;

                if (r.IsRoot) {
                    MotionRootSample rs;
                    if (hasP) { rs.Position = pos; hasRootPos = true; }
                    if (hasR) { rs.Rotation = rot; hasRootRot = true; }
                    if (rs.HasAnyData()) f.Root = rs;
                }
                if (r.IsMapped) {
                    MotionJointSample js;
                    js.Joint = r.JointId;
                    if (hasP) { js.Position = pos; hasJointPos = true; }
                    if (hasR) { js.Rotation = rot; hasJointRot = true; }
                    if (js.HasAnyData()) f.Joints.push_back(std::move(js));
                }
            }
            out.Clip.Frames.push_back(std::move(f));
        }

        // Warn about scale
        bool anyScale=false;
        for (const auto& r : refs) if (!sourceClip.Tracks[r.Index].ScaleKeys.empty()) anyScale=true;
        if (anyScale) out.Warnings.push_back("Scale keys present in source AnimationClip; MotionClip has no scale field, scale was not imported.");

        out.Clip.Capabilities.HasJointPositions = hasJointPos;
        out.Clip.Capabilities.HasJointRotations = hasJointRot;
        out.Clip.Capabilities.HasRootPosition = hasRootPos;
        out.Clip.Capabilities.HasRootRotation = hasRootRot;

        if (options.Normalization.has_value()) {
            auto nr = NormalizeMotionClip(out.Clip, *options.Normalization);
            if (!nr.Ok()) return MotionIOResult<GlbMotionImportResult>::Failure(nr.Error.Code, nr.Error.Message, nr.Error.Context);
            for (auto& w : nr.Value.Warnings) out.Warnings.push_back(std::move(w));
            out.Clip = std::move(nr.Value.Clip);
        }

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) {
            std::string msg = "Converted MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return MotionIOResult<GlbMotionImportResult>::Failure(MotionIOErrorCode::InvalidMotionClip, msg, out.Clip.Name);
        }

        return MotionIOResult<GlbMotionImportResult>::Success(std::move(out));
    }
}
