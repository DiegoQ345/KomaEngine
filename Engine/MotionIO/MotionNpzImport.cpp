#include "MotionNpzImport.hpp"

#include "Animation/MotionValidation.hpp"
#include "Rig/SemanticRole.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

#if defined(KOMA_MOTIONIO_HAS_MINIZIP) && KOMA_MOTIONIO_HAS_MINIZIP
extern "C" {
#include <minizip/unzip.h>
}
#endif

namespace KomaEngine::MotionIO
{
    using namespace KomaEngine::Animation;
    using namespace KomaEngine::Rig;

    namespace
    {
        template<typename T>
        MotionIOResult<T> Fail(MotionIOErrorCode code, const std::string& msg, const std::string& ctx = {})
        {
            return MotionIOResult<T>::Failure(code, msg, ctx);
        }

        bool ReadFileBytes(const std::string& path, std::vector<uint8_t>& out)
        {
            std::ifstream f(path, std::ios::binary);
            if (!f) return false;
            f.seekg(0, std::ios::end);
            std::streamoff sz = f.tellg();
            if (sz < 0) return false;
            out.resize(static_cast<size_t>(sz));
            f.seekg(0, std::ios::beg);
            if (sz > 0) f.read(reinterpret_cast<char*>(out.data()), sz);
            return static_cast<bool>(f);
        }

        uint16_t ReadLE16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8)); }
        uint32_t ReadLE32(const uint8_t* p) { return static_cast<uint32_t>(p[0] | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24)); }

        std::string Utf32LEToUtf8(const uint8_t* data, size_t nChars)
        {
            std::string out;
            out.reserve(nChars);
            for (size_t i = 0; i < nChars; ++i)
            {
                uint32_t cp = ReadLE32(data + i * 4);
                if (cp == 0) break; // NPY unicode padding
                if (cp <= 0x7F) out.push_back(static_cast<char>(cp));
                else if (cp <= 0x7FF) {
                    out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                } else if (cp <= 0xFFFF) {
                    out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                } else {
                    out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
            }
            // trim trailing spaces
            while (!out.empty() && (out.back() == ' ' || out.back() == '\0')) out.pop_back();
            return out;
        }

        // Minimal NPY v1.0 parser for our schema.
        MotionIOResult<NpzArray> ParseNpy(const std::vector<uint8_t>& bytes, const std::string& name)
        {
            if (bytes.size() < 10) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY too small", name);
            const uint8_t magic[6] = {0x93,'N','U','M','P','Y'};
            if (std::memcmp(bytes.data(), magic, 6) != 0) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "Invalid NPY magic", name);
            uint8_t major = bytes[6];
            uint8_t minor = bytes[7]; (void)minor;
            size_t headerLen = 0;
            size_t headerStart = 0;
            if (major == 1) {
                if (bytes.size() < 10) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY header truncated", name);
                headerLen = ReadLE16(bytes.data() + 8);
                headerStart = 10;
            } else if (major == 2) {
                if (bytes.size() < 12) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY v2 header truncated", name);
                headerLen = ReadLE32(bytes.data() + 8);
                headerStart = 12;
            } else {
                return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "Unsupported NPY version", name);
            }
            if (headerStart + headerLen > bytes.size()) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY header out of range", name);
            std::string header(reinterpret_cast<const char*>(bytes.data() + headerStart), reinterpret_cast<const char*>(bytes.data() + headerStart + headerLen));

            NpzArray arr;
            // fortran_order
            auto foPos = header.find("'fortran_order':");
            if (foPos == std::string::npos) foPos = header.find("\"fortran_order\":");
            if (foPos != std::string::npos) arr.FortranOrder = header.find("True", foPos) != std::string::npos && header.find("True", foPos) < header.find(",", foPos + 15);

            // descr
            auto dPos = header.find("'descr':");
            if (dPos == std::string::npos) dPos = header.find("\"descr\":");
            if (dPos == std::string::npos) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY missing descr", name);
            auto q1 = header.find_first_of("'\"", dPos + 7);
            auto q2 = header.find_first_of("'\"", q1 + 1);
            if (q1 == std::string::npos || q2 == std::string::npos) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY bad descr", name);
            arr.DType = header.substr(q1 + 1, q2 - q1 - 1);

            // shape
            auto sPos = header.find("'shape':");
            if (sPos == std::string::npos) sPos = header.find("\"shape\":");
            if (sPos == std::string::npos) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY missing shape", name);
            auto pOpen = header.find('(', sPos);
            auto pClose = header.find(')', pOpen);
            if (pOpen == std::string::npos || pClose == std::string::npos) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY bad shape", name);
            std::string shapeStr = header.substr(pOpen + 1, pClose - pOpen - 1);
            for (char& c : shapeStr) if (c == ',') c = ' ';
            std::istringstream ss(shapeStr);
            size_t dim = 0;
            while (ss >> dim) arr.Shape.push_back(dim);
            if (arr.Shape.empty()) arr.Shape.push_back(1); // scalar represented sometimes oddly; be tolerant

            size_t dataStart = headerStart + headerLen;
            if (dataStart > bytes.size()) return Fail<NpzArray>(MotionIOErrorCode::ImportFailed, "NPY data out of range", name);
            arr.Data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(dataStart), bytes.end());
            return MotionIOResult<NpzArray>::Success(std::move(arr));
        }

        size_t ElemSize(const std::string& dtype)
        {
            if (dtype == "|b1" || dtype == "b1" || dtype == "?") return 1;
            if (dtype == "<f4" || dtype == "f4") return 4;
            if (dtype == "<f8" || dtype == "f8") return 8;
            if (dtype == "<i4" || dtype == "i4") return 4;
            if (dtype == "<i8" || dtype == "i8") return 8;
            if (dtype.rfind("<U", 0) == 0) { try { return 4 * static_cast<size_t>(std::stoul(dtype.substr(2))); } catch (...) { return 0; } }
            if (dtype.rfind("|S", 0) == 0 || dtype.rfind("S", 0) == 0) { auto n=dtype.rfind("|S",0)==0?2:1; try { return static_cast<size_t>(std::stoul(dtype.substr(n))); } catch(...) { return 0; } }
            return 0;
        }

        bool ShapeEq(const NpzArray& a, const std::vector<size_t>& s) { return a.Shape == s; }

        const NpzArray* Get(const NpzDocument& d, const std::string& k)
        {
            auto it = d.Arrays.find(k);
            return it == d.Arrays.end() ? nullptr : &it->second;
        }

        std::string AsScalarString(const NpzArray& a)
        {
            if (a.DType.rfind("<U", 0) == 0) {
                size_t nChars = ElemSize(a.DType) / 4;
                if (a.Data.size() < nChars * 4) return {};
                return Utf32LEToUtf8(a.Data.data(), nChars);
            }
            if (a.DType.rfind("|S", 0) == 0) {
                size_t n = ElemSize(a.DType);
                std::string s(reinterpret_cast<const char*>(a.Data.data()), std::min(n, a.Data.size()));
                while (!s.empty() && (s.back()=='\0' || s.back()==' ')) s.pop_back();
                return s;
            }
            return {};
        }

        template<typename T> T ReadLE(const uint8_t* p);
        template<> float ReadLE<float>(const uint8_t* p) { uint32_t v=ReadLE32(p); float f; std::memcpy(&f,&v,4); return f; }
        template<> double ReadLE<double>(const uint8_t* p) { uint64_t v=static_cast<uint64_t>(ReadLE32(p)) | (static_cast<uint64_t>(ReadLE32(p+4))<<32); double d; std::memcpy(&d,&v,8); return d; }
        template<> int32_t ReadLE<int32_t>(const uint8_t* p) { uint32_t v=ReadLE32(p); int32_t i; std::memcpy(&i,&v,4); return i; }
        template<> int64_t ReadLE<int64_t>(const uint8_t* p) { uint64_t v=static_cast<uint64_t>(ReadLE32(p)) | (static_cast<uint64_t>(ReadLE32(p+4))<<32); int64_t i; std::memcpy(&i,&v,8); return i; }
        template<> uint8_t ReadLE<uint8_t>(const uint8_t* p) { return *p; }

        template<typename T>
        bool ReadArray1D(const NpzArray& a, std::vector<T>& out)
        {
            if (a.Shape.size() != 1) return false;
            size_t es = ElemSize(a.DType);
            if (es == 0) return false;
            size_t n = a.Shape[0];
            if (a.Data.size() < n * es) return false;
            out.resize(n);
            for (size_t i=0;i<n;++i) out[i]=ReadLE<T>(a.Data.data()+i*es);
            return true;
        }

        std::vector<std::string> ReadStringArray(const NpzArray& a)
        {
            std::vector<std::string> out;
            if (a.Shape.size() != 1) return out;
            size_t es = ElemSize(a.DType);
            size_t n = a.Shape[0];
            if (es == 0 || a.Data.size() < n*es) return out;
            out.reserve(n);
            for (size_t i=0;i<n;++i) {
                if (a.DType.rfind("<U",0)==0) out.push_back(Utf32LEToUtf8(a.Data.data()+i*es, es/4));
                else {
                    std::string s(reinterpret_cast<const char*>(a.Data.data()+i*es), es);
                    while(!s.empty() && (s.back()=='\0'||s.back()==' ')) s.pop_back();
                    out.push_back(s);
                }
            }
            return out;
        }
    }

    MotionIOResult<NpzDocument> ReadNpzDocument(const std::string& path)
    {
#if !(defined(KOMA_MOTIONIO_HAS_MINIZIP) && KOMA_MOTIONIO_HAS_MINIZIP)
        (void)path;
        return Fail<NpzDocument>(MotionIOErrorCode::ImportFailed, "NPZ import requires minizip (KOMA_MOTIONIO_HAS_MINIZIP=0)", path);
#else
        NpzDocument doc;
        unzFile zf = unzOpen(path.c_str());
        if (!zf) return Fail<NpzDocument>(MotionIOErrorCode::ImportFailed, "Failed to open NPZ/ZIP file", path);

        int rc = unzGoToFirstFile(zf);
        while (rc == UNZ_OK)
        {
            char filename[512] = {};
            unz_file_info fi{};
            if (unzGetCurrentFileInfo(zf, &fi, filename, sizeof(filename), nullptr, 0, nullptr, 0) != UNZ_OK) {
                unzClose(zf); return Fail<NpzDocument>(MotionIOErrorCode::ImportFailed, "Failed to read ZIP entry info", path);
            }
            std::string name(filename);
            if (name.size() >= 4 && name.substr(name.size()-4) == ".npy")
            {
                if (unzOpenCurrentFile(zf) != UNZ_OK) { unzClose(zf); return Fail<NpzDocument>(MotionIOErrorCode::ImportFailed, "Failed to open ZIP entry", name); }
                std::vector<uint8_t> bytes;
                bytes.resize(fi.uncompressed_size);
                int read = 0;
                if (!bytes.empty()) read = unzReadCurrentFile(zf, bytes.data(), static_cast<unsigned>(bytes.size()));
                unzCloseCurrentFile(zf);
                if (read < 0 || static_cast<size_t>(read) != bytes.size()) { unzClose(zf); return Fail<NpzDocument>(MotionIOErrorCode::ImportFailed, "Failed to read ZIP entry bytes", name); }
                auto arr = ParseNpy(bytes, name);
                if (!arr.Ok()) { unzClose(zf); return Fail<NpzDocument>(arr.Error.Code, arr.Error.Message, arr.Error.Context); }
                std::string key = name.substr(0, name.size()-4);
                doc.Arrays[key] = std::move(arr.Value);
            }
            rc = unzGoToNextFile(zf);
        }
        unzClose(zf);
        if (doc.Arrays.empty()) return Fail<NpzDocument>(MotionIOErrorCode::ImportFailed, "NPZ contains no .npy entries", path);
        return MotionIOResult<NpzDocument>::Success(std::move(doc));
#endif
    }

    namespace
    {
        struct MappingEntry { std::string Landmark; SemanticRole Role; Laterality Lat; std::optional<uint32_t> Index; };

        MotionIOResult<std::vector<MappingEntry>> ParseSemanticMapping(const NpzDocument& doc, std::vector<std::string>& warnings)
        {
            const NpzArray* sm = Get(doc, "semantic_mapping_json");
            if (!sm) return Fail<std::vector<MappingEntry>>(MotionIOErrorCode::ImportFailed, "Missing semantic_mapping_json", "schema");
            std::string jsonStr = AsScalarString(*sm);
            nlohmann::json j;
            try { j = nlohmann::json::parse(jsonStr); }
            catch (const std::exception& e) { return Fail<std::vector<MappingEntry>>(MotionIOErrorCode::ImportFailed, std::string("Invalid semantic_mapping_json: ") + e.what(), "schema"); }
            if (!j.is_array()) return Fail<std::vector<MappingEntry>>(MotionIOErrorCode::ImportFailed, "semantic_mapping_json must be array", "schema");

            std::vector<MappingEntry> out;
            for (const auto& item : j)
            {
                MappingEntry e;
                e.Landmark = item.value("landmark", "");
                std::string role = item.value("role", "");
                std::string lat = item.value("laterality", "");
                e.Role = SemanticRole(role);
                if (lat == "Left") e.Lat = Laterality::Left;
                else if (lat == "Right") e.Lat = Laterality::Right;
                else if (lat == "Center") e.Lat = Laterality::Center;
                else return Fail<std::vector<MappingEntry>>(MotionIOErrorCode::ImportFailed, "Invalid laterality in mapping", e.Landmark);
                if (item.contains("index") && !item["index"].is_null()) e.Index = item["index"].get<uint32_t>();
                if (!e.Role.IsValid() || e.Landmark.empty()) return Fail<std::vector<MappingEntry>>(MotionIOErrorCode::ImportFailed, "Invalid semantic mapping entry", e.Landmark);
                out.push_back(e);
            }
            // validate no duplicate role keys
            for (size_t i=0;i<out.size();++i) for (size_t k=i+1;k<out.size();++k) {
                SemanticRoleKey a{out[i].Role,out[i].Lat,out[i].Index};
                SemanticRoleKey b{out[k].Role,out[k].Lat,out[k].Index};
                if (a == b) return Fail<std::vector<MappingEntry>>(MotionIOErrorCode::ImportFailed, "Duplicate semantic mapping role key", out[i].Landmark);
            }
            (void)warnings;
            return MotionIOResult<std::vector<MappingEntry>>::Success(std::move(out));
        }
    }

    MotionIOResult<MotionNpzImportResult> ImportMotionClipFromNpz(const std::string& path, const MotionNpzImportOptions& options)
    {
        auto docR = ReadNpzDocument(path);
        if (!docR.Ok()) return Fail<MotionNpzImportResult>(docR.Error.Code, docR.Error.Message, docR.Error.Context);
        const NpzDocument& doc = docR.Value;
        MotionNpzImportResult out;

        // Schema checks
        const NpzArray* schemaName = Get(doc, "schema_name");
        const NpzArray* schemaVer = Get(doc, "schema_version");
        if (!schemaName || !schemaVer) return Fail<MotionNpzImportResult>(MotionIOErrorCode::UnsupportedSchema, "Missing schema_name/schema_version", path);
        if (AsScalarString(*schemaName) != "koma.motionextract.mediapipe_pose")
            return Fail<MotionNpzImportResult>(MotionIOErrorCode::UnsupportedSchema, "Unsupported schema_name: " + AsScalarString(*schemaName), path);
        std::string ver = AsScalarString(*schemaVer);
        if (ver != "1.0.0")
            return Fail<MotionNpzImportResult>(MotionIOErrorCode::UnsupportedSchema, "Unsupported schema_version: " + ver, path);

        const NpzArray* lmNamesA = Get(doc, "landmark_names");
        const NpzArray* fiA = Get(doc, "frame_index");
        const NpzArray* tsA = Get(doc, "timestamp_seconds");
        const NpzArray* detA = Get(doc, "detected");
        const NpzArray* wlmA = Get(doc, "world_landmarks");
        const NpzArray* visA = Get(doc, "visibility");
        const NpzArray* presA = Get(doc, "presence");
        const NpzArray* framesProcessedA = Get(doc, "frames_processed");
        if (!lmNamesA || !fiA || !tsA || !detA || !wlmA || !visA || !presA)
            return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "Missing required NPZ arrays", path);

        std::vector<std::string> lmNames = ReadStringArray(*lmNamesA);
        if (lmNames.size() != 33) return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "Expected 33 landmark names", path);

        auto mapR = ParseSemanticMapping(doc, out.Warnings);
        if (!mapR.Ok()) return Fail<MotionNpzImportResult>(mapR.Error.Code, mapR.Error.Message, mapR.Error.Context);
        auto mapping = mapR.Value;

        // Resolve landmark indices
        struct ResolvedMap { SemanticRoleKey Key; size_t LandmarkIndex; };
        std::vector<ResolvedMap> resolved;
        for (const auto& m : mapping)
        {
            auto it = std::find(lmNames.begin(), lmNames.end(), m.Landmark);
            if (it == lmNames.end()) return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "Mapping landmark not found: " + m.Landmark, path);
            resolved.push_back({SemanticRoleKey{m.Role,m.Lat,m.Index}, static_cast<size_t>(std::distance(lmNames.begin(), it))});
        }

        if (framesProcessedA && framesProcessedA->Shape.size()==1 && framesProcessedA->Shape[0]==1) {
            // ok
        }

        size_t N = tsA->Shape.size() == 1 ? tsA->Shape[0] : 0;
        if (N == 0) return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "Empty NPZ frame sequence", path);
        if (!ShapeEq(*fiA,{N}) || !ShapeEq(*detA,{N}) || !ShapeEq(*wlmA,{N,33,3}) || !ShapeEq(*visA,{N,33}) || !ShapeEq(*presA,{N,33}))
            return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "NPZ array shape mismatch", path);
        if (fiA->DType!="<i8" && fiA->DType!="i8") return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "frame_index dtype must be int64", path);
        if (tsA->DType!="<f8" && tsA->DType!="f8") return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "timestamp_seconds dtype must be float64", path);
        if (wlmA->DType!="<f4" && wlmA->DType!="f4") return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "world_landmarks dtype must be float32", path);
        if (visA->DType!="<f4" && visA->DType!="f4") return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "visibility dtype must be float32", path);
        if (presA->DType!="<f4" && presA->DType!="f4") return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "presence dtype must be float32", path);

        const int64_t* fi = reinterpret_cast<const int64_t*>(fiA->Data.data());
        const double* ts = reinterpret_cast<const double*>(tsA->Data.data());
        const uint8_t* det = detA->Data.data();
        const float* wlm = reinterpret_cast<const float*>(wlmA->Data.data());
        const float* vis = reinterpret_cast<const float*>(visA->Data.data());
        const float* pres = reinterpret_cast<const float*>(presA->Data.data());

        // Validate timestamps / frame indices
        for (size_t i=0;i<N;++i) {
            if (!std::isfinite(ts[i])) return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "Non-finite timestamp", std::to_string(i));
            if (i>0 && !(ts[i] > ts[i-1])) return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "Timestamps not strictly increasing", std::to_string(i));
            if (i>0 && !(fi[i] > fi[i-1])) return Fail<MotionNpzImportResult>(MotionIOErrorCode::ImportFailed, "frame_index not strictly increasing", std::to_string(i));
        }

        MotionClip clip;
        clip.Name = "mediapipe_motion_extract";
        clip.Coordinates = {}; // axes/handedness unknown from NPZ metadata - do not assume
        clip.Units.Unit = DistanceUnit::Meters;
        clip.Units.MetersPerUnit = 1.0;
        clip.Capabilities.HasTimestamps = true;
        clip.Capabilities.HasJointPositions = true;
        clip.Capabilities.HasJointRotations = false;
        clip.Capabilities.HasRootPosition = false;
        clip.Capabilities.HasRootRotation = false;
        clip.Capabilities.HasConfidence = true;
        clip.Capabilities.HasCoordinateMetadata = true;
        clip.Capabilities.HasUnitMetadata = true;
        clip.Frames.reserve(N);

        bool anyPos=false, anyConf=false;
        for (size_t i=0;i<N;++i)
        {
            MotionFrame frame;
            frame.TimestampSeconds = ts[i];
            bool isDet = det[i] != 0;
            if (isDet)
            {
                for (const auto& rm : resolved)
                {
                    size_t li = rm.LandmarkIndex;
                    size_t base = (i * 33 + li) * 3;
                    float x=wlm[base+0], y=wlm[base+1], z=wlm[base+2];
                    float v=vis[i*33+li], psc=pres[i*33+li];
                    bool posOk = std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
                    bool confOk = std::isfinite(v) && std::isfinite(psc);
                    if (!posOk && !confOk) continue;
                    MotionJointSample js;
                    js.Joint = rm.Key;
                    if (posOk) { js.Position = glm::vec3(x,y,z); anyPos = true; }
                    if (confOk) {
                        float c = std::min(std::max(v,0.0f),1.0f);
                        float c2 = std::min(std::max(psc,0.0f),1.0f);
                        // Conservative explicit rule: min(visibility,presence). Not physical accuracy probability.
                        js.Confidence = std::min(c,c2);
                        anyConf = true;
                    }
                    if (js.HasAnyData()) frame.Joints.push_back(std::move(js));
                }
            }
            clip.Frames.push_back(std::move(frame));
        }

        if (!anyPos) clip.Capabilities.HasJointPositions = false;
        if (!anyConf) clip.Capabilities.HasConfidence = false;

        out.Warnings.push_back("NPZ normalized landmarks, full 33-landmark topology, and per-landmark visibility/presence are preserved in NPZ but not represented in MotionClip; only mapped semantic joint positions/confidence were imported.");
        out.Warnings.push_back("Confidence imported as min(visibility,presence), clamped to [0,1]; not a physical accuracy probability.");
        out.Warnings.push_back("Root and joint rotations are absent (not invented).");
        out.Clip = std::move(clip);

        if (options.Normalization.has_value()) {
            auto nr = NormalizeMotionClip(out.Clip, *options.Normalization);
            if (!nr.Ok()) return Fail<MotionNpzImportResult>(nr.Error.Code, nr.Error.Message, nr.Error.Context);
            for (auto& w : nr.Value.Warnings) out.Warnings.push_back(std::move(w));
            out.Clip = std::move(nr.Value.Clip);
        }

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) {
            std::string msg = "Imported MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return Fail<MotionNpzImportResult>(MotionIOErrorCode::InvalidMotionClip, msg, path);
        }

        return MotionIOResult<MotionNpzImportResult>::Success(std::move(out));
    }
}
