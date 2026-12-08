#include "SkeletonProfileSerializer.hpp"

#include "Rig/SkeletonProfileValidator.hpp"

#include <nlohmann/json.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <utility>

namespace KomaEngine::Rig
{
    using json = nlohmann::ordered_json;

    namespace
    {
        constexpr int kSchemaMajor = 1;
        constexpr int kSchemaMinor = 0;
        constexpr const char* kFormat = "KomaEngine.SkeletonProfile";

        void AddErr(std::vector<SkeletonProfileSerializationError>& errors, SkeletonProfileSerializationErrorKind kind,
                    std::string message, std::string path = {})
        {
            errors.push_back({kind, std::move(message), std::move(path)});
        }

        bool RejectUnknownKeys(const json& obj, const std::vector<std::string>& allowed, const std::string& path,
                               std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (!obj.is_object()) return true;
            for (auto it = obj.begin(); it != obj.end(); ++it)
            {
                bool found = false;
                const std::string key = it.key();
                for (const std::string& a : allowed)
                    if (key == a) { found = true; break; }
                if (!found)
                {
                    AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue,
                           "Unknown field '" + key + "'", path.empty() ? key : path + "." + key);
                    return false;
                }
            }
            return true;
        }

        bool IsFiniteFloat(float v) { return std::isfinite(v); }

        json SerializeBoneRef(const BoneRef& ref)
        {
            json j = json::object();
            j["pathSegments"] = json::array();
            for (const std::string& seg : ref.PathSegments)
                j["pathSegments"].push_back(seg);
            j["displayName"] = ref.DisplayName;
            return j;
        }

        json SerializeSemanticRoleKey(const SemanticRoleKey& key)
        {
            json j = json::object();
            j["role"] = key.Role.Key;
            j["laterality"] = std::string(ToString(key.Lat));
            if (key.Index.has_value()) j["index"] = *key.Index;
            else j["index"] = nullptr;
            return j;
        }

        std::string BoneTypeToStr(BoneType t) { return std::string(ToString(t)); }
        std::string AuxTypeToStr(AuxiliaryBoneType t) { return std::string(ToString(t)); }

        bool ParseLaterality(const std::string& s, Laterality& out)
        {
            if (s == "Left") { out = Laterality::Left; return true; }
            if (s == "Right") { out = Laterality::Right; return true; }
            if (s == "Center") { out = Laterality::Center; return true; }
            return false;
        }

        bool ParseBoneType(const std::string& s, BoneType& out)
        {
            if (s == "Deform") { out = BoneType::Deform; return true; }
            if (s == "Twist") { out = BoneType::Twist; return true; }
            if (s == "Corrective") { out = BoneType::Corrective; return true; }
            if (s == "Helper") { out = BoneType::Helper; return true; }
            if (s == "Secondary") { out = BoneType::Secondary; return true; }
            if (s == "Control") { out = BoneType::Control; return true; }
            if (s == "Ignored") { out = BoneType::Ignored; return true; }
            if (s == "Unclassified") { out = BoneType::Unclassified; return true; }
            return false;
        }

        bool ParseAuxType(const std::string& s, AuxiliaryBoneType& out)
        {
            if (s == "Twist") { out = AuxiliaryBoneType::Twist; return true; }
            if (s == "Corrective") { out = AuxiliaryBoneType::Corrective; return true; }
            if (s == "Hair") { out = AuxiliaryBoneType::Hair; return true; }
            if (s == "Clothing") { out = AuxiliaryBoneType::Clothing; return true; }
            if (s == "Cape") { out = AuxiliaryBoneType::Cape; return true; }
            if (s == "Tail") { out = AuxiliaryBoneType::Tail; return true; }
            if (s == "Accessory") { out = AuxiliaryBoneType::Accessory; return true; }
            return false;
        }

        bool HasKey(const json& j, const char* key) { return j.is_object() && j.contains(key); }

        bool RequireObject(const json& j, const std::string& path, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (j.is_object()) return true;
            AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "Expected object", path);
            return false;
        }
        bool RequireArray(const json& j, const std::string& path, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (j.is_array()) return true;
            AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "Expected array", path);
            return false;
        }
        bool RequireString(const json& j, const std::string& path, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (j.is_string()) return true;
            AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "Expected string", path);
            return false;
        }

        bool ParseBoneRef(const json& j, const std::string& path, BoneRef& out, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (!RequireObject(j, path, errors)) return false;
            if (!RejectUnknownKeys(j, {"pathSegments","displayName"}, path, errors)) return false;
            if (!HasKey(j, "pathSegments") || !HasKey(j, "displayName"))
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "BoneRef requires pathSegments and displayName", path);
                return false;
            }
            const json& ps = j["pathSegments"];
            const json& dn = j["displayName"];
            if (!RequireArray(ps, path + ".pathSegments", errors)) return false;
            if (!RequireString(dn, path + ".displayName", errors)) return false;
            BoneRef r;
            for (std::size_t i = 0; i < ps.size(); ++i)
            {
                if (!ps[i].is_string())
                {
                    AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "Path segment must be string", path + ".pathSegments[" + std::to_string(i) + "]");
                    return false;
                }
                std::string seg = ps[i].get<std::string>();
                if (seg.empty())
                {
                    AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Path segment must not be empty", path + ".pathSegments[" + std::to_string(i) + "]");
                    return false;
                }
                r.PathSegments.push_back(std::move(seg));
            }
            r.DisplayName = dn.get<std::string>();
            if (!r.IsValid())
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "BoneRef path is invalid", path);
                return false;
            }
            out = std::move(r);
            return true;
        }

        bool ParseSemanticRoleKey(const json& j, const std::string& path, SemanticRoleKey& out, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (!RequireObject(j, path, errors)) return false;
            if (!RejectUnknownKeys(j, {"role","laterality","index"}, path, errors)) return false;
            if (!HasKey(j, "role") || !HasKey(j, "laterality") || !HasKey(j, "index"))
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "SemanticRoleKey requires role, laterality, index", path);
                return false;
            }
            if (!j["role"].is_string() || !j["laterality"].is_string())
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "SemanticRoleKey role/laterality must be strings", path);
                return false;
            }
            SemanticRoleKey k;
            k.Role = SemanticRole(j["role"].get<std::string>());
            if (!ParseLaterality(j["laterality"].get<std::string>(), k.Lat))
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::UnknownEnumValue, "Unknown laterality", path + ".laterality");
                return false;
            }
            const json& idx = j["index"];
            if (idx.is_null()) k.Index = std::nullopt;
            else if (idx.is_number_unsigned()) k.Index = idx.get<std::uint32_t>();
            else if (idx.is_number_integer() && idx.get<std::int64_t>() >= 0)
                k.Index = static_cast<std::uint32_t>(idx.get<std::int64_t>());
            else
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "SemanticRoleKey index must be null or unsigned integer", path + ".index");
                return false;
            }
            if (!k.IsValid())
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "SemanticRoleKey is invalid", path);
                return false;
            }
            out = std::move(k);
            return true;
        }

        json SerializeAuxReference(const AuxiliaryBoneReference& ref)
        {
            json j = json::object();
            if (std::holds_alternative<BoneRef>(ref))
            {
                j["type"] = "BoneRef";
                j["boneRef"] = SerializeBoneRef(std::get<BoneRef>(ref));
            }
            else
            {
                j["type"] = "SemanticRoleKey";
                j["semanticRoleKey"] = SerializeSemanticRoleKey(std::get<SemanticRoleKey>(ref));
            }
            return j;
        }

        bool ParseAuxReference(const json& j, const std::string& path, AuxiliaryBoneReference& out, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (!RequireObject(j, path, errors)) return false;
            if (!RejectUnknownKeys(j, {"type","boneRef","semanticRoleKey"}, path, errors)) return false;
            if (!HasKey(j, "type"))
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "Auxiliary reference requires type", path);
                return false;
            }
            if (!j["type"].is_string())
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "Auxiliary reference type must be string", path + ".type");
                return false;
            }
            const std::string type = j["type"].get<std::string>();
            if (type == "BoneRef")
            {
                if (!HasKey(j, "boneRef")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "Missing boneRef", path); return false; }
                BoneRef b;
                if (!ParseBoneRef(j["boneRef"], path + ".boneRef", b, errors)) return false;
                out = b;
                return true;
            }
            if (type == "SemanticRoleKey")
            {
                if (!HasKey(j, "semanticRoleKey")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "Missing semanticRoleKey", path); return false; }
                SemanticRoleKey k;
                if (!ParseSemanticRoleKey(j["semanticRoleKey"], path + ".semanticRoleKey", k, errors)) return false;
                out = k;
                return true;
            }
            AddErr(errors, SkeletonProfileSerializationErrorKind::UnknownEnumValue, "Unknown auxiliary reference type: " + type, path + ".type");
            return false;
        }

        json SerializeProfile(const SkeletonProfile& profile)
        {
            json root = json::object();
            root["format"] = kFormat;
            root["schemaVersion"] = json::object({{"major", kSchemaMajor}, {"minor", kSchemaMinor}});

            json p = json::object();
            p["name"] = profile.Name;
            p["id"] = profile.Id;
            p["description"] = profile.Description;
            p["author"] = profile.Author;
            p["version"] = json::object({{"major", profile.Version.Major}, {"minor", profile.Version.Minor}});
            root["profile"] = std::move(p);

            root["boneRefs"] = json::array();
            for (const BoneRef& b : profile.BoneRefs) root["boneRefs"].push_back(SerializeBoneRef(b));

            root["semanticAssociations"] = json::array();
            for (const SemanticBoneAssociation& a : profile.SemanticAssociations)
            {
                json j = json::object();
                j["key"] = SerializeSemanticRoleKey(a.Key);
                j["boneRef"] = SerializeBoneRef(a.Bone);
                root["semanticAssociations"].push_back(std::move(j));
            }

            root["bodyGroups"] = json::array();
            for (const BodyGroup& g : profile.BodyGroups)
            {
                json j = json::object();
                j["id"] = g.Id;
                j["name"] = g.Name;
                j["bones"] = json::array();
                for (const BoneRef& b : g.Bones) j["bones"].push_back(SerializeBoneRef(b));
                root["bodyGroups"].push_back(std::move(j));
            }

            root["boneTypeClassifications"] = json::array();
            for (const BoneTypeClassification& c : profile.BoneTypeClassifications)
            {
                json j = json::object();
                j["boneRef"] = SerializeBoneRef(c.Bone);
                j["boneType"] = BoneTypeToStr(c.Type);
                root["boneTypeClassifications"].push_back(std::move(j));
            }

            root["deformationChains"] = json::array();
            for (const DeformationChain& chain : profile.DeformationChains)
            {
                json j = json::object();
                j["id"] = chain.Id;
                j["name"] = chain.Name;
                j["mainBones"] = json::array();
                for (const BoneRef& b : chain.MainBones) j["mainBones"].push_back(SerializeBoneRef(b));
                j["segments"] = json::array();
                for (const DeformationChainSegment& seg : chain.Segments)
                {
                    json sj = json::object();
                    sj["startBone"] = SerializeBoneRef(seg.StartBone);
                    sj["endBone"] = SerializeBoneRef(seg.EndBone);
                    sj["auxiliaries"] = json::array();
                    for (const AuxiliaryBoneWeight& aux : seg.Auxiliaries)
                    {
                        json aj = json::object();
                        aj["boneRef"] = SerializeBoneRef(aux.Bone);
                        aj["boneType"] = BoneTypeToStr(aux.Type);
                        aj["weight"] = aux.Weight;
                        sj["auxiliaries"].push_back(std::move(aj));
                    }
                    j["segments"].push_back(std::move(sj));
                }
                root["deformationChains"].push_back(std::move(j));
            }

            root["auxiliaryClassifications"] = json::array();
            for (const AuxiliaryBoneClassification& c : profile.AuxiliaryBoneClassifications)
            {
                json j = json::object();
                j["boneRef"] = SerializeBoneRef(c.Bone);
                j["auxiliaryBoneType"] = AuxTypeToStr(c.Type);
                if (c.Reference.has_value()) j["reference"] = SerializeAuxReference(*c.Reference);
                else j["reference"] = nullptr;
                if (c.SecondaryGroupId.has_value()) j["secondaryGroupId"] = *c.SecondaryGroupId;
                else j["secondaryGroupId"] = nullptr;
                root["auxiliaryClassifications"].push_back(std::move(j));
            }

            // 08-167 corrective drivers (additive, optional for old profiles)
            root["correctiveBoneDrivers"] = json::array();
            for (const CorrectiveBoneDriverConfig& d : profile.CorrectiveBoneDrivers)
            {
                json j = json::object();
                j["id"] = d.Id;
                j["correctiveBone"] = SerializeBoneRef(d.CorrectiveBone);
                j["driverRole"] = SerializeSemanticRoleKey(d.DriverRole);
                j["measurementAxisLocal"] = {d.MeasurementAxisLocal.x, d.MeasurementAxisLocal.y, d.MeasurementAxisLocal.z};
                j["maxRotationDelta"] = {d.MaxRotationDelta.w, d.MaxRotationDelta.x, d.MaxRotationDelta.y, d.MaxRotationDelta.z};
                j["enabled"] = d.Enabled;
                j["curve"] = json::array();
                for (const auto& p : d.Curve)
                    j["curve"].push_back({{"angleDegrees", p.AngleDegrees}, {"weight", p.Weight}});
                root["correctiveBoneDrivers"].push_back(std::move(j));
            }

            // 08-171 secondary motion groups (config only, optional for old profiles)
            root["secondaryMotionGroups"] = json::array();
            for (const SecondaryMotionGroup& g : profile.SecondaryMotionGroups)
            {
                json j = json::object();
                j["id"] = g.Id;
                j["type"] = std::string(ToString(g.Type));
                j["enabled"] = g.Enabled;
                j["stiffness"] = g.Stiffness;
                j["damping"] = g.Damping;
                j["gravity"] = {g.GravityX, g.GravityY, g.GravityZ};
                j["limits"] = json::object({{"maxAngleDegrees", g.Limits.MaxAngleDegrees}});
                j["chains"] = json::array();
                for (const SecondaryMotionChain& chain : g.Chains)
                {
                    json cj = json::object();
                    cj["id"] = chain.Id;
                    cj["bones"] = json::array();
                    for (const BoneRef& b : chain.Bones) cj["bones"].push_back(SerializeBoneRef(b));
                    j["chains"].push_back(std::move(cj));
                }
                root["secondaryMotionGroups"].push_back(std::move(j));
            }

            // 08-174: sockets (optional; old profiles omit)
            root["sockets"] = json::array();
            for (const SkeletonSocket& s : profile.Sockets)
            {
                json j = json::object();
                j["id"] = s.Id;
                j["reference"] = SerializeAuxReference(s.Reference);
                j["localPosition"] = {s.LocalPosition.x, s.LocalPosition.y, s.LocalPosition.z};
                j["localRotation"] = {s.LocalRotation.w, s.LocalRotation.x, s.LocalRotation.y, s.LocalRotation.z}; // w,x,y,z
                j["localScale"] = {s.LocalScale.x, s.LocalScale.y, s.LocalScale.z};
                root["sockets"].push_back(std::move(j));
            }

            return root;
        }

        bool ParseProfile(const json& root, SkeletonProfile& outProfile, std::vector<SkeletonProfileSerializationError>& errors)
        {
            if (!RejectUnknownKeys(root, {"format","schemaVersion","profile","boneRefs","semanticAssociations","bodyGroups","boneTypeClassifications","deformationChains","auxiliaryClassifications","correctiveBoneDrivers","secondaryMotionGroups","sockets"}, "", errors)) return false;
            // format
            if (!HasKey(root, "format")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "Missing format", "format"); return false; }
            if (!root["format"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "format must be string", "format"); return false; }
            if (root["format"].get<std::string>() != kFormat)
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFormat, "Unsupported format identifier", "format");
                return false;
            }

            // schemaVersion
            if (!HasKey(root, "schemaVersion")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "Missing schemaVersion", "schemaVersion"); return false; }
            const json& sv = root["schemaVersion"];
            if (!RequireObject(sv, "schemaVersion", errors)) return false;
            if (!RejectUnknownKeys(sv, {"major","minor"}, "schemaVersion", errors)) return false;
            if (!HasKey(sv, "major") || !HasKey(sv, "minor")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "schemaVersion requires major and minor", "schemaVersion"); return false; }
            if (!sv["major"].is_number_integer() || !sv["minor"].is_number_integer()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "schemaVersion major/minor must be integers", "schemaVersion"); return false; }
            const int major = sv["major"].get<int>();
            const int minor = sv["minor"].get<int>();
            if (major != kSchemaMajor)
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::UnsupportedMajorVersion, "Unsupported schema major version: " + std::to_string(major), "schemaVersion.major");
                return false;
            }
            if (minor != kSchemaMinor)
            {
                AddErr(errors, SkeletonProfileSerializationErrorKind::UnsupportedMinorVersion, "Unsupported schema minor version: " + std::to_string(minor), "schemaVersion.minor");
                return false;
            }

            const char* requiredTop[] = {"format","schemaVersion","profile","boneRefs","semanticAssociations","bodyGroups","boneTypeClassifications","deformationChains","auxiliaryClassifications"};
            for (const char* k : requiredTop)
                if (!HasKey(root, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("Missing required field: ") + k, k); return false; }

            // profile metadata
            const json& p = root["profile"];
            if (!RequireObject(p, "profile", errors)) return false;
            if (!RejectUnknownKeys(p, {"name","id","description","author","version"}, "profile", errors)) return false;
            for (const char* k : {"name","id","description","author","version"})
                if (!HasKey(p, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("Missing profile field: ") + k, std::string("profile.") + k); return false; }
            if (!p["name"].is_string() || !p["id"].is_string() || !p["description"].is_string() || !p["author"].is_string())
            { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "profile metadata fields must be strings", "profile"); return false; }
            if (!RequireObject(p["version"], "profile.version", errors)) return false;
            if (!RejectUnknownKeys(p["version"], {"major","minor"}, "profile.version", errors)) return false;
            if (!HasKey(p["version"], "major") || !HasKey(p["version"], "minor") || !p["version"]["major"].is_number_integer() || !p["version"]["minor"].is_number_integer())
            { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "profile.version major/minor must be integers", "profile.version"); return false; }

            SkeletonProfile prof;
            prof.Name = p["name"].get<std::string>();
            prof.Id = p["id"].get<std::string>();
            prof.Description = p["description"].get<std::string>();
            prof.Author = p["author"].get<std::string>();
            prof.Version.Major = p["version"]["major"].get<std::uint32_t>();
            prof.Version.Minor = p["version"]["minor"].get<std::uint32_t>();

            // boneRefs
            if (!RequireArray(root["boneRefs"], "boneRefs", errors)) return false;
            for (std::size_t i = 0; i < root["boneRefs"].size(); ++i)
            {
                BoneRef b;
                if (!ParseBoneRef(root["boneRefs"][i], "boneRefs[" + std::to_string(i) + "]", b, errors)) return false;
                prof.BoneRefs.push_back(std::move(b));
            }

            // semanticAssociations
            if (!RequireArray(root["semanticAssociations"], "semanticAssociations", errors)) return false;
            for (std::size_t i = 0; i < root["semanticAssociations"].size(); ++i)
            {
                const json& a = root["semanticAssociations"][i];
                const std::string ap = "semanticAssociations[" + std::to_string(i) + "]";
                if (!RequireObject(a, ap, errors)) return false;
                if (!RejectUnknownKeys(a, {"key","boneRef"}, ap, errors)) return false;
                if (!HasKey(a, "key") || !HasKey(a, "boneRef")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "semantic association requires key and boneRef", ap); return false; }
                SemanticRoleKey k; BoneRef b;
                if (!ParseSemanticRoleKey(a["key"], ap + ".key", k, errors)) return false;
                if (!ParseBoneRef(a["boneRef"], ap + ".boneRef", b, errors)) return false;
                // use direct insertion? but we need to preserve behavior; AddSemanticAssociation rejects duplicates
                if (prof.FindSemanticAssociation(k) != nullptr)
                { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate semantic role key", ap); return false; }
                prof.SemanticAssociations.push_back({k, b});
            }

            // bodyGroups
            if (!RequireArray(root["bodyGroups"], "bodyGroups", errors)) return false;
            for (std::size_t i = 0; i < root["bodyGroups"].size(); ++i)
            {
                const json& g = root["bodyGroups"][i];
                const std::string gp = "bodyGroups[" + std::to_string(i) + "]";
                if (!RequireObject(g, gp, errors)) return false;
                if (!RejectUnknownKeys(g, {"id","name","bones"}, gp, errors)) return false;
                if (!HasKey(g, "id") || !HasKey(g, "name") || !HasKey(g, "bones")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "bodyGroup requires id,name,bones", gp); return false; }
                if (!g["id"].is_string() || !g["name"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "bodyGroup id/name must be strings", gp); return false; }
                if (!RequireArray(g["bones"], gp + ".bones", errors)) return false;
                BodyGroup bg;
                bg.Id = g["id"].get<std::string>();
                bg.Name = g["name"].get<std::string>();
                if (bg.Id.empty() || bg.Name.empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "bodyGroup id/name must not be empty", gp); return false; }
                if (prof.HasBodyGroup(bg.Id)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate body group id: " + bg.Id, gp + ".id"); return false; }
                for (std::size_t bi = 0; bi < g["bones"].size(); ++bi)
                {
                    BoneRef b;
                    if (!ParseBoneRef(g["bones"][bi], gp + ".bones[" + std::to_string(bi) + "]", b, errors)) return false;
                    for (const BoneRef& existing : bg.Bones)
                        if (existing == b) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate bone in body group", gp + ".bones[" + std::to_string(bi) + "]"); return false; }
                    bg.Bones.push_back(std::move(b));
                }
                prof.BodyGroups.push_back(std::move(bg));
            }

            // boneTypeClassifications
            if (!RequireArray(root["boneTypeClassifications"], "boneTypeClassifications", errors)) return false;
            for (std::size_t i = 0; i < root["boneTypeClassifications"].size(); ++i)
            {
                const json& c = root["boneTypeClassifications"][i];
                const std::string cp = "boneTypeClassifications[" + std::to_string(i) + "]";
                if (!RequireObject(c, cp, errors)) return false;
                if (!RejectUnknownKeys(c, {"boneRef","boneType"}, cp, errors)) return false;
                if (!HasKey(c, "boneRef") || !HasKey(c, "boneType")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "boneTypeClassification requires boneRef,boneType", cp); return false; }
                if (!c["boneType"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "boneType must be string", cp + ".boneType"); return false; }
                BoneRef b; BoneType bt;
                if (!ParseBoneRef(c["boneRef"], cp + ".boneRef", b, errors)) return false;
                if (!ParseBoneType(c["boneType"].get<std::string>(), bt)) { AddErr(errors, SkeletonProfileSerializationErrorKind::UnknownEnumValue, "Unknown boneType", cp + ".boneType"); return false; }
                if (bt == BoneType::Unclassified) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Unclassified must not be explicitly serialized", cp + ".boneType"); return false; }
                if (prof.HasExplicitBoneType(b)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate bone type classification", cp); return false; }
                prof.BoneTypeClassifications.push_back({b, bt});
            }

            // deformationChains
            if (!RequireArray(root["deformationChains"], "deformationChains", errors)) return false;
            for (std::size_t i = 0; i < root["deformationChains"].size(); ++i)
            {
                const json& c = root["deformationChains"][i];
                const std::string cp = "deformationChains[" + std::to_string(i) + "]";
                if (!RequireObject(c, cp, errors)) return false;
                if (!RejectUnknownKeys(c, {"id","name","mainBones","segments"}, cp, errors)) return false;
                for (const char* k : {"id","name","mainBones","segments"})
                    if (!HasKey(c, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("deformationChain missing ") + k, cp); return false; }
                if (!c["id"].is_string() || !c["name"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "deformationChain id/name must be strings", cp); return false; }
                if (!RequireArray(c["mainBones"], cp + ".mainBones", errors)) return false;
                if (!RequireArray(c["segments"], cp + ".segments", errors)) return false;
                DeformationChain chain;
                chain.Id = c["id"].get<std::string>();
                chain.Name = c["name"].get<std::string>();
                if (chain.Id.empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "deformationChain id must not be empty", cp + ".id"); return false; }
                if (prof.HasDeformationChain(chain.Id)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate deformationChain id", cp + ".id"); return false; }
                for (std::size_t bi = 0; bi < c["mainBones"].size(); ++bi)
                {
                    BoneRef b;
                    if (!ParseBoneRef(c["mainBones"][bi], cp + ".mainBones[" + std::to_string(bi) + "]", b, errors)) return false;
                    chain.MainBones.push_back(std::move(b));
                }
                for (std::size_t si = 0; si < c["segments"].size(); ++si)
                {
                    const json& s = c["segments"][si];
                    const std::string sp = cp + ".segments[" + std::to_string(si) + "]";
                    if (!RequireObject(s, sp, errors)) return false;
                    if (!RejectUnknownKeys(s, {"startBone","endBone","auxiliaries"}, sp, errors)) return false;
                    for (const char* k : {"startBone","endBone","auxiliaries"})
                        if (!HasKey(s, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("segment missing ") + k, sp); return false; }
                    DeformationChainSegment seg;
                    if (!ParseBoneRef(s["startBone"], sp + ".startBone", seg.StartBone, errors)) return false;
                    if (!ParseBoneRef(s["endBone"], sp + ".endBone", seg.EndBone, errors)) return false;
                    if (!RequireArray(s["auxiliaries"], sp + ".auxiliaries", errors)) return false;
                    for (std::size_t ai = 0; ai < s["auxiliaries"].size(); ++ai)
                    {
                        const json& a = s["auxiliaries"][ai];
                        const std::string ap = sp + ".auxiliaries[" + std::to_string(ai) + "]";
                        if (!RequireObject(a, ap, errors)) return false;
                        if (!RejectUnknownKeys(a, {"boneRef","boneType","weight"}, ap, errors)) return false;
                        if (!HasKey(a, "boneRef") || !HasKey(a, "boneType") || !HasKey(a, "weight")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "auxiliary requires boneRef,boneType,weight", ap); return false; }
                        if (!a["boneType"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "auxiliary boneType must be string", ap + ".boneType"); return false; }
                        if (!a["weight"].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "auxiliary weight must be number", ap + ".weight"); return false; }
                        AuxiliaryBoneWeight aw;
                        if (!ParseBoneRef(a["boneRef"], ap + ".boneRef", aw.Bone, errors)) return false;
                        if (!ParseBoneType(a["boneType"].get<std::string>(), aw.Type)) { AddErr(errors, SkeletonProfileSerializationErrorKind::UnknownEnumValue, "Unknown auxiliary boneType", ap + ".boneType"); return false; }
                        const double w = a["weight"].get<double>();
                        if (!std::isfinite(w) || w < 0.0 || w > 1.0) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "auxiliary weight must be finite and in [0,1]", ap + ".weight"); return false; }
                        aw.Weight = static_cast<float>(w);
                        seg.Auxiliaries.push_back(std::move(aw));
                    }
                    chain.Segments.push_back(std::move(seg));
                }
                if (!prof.AddDeformationChain(chain))
                { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Invalid deformation chain: " + chain.Id, cp); return false; }
            }

            // auxiliaryClassifications
            if (!RequireArray(root["auxiliaryClassifications"], "auxiliaryClassifications", errors)) return false;
            for (std::size_t i = 0; i < root["auxiliaryClassifications"].size(); ++i)
            {
                const json& c = root["auxiliaryClassifications"][i];
                const std::string cp = "auxiliaryClassifications[" + std::to_string(i) + "]";
                if (!RequireObject(c, cp, errors)) return false;
                if (!RejectUnknownKeys(c, {"boneRef","auxiliaryBoneType","reference","secondaryGroupId"}, cp, errors)) return false;
                for (const char* k : {"boneRef","auxiliaryBoneType","reference","secondaryGroupId"})
                    if (!HasKey(c, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("auxiliaryClassification missing ") + k, cp); return false; }
                if (!c["auxiliaryBoneType"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "auxiliaryBoneType must be string", cp + ".auxiliaryBoneType"); return false; }
                BoneRef b; AuxiliaryBoneType at;
                if (!ParseBoneRef(c["boneRef"], cp + ".boneRef", b, errors)) return false;
                if (!ParseAuxType(c["auxiliaryBoneType"].get<std::string>(), at)) { AddErr(errors, SkeletonProfileSerializationErrorKind::UnknownEnumValue, "Unknown auxiliaryBoneType", cp + ".auxiliaryBoneType"); return false; }
                std::optional<AuxiliaryBoneReference> ref;
                if (!c["reference"].is_null())
                {
                    AuxiliaryBoneReference ar;
                    if (!ParseAuxReference(c["reference"], cp + ".reference", ar, errors)) return false;
                    ref = ar;
                }
                std::optional<std::string> sg;
                if (c["secondaryGroupId"].is_null()) sg = std::nullopt;
                else if (c["secondaryGroupId"].is_string()) sg = c["secondaryGroupId"].get<std::string>();
                else { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "secondaryGroupId must be string or null", cp + ".secondaryGroupId"); return false; }
                if (!prof.RegisterAuxiliaryBone(b, at, ref, sg))
                { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Invalid auxiliary classification for " + b.ToPathString(), cp); return false; }
            }

            // correctiveBoneDrivers (08-167, optional for backward compatibility)
            if (HasKey(root, "correctiveBoneDrivers"))
            {
                if (!RequireArray(root["correctiveBoneDrivers"], "correctiveBoneDrivers", errors)) return false;
                for (std::size_t i = 0; i < root["correctiveBoneDrivers"].size(); ++i)
                {
                    const json& c = root["correctiveBoneDrivers"][i];
                    const std::string cp = "correctiveBoneDrivers[" + std::to_string(i) + "]";
                    if (!RequireObject(c, cp, errors)) return false;
                    if (!RejectUnknownKeys(c, {"id","correctiveBone","driverRole","measurementAxisLocal","curve","maxRotationDelta","enabled"}, cp, errors)) return false;
                    for (const char* k : {"id","correctiveBone","driverRole","measurementAxisLocal","curve","maxRotationDelta","enabled"})
                        if (!HasKey(c, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("correctiveBoneDriver missing ") + k, cp); return false; }

                    CorrectiveBoneDriverConfig d;
                    if (!c["id"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "id must be string", cp + ".id"); return false; }
                    d.Id = c["id"].get<std::string>();
                    if (d.Id.empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "id must not be empty", cp + ".id"); return false; }

                    if (!ParseBoneRef(c["correctiveBone"], cp + ".correctiveBone", d.CorrectiveBone, errors)) return false;
                    if (!ParseSemanticRoleKey(c["driverRole"], cp + ".driverRole", d.DriverRole, errors)) return false;

                    if (!RequireArray(c["measurementAxisLocal"], cp + ".measurementAxisLocal", errors)) return false;
                    if (c["measurementAxisLocal"].size() != 3) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "measurementAxisLocal must have 3 elements", cp + ".measurementAxisLocal"); return false; }
                    for (int ax = 0; ax < 3; ++ax)
                    {
                        if (!c["measurementAxisLocal"][ax].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "measurementAxisLocal element must be number", cp + ".measurementAxisLocal[" + std::to_string(ax) + "]"); return false; }
                        float v = c["measurementAxisLocal"][ax].get<float>();
                        if (!std::isfinite(v)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "measurementAxisLocal element must be finite", cp + ".measurementAxisLocal[" + std::to_string(ax) + "]"); return false; }
                        if (ax == 0) d.MeasurementAxisLocal.x = v;
                        if (ax == 1) d.MeasurementAxisLocal.y = v;
                        if (ax == 2) d.MeasurementAxisLocal.z = v;
                    }
                    const float axisLen = glm::length(d.MeasurementAxisLocal);
                    if (!std::isfinite(axisLen) || axisLen <= 1e-6f) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "measurementAxisLocal must be non-zero finite vector", cp + ".measurementAxisLocal"); return false; }

                    if (!RequireArray(c["maxRotationDelta"], cp + ".maxRotationDelta", errors)) return false;
                    if (c["maxRotationDelta"].size() != 4) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "maxRotationDelta must have 4 elements [w,x,y,z]", cp + ".maxRotationDelta"); return false; }
                    float qv[4] = {1,0,0,0};
                    for (int qi = 0; qi < 4; ++qi)
                    {
                        if (!c["maxRotationDelta"][qi].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "maxRotationDelta element must be number", cp + ".maxRotationDelta[" + std::to_string(qi) + "]"); return false; }
                        qv[qi] = c["maxRotationDelta"][qi].get<float>();
                        if (!std::isfinite(qv[qi])) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "maxRotationDelta element must be finite", cp + ".maxRotationDelta[" + std::to_string(qi) + "]"); return false; }
                    }
                    d.MaxRotationDelta = glm::quat(qv[0], qv[1], qv[2], qv[3]);
                    if (!std::isfinite(glm::length(d.MaxRotationDelta)) || glm::length(d.MaxRotationDelta) <= 1e-6f)
                    { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "maxRotationDelta must be a valid normalizable quaternion", cp + ".maxRotationDelta"); return false; }

                    if (!c["enabled"].is_boolean()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "enabled must be boolean", cp + ".enabled"); return false; }
                    d.Enabled = c["enabled"].get<bool>();

                    if (!RequireArray(c["curve"], cp + ".curve", errors)) return false;
                    for (std::size_t pi = 0; pi < c["curve"].size(); ++pi)
                    {
                        const json& p = c["curve"][pi];
                        const std::string pp = cp + ".curve[" + std::to_string(pi) + "]";
                        if (!RequireObject(p, pp, errors)) return false;
                        if (!RejectUnknownKeys(p, {"angleDegrees","weight"}, pp, errors)) return false;
                        for (const char* k : {"angleDegrees","weight"})
                            if (!HasKey(p, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("curve point missing ") + k, pp); return false; }
                        if (!p["angleDegrees"].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "angleDegrees must be number", pp + ".angleDegrees"); return false; }
                        if (!p["weight"].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "weight must be number", pp + ".weight"); return false; }
                        CorrectiveDriverCurvePoint pt;
                        pt.AngleDegrees = p["angleDegrees"].get<float>();
                        pt.Weight = p["weight"].get<float>();
                        if (!std::isfinite(pt.AngleDegrees) || !std::isfinite(pt.Weight))
                        { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "curve point values must be finite", pp); return false; }
                        if (pt.Weight < 0.0f || pt.Weight > 1.0f)
                        { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "curve point weight must be in [0,1]", pp + ".weight"); return false; }
                        d.Curve.push_back(pt);
                    }
                    if (!CorrectiveDriverRules::IsValidCurve(d.Curve))
                    { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "curve must have >=2 points, strictly ascending angleDegrees, valid weights", cp + ".curve"); return false; }

                    prof.CorrectiveBoneDrivers.push_back(std::move(d));
                }
            }

            // secondaryMotionGroups (08-171, optional for backward compatibility)
            if (HasKey(root, "secondaryMotionGroups"))
            {
                if (!RequireArray(root["secondaryMotionGroups"], "secondaryMotionGroups", errors)) return false;
                for (std::size_t i = 0; i < root["secondaryMotionGroups"].size(); ++i)
                {
                    const json& g = root["secondaryMotionGroups"][i];
                    const std::string gp = "secondaryMotionGroups[" + std::to_string(i) + "]";
                    if (!RequireObject(g, gp, errors)) return false;
                    if (!RejectUnknownKeys(g, {"id","type","enabled","stiffness","damping","gravity","limits","chains"}, gp, errors)) return false;
                    for (const char* k : {"id","type","enabled","stiffness","damping","gravity","limits","chains"})
                        if (!HasKey(g, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("secondaryMotionGroup missing ") + k, gp); return false; }

                    SecondaryMotionGroup group;
                    if (!g["id"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "id must be string", gp + ".id"); return false; }
                    group.Id = g["id"].get<std::string>();
                    if (group.Id.empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "id must not be empty", gp + ".id"); return false; }

                    if (!g["type"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "type must be string", gp + ".type"); return false; }
                    if (!ParseSecondaryMotionGroupType(g["type"].get<std::string>(), group.Type)) { AddErr(errors, SkeletonProfileSerializationErrorKind::UnknownEnumValue, "Unknown secondaryMotionGroup type", gp + ".type"); return false; }

                    if (!g["enabled"].is_boolean()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "enabled must be boolean", gp + ".enabled"); return false; }
                    group.Enabled = g["enabled"].get<bool>();

                    if (!g["stiffness"].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "stiffness must be number", gp + ".stiffness"); return false; }
                    if (!g["damping"].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "damping must be number", gp + ".damping"); return false; }
                    group.Stiffness = g["stiffness"].get<float>();
                    group.Damping = g["damping"].get<float>();
                    if (!std::isfinite(group.Stiffness) || group.Stiffness < 0.0f || group.Stiffness > 1.0f)
                    { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "stiffness must be finite and in [0,1]", gp + ".stiffness"); return false; }
                    if (!std::isfinite(group.Damping) || group.Damping < 0.0f || group.Damping > 1.0f)
                    { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "damping must be finite and in [0,1]", gp + ".damping"); return false; }

                    if (!RequireArray(g["gravity"], gp + ".gravity", errors)) return false;
                    if (g["gravity"].size() != 3) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "gravity must have 3 elements", gp + ".gravity"); return false; }
                    for (int gi = 0; gi < 3; ++gi)
                    {
                        if (!g["gravity"][gi].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "gravity element must be number", gp + ".gravity[" + std::to_string(gi) + "]"); return false; }
                        float gv = g["gravity"][gi].get<float>();
                        if (!std::isfinite(gv)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "gravity element must be finite", gp + ".gravity[" + std::to_string(gi) + "]"); return false; }
                        if (gi == 0) group.GravityX = gv; else if (gi == 1) group.GravityY = gv; else group.GravityZ = gv;
                    }

                    if (!RequireObject(g["limits"], gp + ".limits", errors)) return false;
                    if (!RejectUnknownKeys(g["limits"], {"maxAngleDegrees"}, gp + ".limits", errors)) return false;
                    if (!HasKey(g["limits"], "maxAngleDegrees")) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, "limits.maxAngleDegrees is required", gp + ".limits.maxAngleDegrees"); return false; }
                    if (!g["limits"]["maxAngleDegrees"].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "maxAngleDegrees must be number", gp + ".limits.maxAngleDegrees"); return false; }
                    group.Limits.MaxAngleDegrees = g["limits"]["maxAngleDegrees"].get<float>();
                    if (!std::isfinite(group.Limits.MaxAngleDegrees) || group.Limits.MaxAngleDegrees < 0.0f || group.Limits.MaxAngleDegrees > 180.0f)
                    { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "maxAngleDegrees must be finite and in [0,180]", gp + ".limits.maxAngleDegrees"); return false; }

                    if (!RequireArray(g["chains"], gp + ".chains", errors)) return false;
                    if (g["chains"].empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "secondaryMotionGroup must have at least one chain", gp + ".chains"); return false; }
                    for (std::size_t ci = 0; ci < g["chains"].size(); ++ci)
                    {
                        const json& cj = g["chains"][ci];
                        const std::string cp = gp + ".chains[" + std::to_string(ci) + "]";
                        if (!RequireObject(cj, cp, errors)) return false;
                        if (!RejectUnknownKeys(cj, {"id","bones"}, cp, errors)) return false;
                        for (const char* k : {"id","bones"}) if (!HasKey(cj, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("chain missing ") + k, cp); return false; }
                        SecondaryMotionChain chain;
                        if (!cj["id"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "chain id must be string", cp + ".id"); return false; }
                        chain.Id = cj["id"].get<std::string>();
                        if (chain.Id.empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "chain id must not be empty", cp + ".id"); return false; }
                        if (!RequireArray(cj["bones"], cp + ".bones", errors)) return false;
                        if (cj["bones"].empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "chain must have at least one bone", cp + ".bones"); return false; }
                        for (std::size_t bi = 0; bi < cj["bones"].size(); ++bi)
                        {
                            BoneRef b;
                            if (!ParseBoneRef(cj["bones"][bi], cp + ".bones[" + std::to_string(bi) + "]", b, errors)) return false;
                            if (!b.IsValid()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "invalid BoneRef in secondary motion chain", cp + ".bones[" + std::to_string(bi) + "]"); return false; }
                            chain.Bones.push_back(std::move(b));
                        }
                        group.Chains.push_back(std::move(chain));
                    }

                    if (!group.IsValidConfig()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Invalid secondary motion group config: " + group.Id, gp); return false; }
                    if (prof.HasSecondaryMotionGroup(group.Id)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate secondary motion group id: " + group.Id, gp + ".id"); return false; }
                    // cross-group bone conflict
                    for (const auto& other : prof.SecondaryMotionGroups)
                    {
                        for (const auto& ca : group.Chains)
                            for (const auto& ba : ca.Bones)
                                for (const auto& cb : other.Chains)
                                    for (const auto& bb : cb.Bones)
                                        if (ba == bb) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Secondary motion bone shared across groups: " + ba.ToPathString(), gp); return false; }
                    }
                    // aux type compatibility
                    for (const auto& cch : group.Chains)
                    {
                        for (const auto& b : cch.Bones)
                        {
                            const AuxiliaryBoneClassification* ac = prof.GetAuxiliaryBoneClassification(b);
                            if (ac != nullptr && !SecondaryMotionGroupTypeMatchesAuxiliary(ac->Type, group.Type))
                            {
                                AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Secondary motion group bone has incompatible auxiliary type: " + b.ToPathString(), gp);
                                return false;
                            }
                        }
                    }

                    prof.SecondaryMotionGroups.push_back(std::move(group));
                }
            }

            // sockets (08-174, optional for backward compatibility)
            if (HasKey(root, "sockets"))
            {
                if (!RequireArray(root["sockets"], "sockets", errors)) return false;
                for (std::size_t i = 0; i < root["sockets"].size(); ++i)
                {
                    const json& sj = root["sockets"][i];
                    const std::string sp = "sockets[" + std::to_string(i) + "]";
                    if (!RequireObject(sj, sp, errors)) return false;
                    if (!RejectUnknownKeys(sj, {"id","reference","localPosition","localRotation","localScale"}, sp, errors)) return false;
                    for (const char* k : {"id","reference","localPosition","localRotation","localScale"})
                        if (!HasKey(sj, k)) { AddErr(errors, SkeletonProfileSerializationErrorKind::MissingRequiredField, std::string("socket missing ") + k, sp); return false; }

                    SkeletonSocket sock;
                    if (!sj["id"].is_string()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, "id must be string", sp + ".id"); return false; }
                    sock.Id = sj["id"].get<std::string>();
                    if (sock.Id.empty()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "id must not be empty", sp + ".id"); return false; }
                    if (prof.HasSocket(sock.Id)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "Duplicate socket id: " + sock.Id, sp + ".id"); return false; }

                    if (!ParseAuxReference(sj["reference"], sp + ".reference", sock.Reference, errors)) return false;

                    auto parseVec3 = [&](const char* name, glm::vec3& out) -> bool {
                        if (!RequireArray(sj[name], sp + "." + name, errors)) return false;
                        if (sj[name].size() != 3) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, std::string(name) + " must have 3 elements", sp + "." + name); return false; }
                        for (int k = 0; k < 3; ++k)
                        {
                            if (!sj[name][k].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, std::string(name) + " element must be number", sp + "." + name + "[" + std::to_string(k) + "]"); return false; }
                            float v = sj[name][k].get<float>();
                            if (!std::isfinite(v)) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, std::string(name) + " element must be finite", sp + "." + name + "[" + std::to_string(k) + "]"); return false; }
                            out[k] = v;
                        }
                        return true;
                    };
                    auto parseQuatWxyz = [&](const char* name, glm::quat& out) -> bool {
                        if (!RequireArray(sj[name], sp + "." + name, errors)) return false;
                        if (sj[name].size() != 4) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, std::string(name) + " must have 4 elements [w,x,y,z]", sp + "." + name); return false; }
                        float qv[4];
                        for (int k = 0; k < 4; ++k)
                        {
                            if (!sj[name][k].is_number()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidFieldType, std::string(name) + " element must be number", sp + "." + name + "[" + std::to_string(k) + "]"); return false; }
                            qv[k] = sj[name][k].get<float>();
                            if (!std::isfinite(qv[k])) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, std::string(name) + " element must be finite", sp + "." + name + "[" + std::to_string(k) + "]"); return false; }
                        }
                        out = glm::quat(qv[0], qv[1], qv[2], qv[3]); // w,x,y,z
                        const float len = glm::length(out);
                        if (!std::isfinite(len) || len <= 1e-6f) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, std::string(name) + " must be normalizable (non-zero finite quaternion)", sp + "." + name); return false; }
                        out = out / len;
                        return true;
                    };

                    if (!parseVec3("localPosition", sock.LocalPosition)) return false;
                    if (!parseQuatWxyz("localRotation", sock.LocalRotation)) return false;
                    if (!parseVec3("localScale", sock.LocalScale)) return false;
                    if (!sock.HasValidLocalScale()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "localScale components must be non-zero finite", sp + ".localScale"); return false; }
                    if (!sock.IsValid()) { AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidValue, "socket is invalid", sp); return false; }

                    prof.Sockets.push_back(std::move(sock));
                }
            }

            outProfile = std::move(prof);
            return true;
        }

        void ValidateAgainstRig(const SkeletonProfile& profile, const SkeletonProfileRigResolver& resolver,
                                std::vector<SkeletonProfileSerializationError>& errors)
        {
            auto check = [&](const BoneRef& b, const std::string& where) {
                if (!b.IsValid()) return; // structural parse should have caught
                if (!resolver.Contains(b))
                {
                    AddErr(errors, SkeletonProfileSerializationErrorKind::UnresolvableRigReference,
                           "Bone path not found in rig: " + b.ToPathString() + " (" + where + ")", where);
                }
            };

            for (std::size_t i = 0; i < profile.BoneRefs.size(); ++i) check(profile.BoneRefs[i], "boneRefs[" + std::to_string(i) + "]");
            for (std::size_t i = 0; i < profile.SemanticAssociations.size(); ++i) check(profile.SemanticAssociations[i].Bone, "semanticAssociations[" + std::to_string(i) + "].boneRef");
            for (std::size_t i = 0; i < profile.BodyGroups.size(); ++i)
                for (std::size_t j = 0; j < profile.BodyGroups[i].Bones.size(); ++j)
                    check(profile.BodyGroups[i].Bones[j], "bodyGroups[" + std::to_string(i) + "].bones[" + std::to_string(j) + "]");
            for (std::size_t i = 0; i < profile.BoneTypeClassifications.size(); ++i) check(profile.BoneTypeClassifications[i].Bone, "boneTypeClassifications[" + std::to_string(i) + "].boneRef");
            for (std::size_t i = 0; i < profile.DeformationChains.size(); ++i)
            {
                const auto& ch = profile.DeformationChains[i];
                for (std::size_t j = 0; j < ch.MainBones.size(); ++j) check(ch.MainBones[j], "deformationChains[" + std::to_string(i) + "].mainBones[" + std::to_string(j) + "]");
                for (std::size_t si = 0; si < ch.Segments.size(); ++si)
                {
                    check(ch.Segments[si].StartBone, "deformationChains[" + std::to_string(i) + "].segments[" + std::to_string(si) + "].startBone");
                    check(ch.Segments[si].EndBone, "deformationChains[" + std::to_string(i) + "].segments[" + std::to_string(si) + "].endBone");
                    for (std::size_t ai = 0; ai < ch.Segments[si].Auxiliaries.size(); ++ai)
                        check(ch.Segments[si].Auxiliaries[ai].Bone, "deformationChains[" + std::to_string(i) + "].segments[" + std::to_string(si) + "].auxiliaries[" + std::to_string(ai) + "].boneRef");
                }
            }
            for (std::size_t i = 0; i < profile.AuxiliaryBoneClassifications.size(); ++i)
            {
                const auto& a = profile.AuxiliaryBoneClassifications[i];
                check(a.Bone, "auxiliaryClassifications[" + std::to_string(i) + "].boneRef");
                if (a.Reference.has_value() && std::holds_alternative<BoneRef>(*a.Reference))
                    check(std::get<BoneRef>(*a.Reference), "auxiliaryClassifications[" + std::to_string(i) + "].reference.boneRef");
                if (a.Reference.has_value() && std::holds_alternative<SemanticRoleKey>(*a.Reference))
                {
                    const SemanticRoleKey& k = std::get<SemanticRoleKey>(*a.Reference);
                    if (profile.FindSemanticAssociation(k) == nullptr)
                    {
                        AddErr(errors, SkeletonProfileSerializationErrorKind::UnresolvableSemanticReference,
                               "Semantic reference not resolvable in profile: " + k.Role.Key, "auxiliaryClassifications[" + std::to_string(i) + "].reference.semanticRoleKey");
                    }
                }
                if (a.SecondaryGroupId.has_value() && !profile.HasBodyGroup(*a.SecondaryGroupId))
                {
                    AddErr(errors, SkeletonProfileSerializationErrorKind::InvalidReference,
                           "SecondaryGroupId not found: " + *a.SecondaryGroupId, "auxiliaryClassifications[" + std::to_string(i) + "].secondaryGroupId");
                }
            }

            for (std::size_t gi = 0; gi < profile.SecondaryMotionGroups.size(); ++gi)
            {
                const auto& g = profile.SecondaryMotionGroups[gi];
                for (std::size_t ci = 0; ci < g.Chains.size(); ++ci)
                {
                    for (std::size_t bi = 0; bi < g.Chains[ci].Bones.size(); ++bi)
                    {
                        check(g.Chains[ci].Bones[bi],
                              "secondaryMotionGroups[" + std::to_string(gi) + "].chains[" + std::to_string(ci) + "].bones[" + std::to_string(bi) + "]");
                    }
                }
            }

            for (std::size_t i = 0; i < profile.Sockets.size(); ++i)
            {
                const auto& s = profile.Sockets[i];
                if (std::holds_alternative<BoneRef>(s.Reference))
                    check(std::get<BoneRef>(s.Reference), "sockets[" + std::to_string(i) + "].reference.boneRef");
                if (std::holds_alternative<SemanticRoleKey>(s.Reference))
                {
                    const SemanticRoleKey& k = std::get<SemanticRoleKey>(s.Reference);
                    if (profile.FindSemanticAssociation(k) == nullptr)
                    {
                        AddErr(errors, SkeletonProfileSerializationErrorKind::UnresolvableSemanticReference,
                               "Socket semantic reference not resolvable in profile: " + k.Role.Key, "sockets[" + std::to_string(i) + "].reference.semanticRoleKey");
                    }
                }
            }
        }

        std::string DumpCanonical(const json& j)
        {
            // ordered_json preserves insertion order; dump(2) gives stable pretty formatting.
            std::string s = j.dump(2, ' ', false, nlohmann::detail::error_handler_t::strict);
            s += '\n';
            return s;
        }
    } // anonymous namespace

    SkeletonProfileLoadResult<std::string> SkeletonProfileSerializer::Serialize(const SkeletonProfile& profile)
    {
        SkeletonProfileLoadResult<std::string> res;
        try
        {
            json j = SerializeProfile(profile);
            res.Value = DumpCanonical(j);
            res.Ok = true;
        }
        catch (const std::exception& ex)
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::InternalError, std::string("Serialize failed: ") + ex.what());
        }
        return res;
    }

    SkeletonProfileLoadResult<SkeletonProfile> SkeletonProfileSerializer::Deserialize(std::string_view jsonText,
                                                                                       const SkeletonProfileSerializationOptions& options)
    {
        SkeletonProfileLoadResult<SkeletonProfile> res;
        if (jsonText.empty())
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::EmptyDocument, "JSON document is empty");
            return res;
        }

        json root;
        try
        {
            root = json::parse(jsonText);
        }
        catch (const std::exception& ex)
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::MalformedJson, std::string("Malformed JSON: ") + ex.what());
            return res;
        }

        if (!root.is_object())
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::InvalidFormat, "Root must be a JSON object");
            return res;
        }

        SkeletonProfile temp;
        if (!ParseProfile(root, temp, res.Errors))
            return res;

        if (options.RunProfileValidation)
        {
            SkeletonProfileValidator validator;
            ValidationResult vr = validator.Validate(temp, options.ValidationConfig);
            if (vr.HasErrors())
            {
                for (const auto& d : vr.GetDiagnostics())
                {
                    if (d.Severity == ValidationSeverity::Error)
                        AddErr(res.Errors, SkeletonProfileSerializationErrorKind::ValidationFailed, d.Message);
                }
                return res;
            }
        }

        if (options.ValidateAgainstRig)
        {
            ValidateAgainstRig(temp, options.RigResolver, res.Errors);
            if (res.HasErrors())
                return res;
        }

        res.Value = std::move(temp);
        res.Ok = true;
        return res;
    }

    SkeletonProfileSerializationResult SkeletonProfileSerializer::SaveToFile(const SkeletonProfile& profile, const std::filesystem::path& path)
    {
        SkeletonProfileSerializationResult res;
        auto serialized = Serialize(profile);
        if (!serialized.Ok)
        {
            res.Errors = std::move(serialized.Errors);
            return res;
        }

        try
        {
            const std::filesystem::path tmp = path.string() + ".tmp";
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                if (!out.is_open())
                {
                    AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileWriteError, "Failed to open temp file for writing: " + tmp.string());
                    return res;
                }
                out.write(serialized.Value.data(), static_cast<std::streamsize>(serialized.Value.size()));
                out.flush();
                if (!out.good())
                {
                    AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileWriteError, "Failed to write temp file: " + tmp.string());
                    out.close();
                    std::error_code ec; std::filesystem::remove(tmp, ec);
                    return res;
                }
            }
            std::error_code ec;
            std::filesystem::rename(tmp, path, ec);
            if (ec)
            {
                // Windows rename may fail if destination exists. Use backup to avoid losing original.
                const std::filesystem::path backup = path.string() + ".bak";
                std::error_code ecBackup;
                std::filesystem::remove(backup, ecBackup);
                ecBackup.clear();
                bool hadOriginal = std::filesystem::exists(path, ecBackup);
                ecBackup.clear();
                bool backupMade = false;
                if (hadOriginal)
                {
                    std::filesystem::rename(path, backup, ecBackup);
                    if (ecBackup)
                    {
                        AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileWriteError, "Failed to backup destination file: " + path.string() + " (" + ecBackup.message() + ")");
                        std::error_code ec3; std::filesystem::remove(tmp, ec3);
                        return res;
                    }
                    backupMade = true;
                }
                ec.clear();
                std::filesystem::rename(tmp, path, ec);
                if (ec)
                {
                    // Try to restore backup
                    if (backupMade)
                    {
                        std::error_code ecRestore;
                        std::filesystem::rename(backup, path, ecRestore);
                    }
                    AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileWriteError, "Failed to replace destination file: " + path.string() + " (" + ec.message() + ")");
                    std::error_code ec3; std::filesystem::remove(tmp, ec3);
                    return res;
                }
                if (backupMade)
                {
                    std::error_code ecDel; std::filesystem::remove(backup, ecDel);
                }
            }
            res.Ok = true;
        }
        catch (const std::exception& ex)
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileWriteError, std::string("SaveToFile failed: ") + ex.what());
        }
        return res;
    }

    SkeletonProfileLoadResult<SkeletonProfile> SkeletonProfileSerializer::LoadFromFile(const std::filesystem::path& path,
                                                                                       const SkeletonProfileSerializationOptions& options)
    {
        SkeletonProfileLoadResult<SkeletonProfile> res;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileNotFound, "File not found: " + path.string());
            return res;
        }
        if (ec)
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileReadError, "Failed to check file: " + path.string());
            return res;
        }

        std::ifstream in(path, std::ios::binary);
        if (!in.is_open())
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileReadError, "Failed to open file: " + path.string());
            return res;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        if (in.bad())
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::FileReadError, "Failed to read file: " + path.string());
            return res;
        }
        const std::string text = ss.str();
        if (text.empty())
        {
            AddErr(res.Errors, SkeletonProfileSerializationErrorKind::EmptyDocument, "File is empty: " + path.string());
            return res;
        }

        return Deserialize(text, options);
    }
}
