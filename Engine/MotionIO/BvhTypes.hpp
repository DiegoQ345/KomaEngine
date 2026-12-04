#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    enum class BvhChannelType : std::uint8_t
    {
        Xposition,
        Yposition,
        Zposition,
        Xrotation,
        Yrotation,
        Zrotation
    };

    inline bool IsPositionChannel(BvhChannelType c)
    {
        return c == BvhChannelType::Xposition || c == BvhChannelType::Yposition || c == BvhChannelType::Zposition;
    }

    inline bool IsRotationChannel(BvhChannelType c)
    {
        return c == BvhChannelType::Xrotation || c == BvhChannelType::Yrotation || c == BvhChannelType::Zrotation;
    }

    inline char ChannelAxis(BvhChannelType c)
    {
        switch (c) {
        case BvhChannelType::Xposition: case BvhChannelType::Xrotation: return 'X';
        case BvhChannelType::Yposition: case BvhChannelType::Yrotation: return 'Y';
        case BvhChannelType::Zposition: case BvhChannelType::Zrotation: return 'Z';
        }
        return '?';
    }

    struct BvhNode
    {
        std::string Name;
        int ParentIndex = -1; // -1 for root
        std::vector<int> ChildIndices;
        float OffsetX = 0.0f;
        float OffsetY = 0.0f;
        float OffsetZ = 0.0f;
        std::vector<BvhChannelType> Channels; // in declared order
        bool IsEndSite = false;
        int ChannelOffset = -1; // index into flat frame channel array, -1 if no channels
    };

    struct BvhClip
    {
        std::vector<BvhNode> Nodes;
        int RootIndex = -1;
        std::vector<float> FrameData; // [frames * channelCount]
        std::uint32_t FrameCount = 0;
        std::uint32_t ChannelCount = 0; // total channels across all nodes
        double FrameTime = 0.0; // seconds
        std::string SourcePath;
    };
}
