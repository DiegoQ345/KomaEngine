#pragma once

#include "Animation/MotionClip.hpp"
#include "Renderer/OpenGL/DebugLineRenderer.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace KomaEngine
{
    struct MotionClipDebugDrawOptions
    {
        float JointMarkerSize = 0.03f;
        glm::vec3 JointColor{1.0f, 0.85f, 0.1f};
        glm::vec3 RootColor{1.0f, 0.2f, 0.2f};
        glm::vec3 BoneColor{0.6f, 0.6f, 0.65f};
        glm::vec3 AxisX{1.0f,0.0f,0.0f};
        glm::vec3 AxisY{0.0f,1.0f,0.0f};
        glm::vec3 AxisZ{0.0f,0.0f,1.0f};
        float AxisLength = 0.05f;
        bool ShowAxes = true;
        bool ShowRoot = true;
    };

    // Draws MotionClip joints as markers. Hierarchy connections must be provided explicitly
    // (MotionClip does not carry hierarchy). When no connections are provided, only points are drawn.
    inline void BuildMotionClipDebugLines(
        DebugLineRenderer& lines,
        const Animation::MotionClip& clip,
        std::size_t frameIndex,
        const glm::mat4& worldTransform,
        const MotionClipDebugDrawOptions& opt = {},
        const std::vector<std::pair<std::size_t, std::size_t>>& jointConnectionsByFrameJointIndex = {})
    {
        lines.Begin();
        if (clip.Frames.empty() || frameIndex >= clip.Frames.size()) { lines.End(); return; }
        const auto& frame = clip.Frames[frameIndex];
        auto addMarker = [&](const glm::vec3& p, const glm::vec3& c, float s){
            glm::vec3 wp = glm::vec3(worldTransform * glm::vec4(p, 1.0f));
            lines.AddLine(wp-glm::vec3(s,0,0), wp+glm::vec3(s,0,0), c);
            lines.AddLine(wp-glm::vec3(0,s,0), wp+glm::vec3(0,s,0), c);
            lines.AddLine(wp-glm::vec3(0,0,s), wp+glm::vec3(0,0,s), c);
        };
        for (const auto& j : frame.Joints) {
            if (j.Position.has_value()) addMarker(*j.Position, opt.JointColor, opt.JointMarkerSize);
        }
        if (opt.ShowRoot && frame.Root.has_value() && frame.Root->Position.has_value()) {
            addMarker(*frame.Root->Position, opt.RootColor, opt.JointMarkerSize * 1.5f);
        }
        // connections: indices refer to joints in frame.Joints
        for (const auto& [a,b] : jointConnectionsByFrameJointIndex) {
            if (a >= frame.Joints.size() || b >= frame.Joints.size()) continue;
            const auto& ja = frame.Joints[a]; const auto& jb = frame.Joints[b];
            if (!ja.Position.has_value() || !jb.Position.has_value()) continue;
            glm::vec3 wa = glm::vec3(worldTransform * glm::vec4(*ja.Position, 1.0f));
            glm::vec3 wb = glm::vec3(worldTransform * glm::vec4(*jb.Position, 1.0f));
            lines.AddLine(wa, wb, opt.BoneColor);
        }
        if (opt.ShowAxes) {
            glm::vec3 o = glm::vec3(worldTransform[3]);
            // draw world axes at origin of clip
            glm::vec3 wx = glm::normalize(glm::vec3(worldTransform[0])) * opt.AxisLength;
            glm::vec3 wy = glm::normalize(glm::vec3(worldTransform[1])) * opt.AxisLength;
            glm::vec3 wz = glm::normalize(glm::vec3(worldTransform[2])) * opt.AxisLength;
            lines.AddLine(o, o+wx, opt.AxisX);
            lines.AddLine(o, o+wy, opt.AxisY);
            lines.AddLine(o, o+wz, opt.AxisZ);
        }
        lines.End();
    }
}
