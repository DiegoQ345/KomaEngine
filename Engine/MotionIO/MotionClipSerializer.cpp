#include "MotionClipSerializer.hpp"

#include "MotionEdit.hpp" // ComputeSha256File
#include "Animation/MotionValidation.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <type_traits>

namespace KomaEngine::MotionIO
{
    using namespace KomaEngine::Animation;

    namespace
    {
        constexpr std::uint8_t kFalse = 0;
        constexpr std::uint8_t kTrue = 1;

        template<typename T> void WriteLE(std::vector<std::uint8_t>& out, T v)
        {
            static_assert(std::is_integral_v<T> || std::is_floating_point_v<T>);
            using U = std::conditional_t<sizeof(T)==1, std::uint8_t,
                      std::conditional_t<sizeof(T)==2, std::uint16_t,
                      std::conditional_t<sizeof(T)==4, std::uint32_t, std::uint64_t>>>;
            U bits{};
            std::memcpy(&bits, &v, sizeof(T));
            for (std::size_t i=0;i<sizeof(U);++i) out.push_back(static_cast<std::uint8_t>((bits >> (8*i)) & 0xFF));
        }

        template<typename T> bool ReadLE(const std::uint8_t* data, std::size_t size, std::size_t& off, T& v)
        {
            static_assert(std::is_integral_v<T> || std::is_floating_point_v<T>);
            using U = std::conditional_t<sizeof(T)==1, std::uint8_t,
                      std::conditional_t<sizeof(T)==2, std::uint16_t,
                      std::conditional_t<sizeof(T)==4, std::uint32_t, std::uint64_t>>>;
            if (off + sizeof(U) > size) return false;
            U bits = 0;
            for (std::size_t i=0;i<sizeof(U);++i) bits |= (static_cast<U>(data[off+i]) << (8*i));
            off += sizeof(U);
            std::memcpy(&v, &bits, sizeof(T));
            return true;
        }

        void WriteU8(std::vector<std::uint8_t>& out, std::uint8_t v) { out.push_back(v); }
        void WriteU32(std::vector<std::uint8_t>& out, std::uint32_t v) { WriteLE(out, v); }
        void WriteU64(std::vector<std::uint8_t>& out, std::uint64_t v) { WriteLE(out, v); }
        void WriteI32(std::vector<std::uint8_t>& out, std::int32_t v) { WriteLE(out, v); }
        void WriteF32(std::vector<std::uint8_t>& out, float v) { WriteLE(out, v); }
        void WriteF64(std::vector<std::uint8_t>& out, double v) { WriteLE(out, v); }
        void WriteBool(std::vector<std::uint8_t>& out, bool v) { out.push_back(v ? kTrue : kFalse); }

        bool ReadU8(const std::uint8_t* data, std::size_t size, std::size_t& off, std::uint8_t& v) { if (off>=size) return false; v=data[off++]; return true; }
        bool ReadU32(const std::uint8_t* data, std::size_t size, std::size_t& off, std::uint32_t& v) { return ReadLE(data,size,off,v); }
        bool ReadU64(const std::uint8_t* data, std::size_t size, std::size_t& off, std::uint64_t& v) { return ReadLE(data,size,off,v); }
        bool ReadI32(const std::uint8_t* data, std::size_t size, std::size_t& off, std::int32_t& v) { return ReadLE(data,size,off,v); }
        bool ReadF32(const std::uint8_t* data, std::size_t size, std::size_t& off, float& v) { return ReadLE(data,size,off,v); }
        bool ReadF64(const std::uint8_t* data, std::size_t size, std::size_t& off, double& v) { return ReadLE(data,size,off,v); }
        bool ReadBool(const std::uint8_t* data, std::size_t size, std::size_t& off, bool& v) {
            std::uint8_t b=0; if(!ReadU8(data,size,off,b)) return false; if(b!=0 && b!=1) return false; v = (b==1); return true;
        }

        bool WriteString(std::vector<std::uint8_t>& out, const std::string& s, std::uint32_t maxBytes)
        {
            if (s.size() > maxBytes) return false;
            WriteU32(out, static_cast<std::uint32_t>(s.size()));
            out.insert(out.end(), s.begin(), s.end());
            return true;
        }
        bool ReadString(const std::uint8_t* data, std::size_t size, std::size_t& off, std::string& s, std::uint32_t maxBytes)
        {
            std::uint32_t len=0; if(!ReadU32(data,size,off,len)) return false; if(len>maxBytes) return false; if(off+len>size) return false;
            s.assign(reinterpret_cast<const char*>(data+off), reinterpret_cast<const char*>(data+off+len)); off+=len; return true;
        }

        void WriteVec3(std::vector<std::uint8_t>& out, const glm::vec3& v) { WriteF32(out,v.x); WriteF32(out,v.y); WriteF32(out,v.z); }
        bool ReadVec3(const std::uint8_t* data, std::size_t size, std::size_t& off, glm::vec3& v) { return ReadF32(data,size,off,v.x)&&ReadF32(data,size,off,v.y)&&ReadF32(data,size,off,v.z); }
        void WriteQuat(std::vector<std::uint8_t>& out, const glm::quat& q) { WriteF32(out,q.w); WriteF32(out,q.x); WriteF32(out,q.y); WriteF32(out,q.z); }
        bool ReadQuat(const std::uint8_t* data, std::size_t size, std::size_t& off, glm::quat& q) { return ReadF32(data,size,off,q.w)&&ReadF32(data,size,off,q.x)&&ReadF32(data,size,off,q.y)&&ReadF32(data,size,off,q.z); }

        template<typename EnumT> void WriteEnumU8(std::vector<std::uint8_t>& out, EnumT v) { WriteU8(out, static_cast<std::uint8_t>(static_cast<std::underlying_type_t<EnumT>>(v))); }
        template<typename EnumT> bool ReadEnumU8(const std::uint8_t* data, std::size_t size, std::size_t& off, EnumT& v, std::uint8_t maxValue) {
            std::uint8_t b=0; if(!ReadU8(data,size,off,b)) return false; if(b>maxValue) return false; v = static_cast<EnumT>(b); return true;
        }

        bool IsValidSha256Hex(const std::string& s)
        {
            if (s.empty()) return true;
            if (s.size() != 64) return false;
            for (char c : s) {
                bool ok = (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');
                if (!ok) return false;
            }
            return true;
        }


        bool ValidateFiniteVec3(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
        bool ValidateFiniteQuat(const glm::quat& q) { return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z) && (q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z) > 1e-8f; }
    }

    std::string_view MotionClipFormatMagic() { return std::string_view(MotionClipFormatInfo::kMagic, 8); }
    std::uint32_t MotionClipFormatVersion() { return MotionClipFormatInfo::kFormatVersion; }

    MotionIOResult<std::vector<std::uint8_t>> SerializeMotionClipDocument(const MotionClipDocument& document)
    {
        const auto& clip = document.Clip;
        auto vr = ValidateMotionClip(clip);
        if (vr.HasErrors()) {
            return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidMotionClip, "Cannot serialize invalid MotionClip: " + vr.Errors.front().Message, vr.Errors.front().Path);
        }
        if (!IsValidSha256Hex(document.SourceSha256Hex))
            return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "SourceSha256Hex must be empty or 64 hex chars");
        if (document.SourcePath.size() > MotionClipFormatInfo::kMaxStringBytes || document.SourceFormat.size() > MotionClipFormatInfo::kMaxStringBytes)
            return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "Source metadata too large");
        if (clip.Frames.size() > MotionClipFormatInfo::kMaxFrames)
            return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "Too many frames");

        std::vector<std::uint8_t> out;
        out.reserve(256 + clip.Frames.size() * 128);
        out.insert(out.end(), MotionClipFormatInfo::kMagic, MotionClipFormatInfo::kMagic + 8);
        WriteU32(out, MotionClipFormatInfo::kFormatVersion);
        WriteU32(out, MotionClipFormatInfo::kSchemaVersion);

        if (!WriteString(out, document.SourceFormat, MotionClipFormatInfo::kMaxStringBytes)) return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "SourceFormat too large");
        if (!WriteString(out, document.SourcePath, MotionClipFormatInfo::kMaxStringBytes)) return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "SourcePath too large");
        if (!WriteString(out, document.SourceSha256Hex, MotionClipFormatInfo::kMaxSha256HexBytes)) return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "SourceSha256Hex too large");

        if (!WriteString(out, clip.Name, MotionClipFormatInfo::kMaxNameBytes)) return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "Clip name too large");

        // Coordinate metadata
        WriteEnumU8(out, clip.Coordinates.UpAxis);
        WriteEnumU8(out, clip.Coordinates.ForwardAxis);
        WriteEnumU8(out, clip.Coordinates.RightAxis);
        WriteEnumU8(out, clip.Coordinates.Hand);
        WriteEnumU8(out, clip.Coordinates.Space);
        WriteEnumU8(out, clip.Coordinates.UpProvenance);
        WriteEnumU8(out, clip.Coordinates.ForwardProvenance);
        WriteEnumU8(out, clip.Coordinates.RightProvenance);
        WriteEnumU8(out, clip.Coordinates.HandProvenance);
        WriteEnumU8(out, clip.Coordinates.SpaceProvenance);

        // Unit metadata
        WriteEnumU8(out, clip.Units.Unit);
        WriteBool(out, clip.Units.MetersPerUnit.has_value());
        WriteF64(out, clip.Units.MetersPerUnit.value_or(0.0));
        WriteEnumU8(out, clip.Units.UnitProvenance);
        WriteEnumU8(out, clip.Units.ScaleProvenance);
        WriteBool(out, clip.Units.NormalizedToMeters);
        WriteBool(out, clip.Units.BodyScaleApplied);

        // Capabilities
        WriteBool(out, clip.Capabilities.HasTimestamps);
        WriteBool(out, clip.Capabilities.HasJointPositions);
        WriteBool(out, clip.Capabilities.HasJointRotations);
        WriteBool(out, clip.Capabilities.HasRootPosition);
        WriteBool(out, clip.Capabilities.HasRootRotation);
        WriteBool(out, clip.Capabilities.HasConfidence);
        WriteBool(out, clip.Capabilities.HasCoordinateMetadata);
        WriteBool(out, clip.Capabilities.HasUnitMetadata);

        // Frames
        WriteU32(out, static_cast<std::uint32_t>(clip.Frames.size()));
        for (const auto& frame : clip.Frames) {
            WriteF64(out, frame.TimestampSeconds);
            WriteBool(out, frame.Root.has_value());
            if (frame.Root.has_value()) {
                WriteBool(out, frame.Root->Position.has_value());
                if (frame.Root->Position.has_value()) WriteVec3(out, *frame.Root->Position);
                WriteBool(out, frame.Root->Rotation.has_value());
                if (frame.Root->Rotation.has_value()) WriteQuat(out, *frame.Root->Rotation);
            }

            if (frame.Joints.size() > MotionClipFormatInfo::kMaxJointsPerFrame)
                return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "Too many joints in frame");
            WriteU32(out, static_cast<std::uint32_t>(frame.Joints.size()));
            for (const auto& j : frame.Joints) {
                // Joint ID (SemanticRoleKey)
                if (!WriteString(out, j.Joint.Role.Key, MotionClipFormatInfo::kMaxStringBytes))
                    return MotionIOResult<std::vector<std::uint8_t>>::Failure(MotionIOErrorCode::InvalidInput, "Joint role key too large");
                WriteEnumU8(out, j.Joint.Lat);
                WriteBool(out, j.Joint.Index.has_value());
                WriteU32(out, j.Joint.Index.value_or(0));

                WriteBool(out, j.Position.has_value());
                if (j.Position.has_value()) WriteVec3(out, *j.Position);
                WriteBool(out, j.Rotation.has_value());
                if (j.Rotation.has_value()) WriteQuat(out, *j.Rotation);
                WriteBool(out, j.Confidence.has_value());
                if (j.Confidence.has_value()) WriteF32(out, *j.Confidence);
            }
        }

        return MotionIOResult<std::vector<std::uint8_t>>::Success(std::move(out));
    }

    MotionIOResult<MotionClipLoadResult> DeserializeMotionClipDocument(const std::uint8_t* data, std::size_t size,
                                                                       const MotionClipLoadOptions& options)
    {
        if (!data || size < 16)
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "MotionClip file too small or null");

        std::size_t off = 0;
        // Magic
        for (std::size_t i=0;i<8;++i) {
            std::uint8_t b=0; if(!ReadU8(data,size,off,b)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated header");
            if (b != static_cast<std::uint8_t>(MotionClipFormatInfo::kMagic[i]))
                return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid MotionClip file magic");
        }
        std::uint32_t fmtVer=0, schemaVer=0;
        if(!ReadU32(data,size,off,fmtVer) || !ReadU32(data,size,off,schemaVer))
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated version header");
        if (fmtVer != MotionClipFormatInfo::kFormatVersion)
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::UnsupportedSchema, "Unsupported MotionClip format version: " + std::to_string(fmtVer));
        if (schemaVer != MotionClipFormatInfo::kSchemaVersion)
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::UnsupportedSchema, "Unsupported MotionClip schema version: " + std::to_string(schemaVer));

        MotionClipDocument doc;
        if(!ReadString(data,size,off,doc.SourceFormat, MotionClipFormatInfo::kMaxStringBytes)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid SourceFormat");
        if(!ReadString(data,size,off,doc.SourcePath, MotionClipFormatInfo::kMaxStringBytes)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid SourcePath");
        if(!ReadString(data,size,off,doc.SourceSha256Hex, MotionClipFormatInfo::kMaxSha256HexBytes)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid SourceSha256Hex");
        if(!IsValidSha256Hex(doc.SourceSha256Hex)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid SourceSha256Hex format");

        if(!ReadString(data,size,off,doc.Clip.Name, MotionClipFormatInfo::kMaxNameBytes)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid clip name");

        // Coordinate metadata
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.UpAxis, 6)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid UpAxis");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.ForwardAxis, 6)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid ForwardAxis");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.RightAxis, 6)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid RightAxis");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.Hand, 2)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid Hand");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.Space, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid CoordinateSpace");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.UpProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid UpProvenance");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.ForwardProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid ForwardProvenance");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.RightProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid RightProvenance");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.HandProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HandProvenance");
        if(!ReadEnumU8(data,size,off,doc.Clip.Coordinates.SpaceProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid SpaceProvenance");

        // Units
        if(!ReadEnumU8(data,size,off,doc.Clip.Units.Unit, 6)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid Unit");
        bool hasMpu=false; double mpu=0.0;
        if(!ReadBool(data,size,off,hasMpu)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid MetersPerUnit presence");
        if(!ReadF64(data,size,off,mpu)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid MetersPerUnit");
        if (hasMpu) {
            if (!std::isfinite(mpu) || mpu <= 0.0) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid MetersPerUnit value");
            doc.Clip.Units.MetersPerUnit = mpu;
        } else {
            // even if stored value is 0.0, absence means absent
            doc.Clip.Units.MetersPerUnit.reset();
        }
        if(!ReadEnumU8(data,size,off,doc.Clip.Units.UnitProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid UnitProvenance");
        if(!ReadEnumU8(data,size,off,doc.Clip.Units.ScaleProvenance, 3)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid ScaleProvenance");
        if(!ReadBool(data,size,off,doc.Clip.Units.NormalizedToMeters)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid NormalizedToMeters");
        if(!ReadBool(data,size,off,doc.Clip.Units.BodyScaleApplied)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid BodyScaleApplied");

        // Capabilities
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasTimestamps)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasTimestamps");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasJointPositions)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasJointPositions");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasJointRotations)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasJointRotations");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasRootPosition)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasRootPosition");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasRootRotation)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasRootRotation");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasConfidence)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasConfidence");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasCoordinateMetadata)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasCoordinateMetadata");
        if(!ReadBool(data,size,off,doc.Clip.Capabilities.HasUnitMetadata)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid HasUnitMetadata");

        std::uint32_t frameCount=0;
        if(!ReadU32(data,size,off,frameCount)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid frame count");
        if(frameCount > MotionClipFormatInfo::kMaxFrames) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Frame count exceeds limit");
        doc.Clip.Frames.clear();
        doc.Clip.Frames.resize(frameCount);

        for (std::uint32_t fi=0; fi<frameCount; ++fi) {
            MotionFrame frame;
            if(!ReadF64(data,size,off,frame.TimestampSeconds)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated frame timestamp");
            if(!std::isfinite(frame.TimestampSeconds)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Non-finite timestamp");

            bool hasRoot=false;
            if(!ReadBool(data,size,off,hasRoot)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated root presence");
            if (hasRoot) {
                MotionRootSample root;
                bool hp=false, hr=false;
                if(!ReadBool(data,size,off,hp)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated root pos presence");
                if (hp) { glm::vec3 p; if(!ReadVec3(data,size,off,p)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated root pos"); if(!ValidateFiniteVec3(p)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Invalid root pos"); root.Position = p; }
                if(!ReadBool(data,size,off,hr)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated root rot presence");
                if (hr) { glm::quat q; if(!ReadQuat(data,size,off,q)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated root rot"); if(!ValidateFiniteQuat(q)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Invalid root rot"); root.Rotation = q; }
                if(!root.HasAnyData()) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Root present but empty");
                frame.Root = root;
            }

            std::uint32_t jointCount=0;
            if(!ReadU32(data,size,off,jointCount)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated joint count");
            if(jointCount > MotionClipFormatInfo::kMaxJointsPerFrame) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Joint count exceeds limit");
            frame.Joints.resize(jointCount);
            for (std::uint32_t ji=0; ji<jointCount; ++ji) {
                MotionJointSample js;
                if(!ReadString(data,size,off,js.Joint.Role.Key, MotionClipFormatInfo::kMaxStringBytes)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint role key");
                if(!ReadEnumU8(data,size,off,js.Joint.Lat, 2)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint laterality");
                bool hasIndex=false; std::uint32_t idx=0;
                if(!ReadBool(data,size,off,hasIndex)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint index presence");
                if(!ReadU32(data,size,off,idx)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint index");
                if(hasIndex) js.Joint.Index = idx; else js.Joint.Index.reset();
                if(!js.Joint.IsValid()) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Invalid joint identifier");

                bool hp=false,hr=false,hc=false;
                if(!ReadBool(data,size,off,hp)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint pos presence");
                if(hp){ glm::vec3 p; if(!ReadVec3(data,size,off,p)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated joint pos"); if(!ValidateFiniteVec3(p)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Invalid joint pos"); js.Position=p; }
                if(!ReadBool(data,size,off,hr)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint rot presence");
                if(hr){ glm::quat q; if(!ReadQuat(data,size,off,q)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated joint rot"); if(!ValidateFiniteQuat(q)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Invalid joint rot"); js.Rotation=q; }
                if(!ReadBool(data,size,off,hc)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint confidence presence");
                if(hc){ float c=0; if(!ReadF32(data,size,off,c)) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Truncated joint confidence"); if(!std::isfinite(c) || c<0.0f || c>1.0f) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Invalid joint confidence"); js.Confidence=c; }

                if(!js.HasAnyData()) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Joint sample has no data");
                frame.Joints[ji] = std::move(js);
            }

            doc.Clip.Frames[fi] = std::move(frame);
        }

        if (off != size)
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Trailing bytes in MotionClip file");

        if (options.ValidateClip) {
            auto vr = ValidateMotionClip(doc.Clip);
            if (vr.HasErrors()) {
                return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Loaded MotionClip invalid: " + vr.Errors.front().Message, vr.Errors.front().Path);
            }
        }

        MotionClipLoadResult result;
        result.Document = std::move(doc);
        result.FormatVersion = fmtVer;
        result.SchemaVersion = schemaVer;

        if (options.VerifySourceHashIfPossible && !result.Document.SourceSha256Hex.empty()) {
            if (!result.Document.SourcePath.empty() && std::filesystem::exists(result.Document.SourcePath)) {
                std::string actual = ComputeSha256File(result.Document.SourcePath);
                if (actual.empty()) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::ImportFailed, "Failed to hash source file for verification");
                if (actual != result.Document.SourceSha256Hex) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Source hash mismatch");
                result.SourceHashVerified = true;
            } else if (options.RequireSourceFileForHashVerification) {
                return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Source file required for hash verification but not found");
            } else {
                result.Warnings.push_back("Source file not found; hash not verified.");
            }
        }

        return MotionIOResult<MotionClipLoadResult>::Success(std::move(result));
    }

    MotionIOResult<MotionClipSaveResult> SaveMotionClipDocument(const MotionClipDocument& document,
                                                                const std::filesystem::path& path,
                                                                const MotionClipSaveOptions& options)
    {
        if (path.empty()) return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InvalidInput, "Empty output path");

        MotionClipDocument doc = document; // copy metadata only small; clip is copied for hash fill-in? We'll copy doc (contains clip) - needed only if we compute hash.
        if (options.ComputeSourceHashIfMissing && doc.SourceSha256Hex.empty() && !doc.SourcePath.empty() && std::filesystem::exists(doc.SourcePath)) {
            doc.SourceSha256Hex = ComputeSha256File(doc.SourcePath);
            if (doc.SourceSha256Hex.empty()) return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::ImportFailed, "Failed to compute source hash");
        }

        auto bytesRes = SerializeMotionClipDocument(doc);
        if (!bytesRes.Ok()) return MotionIOResult<MotionClipSaveResult>::Failure(bytesRes.Error.Code, bytesRes.Error.Message, bytesRes.Error.Context);
        const auto& bytes = bytesRes.Value;

        std::error_code ec;
        std::filesystem::path parent = path.parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, ec);
            if (ec) return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to create output directory: " + ec.message());
        }

        if (!options.OverwriteExisting && std::filesystem::exists(path)) {
            return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InvalidInput, "Output file already exists");
        }

        std::filesystem::path tmp = path;
        tmp += ".tmp";
        // Ensure temp unique-ish
        tmp += "." + std::to_string(static_cast<unsigned long long>(std::filesystem::hash_value(path.string())));

        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to open temp file for writing");
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!out.good()) {
                out.close();
                std::filesystem::remove(tmp, ec);
                return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed writing temp file");
            }
            out.flush();
            if (!out.good()) {
                out.close();
                std::filesystem::remove(tmp, ec);
                return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed flushing temp file");
            }
        }

        // Replace destination safely. On Windows rename over existing may fail; use remove+rename pattern but keep old until new is ready.
        if (std::filesystem::exists(path)) {
            std::filesystem::path backup = path;
            backup += ".bak_tmp_replace";
            std::filesystem::remove(backup, ec); // best effort
            ec.clear();
            std::filesystem::rename(path, backup, ec);
            if (ec) {
                std::filesystem::remove(tmp, ec);
                return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to replace existing file (could not move old file)");
            }
            ec.clear();
            std::filesystem::rename(tmp, path, ec);
            if (ec) {
                // try to restore backup
                std::error_code ec2;
                std::filesystem::rename(backup, path, ec2);
                std::filesystem::remove(tmp, ec2);
                return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to move temp file into place; attempted to restore original");
            }
            std::filesystem::remove(backup, ec);
        } else {
            std::filesystem::rename(tmp, path, ec);
            if (ec) {
                std::filesystem::remove(tmp, ec);
                return MotionIOResult<MotionClipSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to move temp file into place");
            }
        }

        MotionClipSaveResult res;
        res.Path = path;
        res.BytesWritten = bytes.size();
        res.SourceSha256Hex = doc.SourceSha256Hex;
        return MotionIOResult<MotionClipSaveResult>::Success(std::move(res));
    }

    MotionIOResult<MotionClipLoadResult> LoadMotionClipDocument(const std::filesystem::path& path,
                                                                const MotionClipLoadOptions& options)
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "MotionClip file not found: " + path.string());
        auto fileSize = std::filesystem::file_size(path, ec);
        if (ec) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Failed to stat MotionClip file");
        if (fileSize > (size_t)1024 * 1024 * 512)
            return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "MotionClip file too large");

        std::ifstream in(path, std::ios::binary);
        if (!in) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Failed to open MotionClip file");
        std::vector<std::uint8_t> bytes((std::size_t)fileSize);
        if (fileSize > 0) {
            in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!in) return MotionIOResult<MotionClipLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Failed to read MotionClip file");
        }
        return DeserializeMotionClipDocument(bytes.data(), bytes.size(), options);
    }
}
