#include "MotionEdit.hpp"

#include "Animation/MotionValidation.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_set>

namespace KomaEngine::MotionIO
{
    using namespace KomaEngine::Animation;

    namespace
    {
        struct Sha256Ctx {
            std::array<uint32_t,8> h{};
            std::array<uint8_t,64> buf{};
            uint64_t total=0; size_t buflen=0;
        };
        inline uint32_t rotr(uint32_t x,uint32_t n){return (x>>n)|(x<<(32-n));}
        inline uint32_t Ch(uint32_t x,uint32_t y,uint32_t z){return (x&y)^(~x&z);}
        inline uint32_t Maj(uint32_t x,uint32_t y,uint32_t z){return (x&y)^(x&z)^(y&z);}
        inline uint32_t S0(uint32_t x){return rotr(x,2)^rotr(x,13)^rotr(x,22);}
        inline uint32_t S1(uint32_t x){return rotr(x,6)^rotr(x,11)^rotr(x,25);}
        inline uint32_t s0(uint32_t x){return rotr(x,7)^rotr(x,18)^(x>>3);}
        inline uint32_t s1(uint32_t x){return rotr(x,17)^rotr(x,19)^(x>>10);}
        const uint32_t K256[64]={
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
        };
        void sha256_init(Sha256Ctx& c){ c.h={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; c.total=0; c.buflen=0; }
        void sha256_transform(Sha256Ctx& c, const uint8_t* data){
            uint32_t w[64];
            for(int i=0;i<16;++i){ w[i]=(uint32_t)data[i*4]<<24|(uint32_t)data[i*4+1]<<16|(uint32_t)data[i*4+2]<<8|(uint32_t)data[i*4+3]; }
            for(int i=16;i<64;++i) w[i]=s1(w[i-2])+w[i-7]+s0(w[i-15])+w[i-16];
            uint32_t a=c.h[0],b=c.h[1],cc=c.h[2],d=c.h[3],e=c.h[4],f=c.h[5],g=c.h[6],hh=c.h[7];
            for(int i=0;i<64;++i){ uint32_t t1=hh+S1(e)+Ch(e,f,g)+K256[i]+w[i]; uint32_t t2=S0(a)+Maj(a,b,cc); hh=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2; }
            c.h[0]+=a; c.h[1]+=b; c.h[2]+=cc; c.h[3]+=d; c.h[4]+=e; c.h[5]+=f; c.h[6]+=g; c.h[7]+=hh;
        }
        void sha256_update(Sha256Ctx& c, const uint8_t* data, size_t len){
            c.total += len;
            while(len>0){ size_t n=std::min(len, 64-c.buflen); std::memcpy(c.buf.data()+c.buflen, data, n); c.buflen+=n; data+=n; len-=n; if(c.buflen==64){ sha256_transform(c,c.buf.data()); c.buflen=0; } }
        }
        std::string sha256_final(Sha256Ctx& c){
            uint64_t bits = c.total*8;
            c.buf[c.buflen++] = 0x80;
            if(c.buflen>56){ while(c.buflen<64) c.buf[c.buflen++]=0; sha256_transform(c,c.buf.data()); c.buflen=0; }
            while(c.buflen<56) c.buf[c.buflen++]=0;
            for(int i=7;i>=0;--i) c.buf[c.buflen++] = (uint8_t)((bits>>(i*8))&0xff);
            sha256_transform(c,c.buf.data());
            std::ostringstream oss; oss<<std::hex<<std::setfill('0');
            for(uint32_t v: c.h) oss<<std::setw(8)<<v;
            return oss.str();
        }

        glm::quat NormalizeSafe(const glm::quat& q, const glm::quat& fallback = glm::quat(1,0,0,0))
        {
            if (!IsFinite(q) || glm::length(q) <= 1e-8f) return fallback;
            glm::quat n = glm::normalize(q);
            if (n.w < 0.0f) n = -n;
            return n;
        }

        glm::mat3 ReflectionMatrix(const glm::vec3& nUnit)
        {
            // Householder reflection: R = I - 2*n*n^T, det = -1
            glm::mat3 m(1.0f);
            m[0][0] -= 2.0f*nUnit.x*nUnit.x; m[1][0] -= 2.0f*nUnit.y*nUnit.x; m[2][0] -= 2.0f*nUnit.z*nUnit.x;
            m[0][1] -= 2.0f*nUnit.x*nUnit.y; m[1][1] -= 2.0f*nUnit.y*nUnit.y; m[2][1] -= 2.0f*nUnit.z*nUnit.y;
            m[0][2] -= 2.0f*nUnit.x*nUnit.z; m[1][2] -= 2.0f*nUnit.y*nUnit.z; m[2][2] -= 2.0f*nUnit.z*nUnit.z;
            return m;
        }

        glm::vec3 ReflectPoint(const glm::vec3& p, const glm::vec3& nUnit, float d)
        {
            // plane dot(n,p)+d == 0
            float dist = glm::dot(nUnit, p) + d;
            return p - 2.0f * dist * nUnit;
        }

        glm::quat ReflectRotation(const glm::mat3& Rref, const glm::quat& q)
        {
            // For reflection/orientation: convert to matrix, apply R' = M * R * M (M^-1==M for reflection)
            glm::mat3 R = glm::mat3_cast(NormalizeSafe(q));
            glm::mat3 Rp = Rref * R * Rref;
            // Rp should be proper rotation (det +1) because det(M)*det(R)*det(M)=(-1)*(+1)*(-1)=+1
            glm::quat out = glm::quat_cast(Rp);
            return NormalizeSafe(out, NormalizeSafe(q));
        }

        std::string JointIdToString(const MotionJointId& id)
        {
            std::string side = (id.Lat==Rig::Laterality::Left?"L":id.Lat==Rig::Laterality::Right?"R":id.Lat==Rig::Laterality::Center?"C":"U");
            std::string s = std::string(id.Role.Key) + ":" + side;
            if (id.Index.has_value()) s += ":" + std::to_string(*id.Index);
            return s;
        }
    }

    std::string ComputeSha256File(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return {};
        Sha256Ctx ctx; sha256_init(ctx);
        std::array<uint8_t, 8192> buf{};
        while (f.good()) {
            f.read(reinterpret_cast<char*>(buf.data()), (std::streamsize)buf.size());
            std::streamsize n = f.gcount();
            if (n > 0) sha256_update(ctx, buf.data(), (size_t)n);
        }
        return sha256_final(ctx);
    }

    bool IsMotionEditLayerValid(const MotionEditLayer& layer, std::string* reason)
    {
        if (!layer.Source) { if (reason) *reason = "Source clip is null"; return false; }
        const auto& clip = *layer.Source;
        if (layer.Trim.Enabled) {
            if (layer.Trim.StartFrame > layer.Trim.EndFrameInclusive) { if (reason) *reason = "Trim start > end"; return false; }
            if (layer.Trim.EndFrameInclusive >= clip.Frames.size()) { if (reason) *reason = "Trim end out of range"; return false; }
        }
        for (size_t idx : layer.IgnoredFrames) {
            if (idx >= clip.Frames.size()) { if (reason) *reason = "Ignored frame out of range"; return false; }
        }
        if (layer.Mirror.Enabled) {
            float len = glm::length(layer.Mirror.PlaneNormal);
            if (!(len > 1e-6f) || !std::isfinite(len)) { if (reason) *reason = "Mirror plane normal invalid"; return false; }
        }
        if (reason) reason->clear();
        return true;
    }

    MotionIOResult<MotionClip> TrimMotionClip(const MotionClip& clip, std::size_t startFrame, std::size_t endFrameInclusive, bool rebaseTimestampsToZero)
    {
        if (clip.Frames.empty()) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidInput, "Cannot trim empty clip");
        if (startFrame > endFrameInclusive) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidInput, "Trim start > end");
        if (endFrameInclusive >= clip.Frames.size()) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidInput, "Trim range out of bounds");

        MotionClip out = clip;
        std::vector<MotionFrame> frames;
        frames.reserve(endFrameInclusive - startFrame + 1);
        const double baseTs = clip.Frames[startFrame].TimestampSeconds;
        for (size_t i=startFrame; i<=endFrameInclusive; ++i) {
            MotionFrame f = clip.Frames[i];
            if (rebaseTimestampsToZero) f.TimestampSeconds = f.TimestampSeconds - baseTs;
            frames.push_back(std::move(f));
        }
        out.Frames = std::move(frames);
        auto vr = ValidateMotionClip(out);
        if (vr.HasErrors()) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidMotionClip, "Trimmed clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);
        return MotionIOResult<MotionClip>::Success(std::move(out));
    }

    MotionIOResult<MotionClip> ApplyGlobalTransformToMotionClip(
        const MotionClip& clip,
        const glm::vec3& translationOffset,
        const glm::vec3& rotationEulerDegrees,
        bool applyTranslation,
        bool applyRotation)
    {
        MotionClip out = clip;
        glm::quat q(1,0,0,0);
        if (applyRotation) {
            glm::vec3 rad = glm::radians(rotationEulerDegrees);
            // Explicit order: X then Y then Z (R = Rz*Ry*Rx applied to vector)
            glm::quat qx = glm::angleAxis(rad.x, glm::vec3(1,0,0));
            glm::quat qy = glm::angleAxis(rad.y, glm::vec3(0,1,0));
            glm::quat qz = glm::angleAxis(rad.z, glm::vec3(0,0,1));
            q = NormalizeSafe(qz * qy * qx);
        }
        for (auto& f : out.Frames) {
            if (f.Root.has_value()) {
                if (applyRotation && f.Root->Position.has_value()) f.Root->Position = q * (*f.Root->Position);
                if (applyTranslation && f.Root->Position.has_value()) f.Root->Position = *f.Root->Position + translationOffset;
                if (applyRotation && f.Root->Rotation.has_value()) f.Root->Rotation = NormalizeSafe(q * NormalizeSafe(*f.Root->Rotation));
            }
            for (auto& j : f.Joints) {
                if (applyRotation && j.Position.has_value()) j.Position = q * (*j.Position);
                if (applyTranslation && j.Position.has_value()) j.Position = *j.Position + translationOffset;
                if (applyRotation && j.Rotation.has_value()) j.Rotation = NormalizeSafe(q * NormalizeSafe(*j.Rotation));
            }
        }
        auto vr = ValidateMotionClip(out);
        if (vr.HasErrors()) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidMotionClip, "Transformed clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);
        return MotionIOResult<MotionClip>::Success(std::move(out));
    }

    MotionIOResult<MotionClip> MirrorMotionClip(const MotionClip& clip, const MotionEditMirror& mirror, MotionEditMirrorReport* report)
    {
        if (report) *report = {};
        if (!mirror.Enabled) return MotionIOResult<MotionClip>::Success(clip);
        float nlen = glm::length(mirror.PlaneNormal);
        if (!(nlen > 1e-6f) || !std::isfinite(nlen)) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidInput, "Mirror plane normal invalid");
        glm::vec3 n = mirror.PlaneNormal / nlen;
        glm::mat3 Rref = ReflectionMatrix(n);

        MotionClip out = clip;
        // Build swap lookup
        std::vector<std::pair<MotionJointId, MotionJointId>> swaps = mirror.SwapPairs;
        auto findSwap = [&](const MotionJointId& id)->const MotionJointId*{
            for (const auto& p : swaps) {
                if (p.first == id) return &p.second;
                if (p.second == id) return &p.first;
            }
            return nullptr;
        };

        // Track which joints were seen for unmapped report
        std::vector<MotionJointId> seen;
        for (const auto& f : out.Frames) for (const auto& j : f.Joints) if (std::find(seen.begin(),seen.end(),j.Joint)==seen.end()) seen.push_back(j.Joint);

        for (auto& f : out.Frames) {
            if (f.Root.has_value()) {
                if (f.Root->Position.has_value()) f.Root->Position = ReflectPoint(*f.Root->Position, n, mirror.PlaneD);
                if (f.Root->Rotation.has_value()) f.Root->Rotation = ReflectRotation(Rref, *f.Root->Rotation);
            }
            for (auto& j : f.Joints) {
                if (j.Position.has_value()) j.Position = ReflectPoint(*j.Position, n, mirror.PlaneD);
                if (j.Rotation.has_value()) j.Rotation = ReflectRotation(Rref, *j.Rotation);
            }
            // swap left/right joints per frame
            if (!swaps.empty()) {
                std::vector<MotionJointSample> swapped;
                swapped.reserve(f.Joints.size());
                for (auto j : f.Joints) {
                    const MotionJointId* other = findSwap(j.Joint);
                    if (other) { j.Joint = *other; if (report) report->SwappedJointCount++; }
                    swapped.push_back(std::move(j));
                }
                f.Joints = std::move(swapped);
            }
        }

        if (report) {
            for (const auto& id : seen) {
                if (!findSwap(id)) { report->UnmappedJointCount++; report->UnmappedJoints.push_back(JointIdToString(id)); }
            }
        }

        auto vr = ValidateMotionClip(out);
        if (vr.HasErrors()) return MotionIOResult<MotionClip>::Failure(MotionIOErrorCode::InvalidMotionClip, "Mirrored clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);
        return MotionIOResult<MotionClip>::Success(std::move(out));
    }

    MotionIOResult<MotionEditApplyResult> ApplyMotionEditLayer(const MotionEditLayer& layer, const MotionEditApplyOptions& options)
    {
        std::string reason;
        if (!IsMotionEditLayerValid(layer, &reason))
            return MotionIOResult<MotionEditApplyResult>::Failure(MotionIOErrorCode::InvalidInput, reason);

        const MotionClip& src = *layer.Source;
        MotionEditApplyResult res;
        res.SourceFrameCount = src.Frames.size();

        // Work on copy
        MotionClip cur = src;

        // Trim
        if (layer.Trim.Enabled) {
            auto tr = TrimMotionClip(cur, layer.Trim.StartFrame, layer.Trim.EndFrameInclusive, options.RebaseTimestampsToZero);
            if (!tr.Ok()) return MotionIOResult<MotionEditApplyResult>::Failure(tr.Error.Code, tr.Error.Message, tr.Error.Context);
            cur = std::move(tr.Value);
        }

        // Ignored frames: indices refer to source frames. If trimmed, map to trimmed clip by original index.
        if (options.DropIgnoredFrames && !layer.IgnoredFrames.empty()) {
            std::unordered_set<size_t> ignored(layer.IgnoredFrames.begin(), layer.IgnoredFrames.end());
            std::vector<MotionFrame> kept;
            kept.reserve(cur.Frames.size());
            size_t srcIndexBase = layer.Trim.Enabled ? layer.Trim.StartFrame : 0;
            const double firstTs = cur.Frames.empty() ? 0.0 : cur.Frames.front().TimestampSeconds;
            for (size_t i=0;i<cur.Frames.size();++i) {
                size_t srcIndex = srcIndexBase + i;
                if (ignored.find(srcIndex) != ignored.end()) { ++res.IgnoredFrameCount; continue; }
                kept.push_back(cur.Frames[i]);
            }
            cur.Frames = std::move(kept);
            if (options.RebaseTimestampsToZero && !cur.Frames.empty()) {
                double base = cur.Frames.front().TimestampSeconds;
                for (auto& f: cur.Frames) f.TimestampSeconds -= base;
            }
            if (cur.Frames.empty()) return MotionIOResult<MotionEditApplyResult>::Failure(MotionIOErrorCode::InvalidInput, "All frames were trimmed/ignored; result would be empty");
        }

        // Global transform
        if (layer.GlobalTransform.HasTranslation || layer.GlobalTransform.HasRotation) {
            auto gr = ApplyGlobalTransformToMotionClip(cur, layer.GlobalTransform.TranslationOffset, layer.GlobalTransform.RotationEulerDegrees,
                layer.GlobalTransform.HasTranslation, layer.GlobalTransform.HasRotation);
            if (!gr.Ok()) return MotionIOResult<MotionEditApplyResult>::Failure(gr.Error.Code, gr.Error.Message, gr.Error.Context);
            cur = std::move(gr.Value);
        }

        // Mirror
        if (layer.Mirror.Enabled) {
            MotionEditMirrorReport mr;
            auto mir = MirrorMotionClip(cur, layer.Mirror, &mr);
            if (!mir.Ok()) return MotionIOResult<MotionEditApplyResult>::Failure(mir.Error.Code, mir.Error.Message, mir.Error.Context);
            cur = std::move(mir.Value);
            if (mr.UnmappedJointCount > 0) {
                std::ostringstream oss; oss << "Mirror: " << mr.UnmappedJointCount << " joints without explicit left/right mapping preserved identity";
                res.Warnings.push_back(oss.str());
            }
        }

        auto vr = ValidateMotionClip(cur);
        if (vr.HasErrors()) return MotionIOResult<MotionEditApplyResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Edited clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);

        res.Clip = std::move(cur);
        res.OutputFrameCount = res.Clip.Frames.size();
        return MotionIOResult<MotionEditApplyResult>::Success(std::move(res));
    }
}
