#include "BvhImport.hpp"
#include "BvhParser.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <sstream>

namespace KomaEngine::MotionIO
{
    using namespace KomaEngine::Animation;

    namespace
    {
        constexpr double kPi = 3.14159265358979323846;

        glm::mat3 AxisRotationMat(char axis, double radians)
        {
            float c = static_cast<float>(std::cos(radians));
            float s = static_cast<float>(std::sin(radians));
            switch (axis) {
            case 'X': // Rx
                return glm::mat3(
                    1, 0, 0,
                    0, c, s,
                    0, -s, c
                );
            case 'Y': // Ry
                return glm::mat3(
                    c, 0, -s,
                    0, 1, 0,
                    s, 0, c
                );
            case 'Z': // Rz
                return glm::mat3(
                    c, s, 0,
                    -s, c, 0,
                    0, 0, 1
                );
            default:
                return glm::mat3(1.0f);
            }
        }
    }

    double BvhDegreesToRadians(double degrees)
    {
        return degrees * (kPi / 180.0);
    }

    glm::mat3 BvhEulerToMat3(const std::vector<BvhChannelType>& channels, const float* channelValues, size_t channelCount)
    {
        glm::mat3 m(1.0f);
        // Compose in declared order: M = R1 * R2 * R3 ...
        for (size_t i = 0; i < channels.size() && i < channelCount; ++i) {
            if (!IsRotationChannel(channels[i])) continue;
            char axis = ChannelAxis(channels[i]);
            double rad = BvhDegreesToRadians(static_cast<double>(channelValues[i]));
            m = m * AxisRotationMat(axis, rad);
        }
        return m;
    }

    glm::quat BvhEulerToQuat(const std::vector<BvhChannelType>& channels, const float* channelValues, size_t channelCount)
    {
        glm::mat3 m = BvhEulerToMat3(channels, channelValues, channelCount);
        glm::quat q = glm::quat_cast(m);
        if (glm::length(q) > 0.0f) q = glm::normalize(q);
        return q;
    }

    MotionIOResult<BvhImportResult> ImportBvhClip(const BvhClip& clip, const BvhImportOptions& options)
    {
        if (clip.RootIndex < 0 || clip.RootIndex >= static_cast<int>(clip.Nodes.size()))
            return MotionIOResult<BvhImportResult>::Failure(MotionIOErrorCode::ImportFailed, "BVH clip has no valid root", clip.SourcePath);
        if (clip.FrameTime <= 0.0 || !std::isfinite(clip.FrameTime))
            return MotionIOResult<BvhImportResult>::Failure(MotionIOErrorCode::ImportFailed, "BVH FrameTime must be positive and finite", clip.SourcePath);

        BvhImportResult out;
        out.Source = clip;
        out.Clip.Name = clip.SourcePath.empty() ? "bvh_clip" : clip.SourcePath;
        out.Clip.Capabilities.HasTimestamps = clip.FrameCount > 0;
        out.Clip.Capabilities.HasJointPositions = false;
        out.Clip.Capabilities.HasJointRotations = false;
        out.Clip.Capabilities.HasRootPosition = false;
        out.Clip.Capabilities.HasRootRotation = false;
        out.Clip.Capabilities.HasConfidence = false;
        out.Clip.Capabilities.HasCoordinateMetadata = false; // BVH convention not mapped to engine axes explicitly
        out.Clip.Capabilities.HasUnitMetadata = false;

        // Determine capabilities from channels
        bool anyPos=false, anyRot=false, rootPos=false, rootRot=false;
        for (const auto& n : clip.Nodes) {
            for (auto ch : n.Channels) {
                if (IsPositionChannel(ch)) { anyPos = true; if (clip.RootIndex >= 0 && &n == &clip.Nodes[clip.RootIndex]) rootPos = true; }
                if (IsRotationChannel(ch)) { anyRot = true; if (clip.RootIndex >= 0 && &n == &clip.Nodes[clip.RootIndex]) rootRot = true; }
            }
        }
        out.Clip.Capabilities.HasJointPositions = anyPos; // may include root pos channels; we keep capability honest
        out.Clip.Capabilities.HasJointRotations = anyRot;
        out.Clip.Capabilities.HasRootPosition = rootPos;
        out.Clip.Capabilities.HasRootRotation = rootRot;

        out.Clip.Frames.reserve(clip.FrameCount);
        for (uint32_t fi = 0; fi < clip.FrameCount; ++fi) {
            MotionFrame f;
            f.TimestampSeconds = static_cast<double>(fi) * clip.FrameTime;
            const float* frameBase = clip.FrameData.data() + static_cast<size_t>(fi) * clip.ChannelCount;

            // Root motion
            if (options.ImportRootMotion && clip.RootIndex >= 0) {
                const BvhNode& root = clip.Nodes[clip.RootIndex];
                if (root.ChannelOffset >= 0 && !root.Channels.empty()) {
                    MotionRootSample rs;
                    bool hasRP=false, hasRR=false;
                    glm::vec3 pos(0.0f);
                    for (size_t ci = 0; ci < root.Channels.size(); ++ci) {
                        float v = frameBase[root.ChannelOffset + static_cast<int>(ci)];
                        switch (root.Channels[ci]) {
                        case BvhChannelType::Xposition: pos.x = v; hasRP = true; break;
                        case BvhChannelType::Yposition: pos.y = v; hasRP = true; break;
                        case BvhChannelType::Zposition: pos.z = v; hasRP = true; break;
                        default: break;
                        }
                    }
                    bool hasAnyRot = false;
                    for (auto ch : root.Channels) if (IsRotationChannel(ch)) { hasAnyRot = true; break; }
                    if (hasAnyRot) {
                        rs.Rotation = BvhEulerToQuat(root.Channels, frameBase + root.ChannelOffset, root.Channels.size());
                        hasRR = true;
                    }
                    if (hasRP) rs.Position = pos;
                    if (hasRP || hasRR) f.Root = rs;
                    (void)hasRR;
                }
            }

            // Mapped joints
            for (size_t ni = 0; ni < clip.Nodes.size(); ++ni) {
                const BvhNode& n = clip.Nodes[ni];
                if (n.IsEndSite) continue;
                if (n.ChannelOffset < 0 || n.Channels.empty()) continue;
                auto it = options.JointNameToId.find(n.Name);
                if (it == options.JointNameToId.end()) continue;

                MotionJointSample js;
                js.Joint = it->second;
                bool hasRP=false, hasRR=false;
                glm::vec3 pos(0.0f);
                for (size_t ci = 0; ci < n.Channels.size(); ++ci) {
                    float v = frameBase[n.ChannelOffset + static_cast<int>(ci)];
                    switch (n.Channels[ci]) {
                    case BvhChannelType::Xposition: pos.x = v; hasRP = true; break;
                    case BvhChannelType::Yposition: pos.y = v; hasRP = true; break;
                    case BvhChannelType::Zposition: pos.z = v; hasRP = true; break;
                    default: break;
                    }
                }
                bool hasAnyRot = false;
                for (auto ch : n.Channels) if (IsRotationChannel(ch)) { hasAnyRot = true; break; }
                if (hasAnyRot) { js.Rotation = BvhEulerToQuat(n.Channels, frameBase + n.ChannelOffset, n.Channels.size()); hasRR = true; }
                if (hasRP) js.Position = pos;
                if (js.HasAnyData()) f.Joints.push_back(std::move(js));
                (void)hasRR;
            }

            out.Clip.Frames.push_back(std::move(f));
        }

        // Unmapped nodes report
        for (const auto& n : clip.Nodes) {
            if (n.IsEndSite) continue;
            if (n.Channels.empty()) continue;
            if (options.JointNameToId.find(n.Name) == options.JointNameToId.end()) {
                // Root is represented in MotionClip.Root, not as semantic joint; report separately
                if (static_cast<int>(&n - clip.Nodes.data()) == clip.RootIndex) {
                    out.Warnings.push_back("BVH root '" + n.Name + "' represented as MotionClip.Root (not a semantic joint mapping); original channels preserved in BvhClip.");
                } else {
                    out.UnmappedNodes.push_back(n.Name);
                }
            }
        }
        if (!out.UnmappedNodes.empty()) {
            std::ostringstream ss;
            ss << "BVH nodes not mapped to SemanticRoleKey and not represented as MotionClip joints: ";
            for (size_t i=0;i<out.UnmappedNodes.size();++i) { if(i) ss << ", "; ss << out.UnmappedNodes[i]; }
            out.Warnings.push_back(ss.str());
        }
        if (clip.Nodes.size() > 0) {
            bool hasEnd=false; for (auto& n: clip.Nodes) if (n.IsEndSite) hasEnd=true;
            if (hasEnd) out.Warnings.push_back("BVH End Site nodes preserved in intermediate BvhClip; MotionClip has no End Site representation.");
        }
        out.Warnings.push_back("BVH hierarchy/offsets/channel order preserved in intermediate BvhClip; MotionClip is a partial semantic projection.");

        // Capability coherence: if no joints mapped but anyRot/anyPos from BVH, MotionClip itself may lack joint samples.
        bool clipHasJointPos=false, clipHasJointRot=false;
        for (const auto& f : out.Clip.Frames) for (const auto& j : f.Joints) { if (j.Position.has_value()) clipHasJointPos=true; if (j.Rotation.has_value()) clipHasJointRot=true; }
        out.Clip.Capabilities.HasJointPositions = clipHasJointPos;
        out.Clip.Capabilities.HasJointRotations = clipHasJointRot;
        bool clipHasRootPos=false, clipHasRootRot=false;
        for (const auto& f : out.Clip.Frames) if (f.Root.has_value()) { if (f.Root->Position.has_value()) clipHasRootPos=true; if (f.Root->Rotation.has_value()) clipHasRootRot=true; }
        out.Clip.Capabilities.HasRootPosition = clipHasRootPos;
        out.Clip.Capabilities.HasRootRotation = clipHasRootRot;

        if (options.Normalization.has_value()) {
            auto nr = NormalizeMotionClip(out.Clip, *options.Normalization);
            if (!nr.Ok()) return MotionIOResult<BvhImportResult>::Failure(nr.Error.Code, nr.Error.Message, nr.Error.Context);
            for (auto& w : nr.Value.Warnings) out.Warnings.push_back(std::move(w));
            out.Clip = std::move(nr.Value.Clip);
        }

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) {
            std::string msg = "Converted MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return MotionIOResult<BvhImportResult>::Failure(MotionIOErrorCode::InvalidMotionClip, msg, clip.SourcePath);
        }

        return MotionIOResult<BvhImportResult>::Success(std::move(out));
    }

    MotionIOResult<BvhImportResult> ImportBvhFile(const std::string& path, const BvhImportOptions& options)
    {
        auto parsed = ParseBvhFile(path);
        if (!parsed.Ok()) return MotionIOResult<BvhImportResult>::Failure(parsed.Error.Code, parsed.Error.Message, parsed.Error.Context);
        return ImportBvhClip(parsed.Value, options);
    }
}
