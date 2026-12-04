#include "BvhParser.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string_view>

namespace KomaEngine::MotionIO
{
    namespace
    {
        struct Cursor
        {
            std::string_view Text;
            size_t Pos = 0;
            size_t Line = 1;
            std::string Source;

            bool Eof() const { return Pos >= Text.size(); }
            char Peek() const { return Eof() ? '\0' : Text[Pos]; }
            char Get()
            {
                if (Eof()) return '\0';
                char c = Text[Pos++];
                if (c == '\n') ++Line;
                return c;
            }
            void SkipWs()
            {
                while (!Eof()) {
                    char c = Peek();
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { Get(); }
                    else break;
                }
            }
            // Skip spaces/tabs only (not newlines)
            void SkipLineWs()
            {
                while (!Eof()) {
                    char c = Peek();
                    if (c == ' ' || c == '\t' || c == '\r') { Get(); }
                    else break;
                }
            }
            std::string ReadToken()
            {
                SkipLineWs();
                if (Eof()) return {};
                // token until whitespace
                size_t start = Pos;
                while (!Eof()) {
                    char c = Peek();
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') break;
                    Get();
                }
                return std::string(Text.substr(start, Pos - start));
            }
            bool ConsumeNewlineOrEof()
            {
                SkipLineWs();
                if (Eof()) return true;
                if (Peek() == '\n') { Get(); return true; }
                if (Peek() == '\r') { Get(); if (!Eof() && Peek() == '\n') Get(); return true; }
                return false;
            }
            std::string ReadLine()
            {
                size_t start = Pos;
                while (!Eof() && Peek() != '\n' && Peek() != '\r') Get();
                std::string line(Text.substr(start, Pos - start));
                ConsumeNewlineOrEof();
                return line;
            }
        };

        template<typename T>
        MotionIOResult<T> Err(Cursor& c, MotionIOErrorCode code, const std::string& msg)
        {
            return MotionIOResult<T>::Failure(code, msg, c.Source + ":" + std::to_string(c.Line));
        }

        MotionIOResult<bool> ParseFloatToken(Cursor& c, float& out)
        {
            std::string tok = c.ReadToken();
            if (tok.empty()) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected float value", c.Source + ":" + std::to_string(c.Line));
            try {
                size_t idx = 0;
                double v = std::stod(tok, &idx);
                if (idx != tok.size()) throw std::invalid_argument("trailing");
                if (!std::isfinite(v)) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Non-finite float value: " + tok, c.Source + ":" + std::to_string(c.Line));
                out = static_cast<float>(v);
                return MotionIOResult<bool>::Success(true);
            } catch (...) {
                return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Invalid float value: " + tok, c.Source + ":" + std::to_string(c.Line));
            }
        }

        MotionIOResult<bool> ParseDoubleToken(Cursor& c, double& out)
        {
            std::string tok = c.ReadToken();
            if (tok.empty()) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected numeric value", c.Source + ":" + std::to_string(c.Line));
            try {
                size_t idx = 0;
                double v = std::stod(tok, &idx);
                if (idx != tok.size()) throw std::invalid_argument("trailing");
                if (!std::isfinite(v)) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Non-finite numeric value: " + tok, c.Source + ":" + std::to_string(c.Line));
                out = v;
                return MotionIOResult<bool>::Success(true);
            } catch (...) {
                return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Invalid numeric value: " + tok, c.Source + ":" + std::to_string(c.Line));
            }
        }

        MotionIOResult<bool> ParseIntToken(Cursor& c, int& out)
        {
            std::string tok = c.ReadToken();
            if (tok.empty()) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected integer value", c.Source + ":" + std::to_string(c.Line));
            try {
                size_t idx = 0;
                long v = std::stol(tok, &idx);
                if (idx != tok.size()) throw std::invalid_argument("trailing");
                out = static_cast<int>(v);
                return MotionIOResult<bool>::Success(true);
            } catch (...) {
                return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Invalid integer value: " + tok, c.Source + ":" + std::to_string(c.Line));
            }
        }

        MotionIOResult<BvhChannelType> ParseChannel(Cursor& c)
        {
            std::string tok = c.ReadToken();
            if (tok == "Xposition") return MotionIOResult<BvhChannelType>::Success(BvhChannelType::Xposition);
            if (tok == "Yposition") return MotionIOResult<BvhChannelType>::Success(BvhChannelType::Yposition);
            if (tok == "Zposition") return MotionIOResult<BvhChannelType>::Success(BvhChannelType::Zposition);
            if (tok == "Xrotation") return MotionIOResult<BvhChannelType>::Success(BvhChannelType::Xrotation);
            if (tok == "Yrotation") return MotionIOResult<BvhChannelType>::Success(BvhChannelType::Yrotation);
            if (tok == "Zrotation") return MotionIOResult<BvhChannelType>::Success(BvhChannelType::Zrotation);
            return MotionIOResult<BvhChannelType>::Failure(MotionIOErrorCode::ImportFailed, "Unknown BVH channel: " + tok, c.Source + ":" + std::to_string(c.Line));
        }

        MotionIOResult<bool> ExpectToken(Cursor& c, const std::string& expected)
        {
            std::string tok = c.ReadToken();
            if (tok != expected)
                return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected '" + expected + "', got '" + tok + "'", c.Source + ":" + std::to_string(c.Line));
            return MotionIOResult<bool>::Success(true);
        }

        MotionIOResult<bool> ParseNode(Cursor& c, BvhClip& clip, int parentIndex, bool isRoot);

        MotionIOResult<bool> ParseEndSite(Cursor& c, BvhClip& clip, int parentIndex)
        {
            c.SkipWs();
            auto lb = ExpectToken(c, "{");
            if (!lb.Ok()) return lb;
            c.ConsumeNewlineOrEof();

            BvhNode node;
            node.Name = "End Site";
            node.ParentIndex = parentIndex;
            node.IsEndSite = true;
            int myIndex = static_cast<int>(clip.Nodes.size());
            clip.Nodes.push_back(node);
            if (parentIndex >= 0) clip.Nodes[parentIndex].ChildIndices.push_back(myIndex);

            bool gotOffset = false;
            while (!c.Eof()) {
                c.SkipWs();
                std::string tok = c.ReadToken();
                if (tok == "OFFSET") {
                    float x,y,z;
                    auto rx = ParseFloatToken(c,x); if(!rx.Ok()) return rx;
                    auto ry = ParseFloatToken(c,y); if(!ry.Ok()) return ry;
                    auto rz = ParseFloatToken(c,z); if(!rz.Ok()) return rz;
                    clip.Nodes[myIndex].OffsetX=x; clip.Nodes[myIndex].OffsetY=y; clip.Nodes[myIndex].OffsetZ=z;
                    gotOffset = true;
                    c.ConsumeNewlineOrEof();
                } else if (tok == "}") {
                    c.ConsumeNewlineOrEof();
                    if (!gotOffset) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "End Site missing OFFSET", c.Source + ":" + std::to_string(c.Line));
                    return MotionIOResult<bool>::Success(true);
                } else if (tok.empty()) {
                    break;
                } else {
                    return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Unexpected token in End Site: " + tok, c.Source + ":" + std::to_string(c.Line));
                }
            }
            return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Unterminated End Site", c.Source);
        }

        MotionIOResult<bool> ParseNode(Cursor& c, BvhClip& clip, int parentIndex, bool isRoot)
        {
            c.SkipWs();
            std::string kw = c.ReadToken();
            if (isRoot) {
                if (kw != "ROOT") return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected ROOT, got '" + kw + "'", c.Source + ":" + std::to_string(c.Line));
            } else {
                if (kw != "JOINT") return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected JOINT, got '" + kw + "'", c.Source + ":" + std::to_string(c.Line));
            }
            std::string name = c.ReadToken();
            if (name.empty()) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Missing node name", c.Source + ":" + std::to_string(c.Line));
            c.ConsumeNewlineOrEof();
            c.SkipWs();
            auto lb = ExpectToken(c, "{");
            if (!lb.Ok()) return lb;
            c.ConsumeNewlineOrEof();

            BvhNode node;
            node.Name = name;
            node.ParentIndex = parentIndex;
            node.IsEndSite = false;
            int myIndex = static_cast<int>(clip.Nodes.size());
            clip.Nodes.push_back(node);
            if (parentIndex >= 0) clip.Nodes[parentIndex].ChildIndices.push_back(myIndex);
            if (isRoot) clip.RootIndex = myIndex;

            bool gotOffset = false;
            bool gotChannels = false;
            while (!c.Eof()) {
                c.SkipWs();
                // Peek next token without consuming for branching
                size_t savePos = c.Pos; size_t saveLine = c.Line;
                std::string tok = c.ReadToken();
                if (tok == "OFFSET") {
                    float x,y,z;
                    auto rx = ParseFloatToken(c,x); if(!rx.Ok()) return rx;
                    auto ry = ParseFloatToken(c,y); if(!ry.Ok()) return ry;
                    auto rz = ParseFloatToken(c,z); if(!rz.Ok()) return rz;
                    clip.Nodes[myIndex].OffsetX=x; clip.Nodes[myIndex].OffsetY=y; clip.Nodes[myIndex].OffsetZ=z;
                    gotOffset = true;
                    c.ConsumeNewlineOrEof();
                } else if (tok == "CHANNELS") {
                    int n = 0;
                    auto rn = ParseIntToken(c,n); if(!rn.Ok()) return rn;
                    if (n <= 0 || n > 6) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Invalid CHANNELS count: " + std::to_string(n), c.Source + ":" + std::to_string(c.Line));
                    clip.Nodes[myIndex].Channels.clear();
                    for (int i=0;i<n;++i) {
                        auto ch = ParseChannel(c);
                        if (!ch.Ok()) return MotionIOResult<bool>::Failure(ch.Error.Code, ch.Error.Message, ch.Error.Context);
                        clip.Nodes[myIndex].Channels.push_back(ch.Value);
                    }
                    gotChannels = true;
                    c.ConsumeNewlineOrEof();
                } else if (tok == "JOINT") {
                    c.Pos = savePos; c.Line = saveLine;
                    auto child = ParseNode(c, clip, myIndex, false);
                    if (!child.Ok()) return child;
                } else if (tok == "End") {
                    // "End Site"
                    std::string tok2 = c.ReadToken();
                    if (tok2 != "Site") return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Expected 'End Site', got 'End " + tok2 + "'", c.Source + ":" + std::to_string(c.Line));
                    c.ConsumeNewlineOrEof();
                    auto es = ParseEndSite(c, clip, myIndex);
                    if (!es.Ok()) return es;
                } else if (tok == "}") {
                    c.ConsumeNewlineOrEof();
                    if (!gotOffset) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Node missing OFFSET: " + clip.Nodes[myIndex].Name, c.Source + ":" + std::to_string(c.Line));
                    if (!gotChannels) return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Node missing CHANNELS: " + clip.Nodes[myIndex].Name, c.Source + ":" + std::to_string(c.Line));
                    return MotionIOResult<bool>::Success(true);
                } else if (tok.empty()) {
                    break;
                } else {
                    return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Unexpected token in node '" + clip.Nodes[myIndex].Name + "': " + tok, c.Source + ":" + std::to_string(c.Line));
                }
            }
            return MotionIOResult<bool>::Failure(MotionIOErrorCode::ImportFailed, "Unterminated node: " + clip.Nodes[myIndex].Name, c.Source);
        }
    }

    MotionIOResult<BvhClip> ParseBvhFromString(const std::string& text, const std::string& sourceName)
    {
        Cursor c;
        c.Text = text;
        c.Pos = 0;
        c.Line = 1;
        c.Source = sourceName;

        BvhClip clip;
        clip.SourcePath = sourceName;

        c.SkipWs();
        auto h = ExpectToken(c, "HIERARCHY");
        if (!h.Ok()) return MotionIOResult<BvhClip>::Failure(h.Error.Code, h.Error.Message, h.Error.Context);
        c.ConsumeNewlineOrEof();

        auto root = ParseNode(c, clip, -1, true);
        if (!root.Ok()) return MotionIOResult<BvhClip>::Failure(root.Error.Code, root.Error.Message, root.Error.Context);

        // Assign channel offsets
        uint32_t totalChannels = 0;
        for (auto& n : clip.Nodes) {
            if (!n.Channels.empty()) {
                n.ChannelOffset = static_cast<int>(totalChannels);
                totalChannels += static_cast<uint32_t>(n.Channels.size());
            }
        }
        clip.ChannelCount = totalChannels;

        c.SkipWs();
        auto m = ExpectToken(c, "MOTION");
        if (!m.Ok()) return MotionIOResult<BvhClip>::Failure(m.Error.Code, m.Error.Message, m.Error.Context);
        c.ConsumeNewlineOrEof();

        c.SkipWs();
        auto fkw = ExpectToken(c, "Frames:");
        if (!fkw.Ok()) return MotionIOResult<BvhClip>::Failure(fkw.Error.Code, fkw.Error.Message, fkw.Error.Context);
        int frames = 0;
        auto rf = ParseIntToken(c, frames);
        if (!rf.Ok()) return MotionIOResult<BvhClip>::Failure(rf.Error.Code, rf.Error.Message, rf.Error.Context);
        if (frames < 0) return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Negative frame count", c.Source + ":" + std::to_string(c.Line));
        c.ConsumeNewlineOrEof();

        c.SkipWs();
        auto ftkw = ExpectToken(c, "Frame");
        if (!ftkw.Ok()) return MotionIOResult<BvhClip>::Failure(ftkw.Error.Code, ftkw.Error.Message, ftkw.Error.Context);
        auto timekw = ExpectToken(c, "Time:");
        if (!timekw.Ok()) return MotionIOResult<BvhClip>::Failure(timekw.Error.Code, timekw.Error.Message, timekw.Error.Context);
        double frameTime = 0.0;
        auto rft = ParseDoubleToken(c, frameTime);
        if (!rft.Ok()) return MotionIOResult<BvhClip>::Failure(rft.Error.Code, rft.Error.Message, rft.Error.Context);
        if (!(frameTime > 0.0) || !std::isfinite(frameTime))
            return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Frame Time must be positive and finite", c.Source + ":" + std::to_string(c.Line));
        c.ConsumeNewlineOrEof();

        clip.FrameCount = static_cast<uint32_t>(frames);
        clip.FrameTime = frameTime;
        clip.FrameData.clear();
        clip.FrameData.resize(static_cast<size_t>(frames) * static_cast<size_t>(totalChannels), 0.0f);

        for (int i = 0; i < frames; ++i) {
            c.SkipWs();
            if (c.Eof())
                return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Truncated BVH: missing frame " + std::to_string(i), c.Source + ":" + std::to_string(c.Line));
            for (uint32_t ch = 0; ch < totalChannels; ++ch) {
                c.SkipWs();
                if (c.Eof())
                    return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Truncated BVH frame " + std::to_string(i) + " at channel " + std::to_string(ch), c.Source + ":" + std::to_string(c.Line));
                // parse token; detect newline as premature end of frame line
                std::string tok = c.ReadToken();
                if (tok.empty())
                    return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Missing value in frame " + std::to_string(i) + " channel " + std::to_string(ch), c.Source + ":" + std::to_string(c.Line));
                try {
                    size_t idx = 0;
                    double v = std::stod(tok, &idx);
                    if (idx != tok.size()) throw std::invalid_argument("trailing");
                    if (!std::isfinite(v))
                        return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Non-finite value in frame " + std::to_string(i) + " channel " + std::to_string(ch), c.Source + ":" + std::to_string(c.Line));
                    clip.FrameData[static_cast<size_t>(i) * totalChannels + ch] = static_cast<float>(v);
                } catch (...) {
                    return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Invalid value '" + tok + "' in frame " + std::to_string(i) + " channel " + std::to_string(ch), c.Source + ":" + std::to_string(c.Line));
                }
            }
            // Consume optional end-of-line; values may be whitespace/newline separated across lines.
            c.ConsumeNewlineOrEof();
        }

        // Ensure no extra frame data remains (ignore trailing whitespace)
        c.SkipWs();
        if (!c.Eof()) {
            // allow nothing; any extra token is suspicious
            std::string extra = c.ReadToken();
            if (!extra.empty())
                return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Unexpected trailing data after motion frames: '" + extra + "'", c.Source + ":" + std::to_string(c.Line));
        }

        if (clip.RootIndex < 0)
            return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "BVH missing ROOT", c.Source);

        return MotionIOResult<BvhClip>::Success(std::move(clip));
    }

    MotionIOResult<BvhClip> ParseBvhFile(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return MotionIOResult<BvhClip>::Failure(MotionIOErrorCode::ImportFailed, "Cannot open BVH file", path);
        std::stringstream ss;
        ss << f.rdbuf();
        return ParseBvhFromString(ss.str(), path);
    }
}
