#include "SourceProfile.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_set>

namespace KomaEngine::MotionIO
{
    using KomaEngine::Rig::Laterality;
    using KomaEngine::Rig::SemanticRole;
    using KomaEngine::Rig::SemanticRoleKey;
    namespace SemanticRoles = KomaEngine::Rig::SemanticRoles;
    using nlohmann::json;

    namespace
    {
        std::string TrimAscii(std::string s)
        {
            size_t a = 0; while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r')) ++a;
            size_t b = s.size(); while (b > a && (s[b-1] == ' ' || s[b-1] == '\t' || s[b-1] == '\n' || s[b-1] == '\r')) --b;
            return s.substr(a, b-a);
        }

        std::string LateralityToString(Laterality l)
        {
            switch (l) {
            case Laterality::Left: return "Left";
            case Laterality::Right: return "Right";
            case Laterality::Center: return "Center";
            }
            return "Center";
        }

        bool LateralityFromString(const std::string& s, Laterality& out)
        {
            if (s == "Left") { out = Laterality::Left; return true; }
            if (s == "Right") { out = Laterality::Right; return true; }
            if (s == "Center") { out = Laterality::Center; return true; }
            return false;
        }

        std::string ProvenanceToString(SourceMappingProvenance p)
        {
            switch (p) {
            case SourceMappingProvenance::Observed: return "Observed";
            case SourceMappingProvenance::Derived: return "Derived";
            case SourceMappingProvenance::Proxy: return "Proxy";
            }
            return "Observed";
        }
        bool ProvenanceFromString(const std::string& s, SourceMappingProvenance& out)
        {
            if (s == "Observed") { out = SourceMappingProvenance::Observed; return true; }
            if (s == "Derived") { out = SourceMappingProvenance::Derived; return true; }
            if (s == "Proxy") { out = SourceMappingProvenance::Proxy; return true; }
            return false;
        }

        std::string OpToString(SourceDerivationOp op)
        {
            switch (op) {
            case SourceDerivationOp::Midpoint: return "Midpoint";
            case SourceDerivationOp::Lerp: return "Lerp";
            }
            return "Midpoint";
        }
        bool OpFromString(const std::string& s, SourceDerivationOp& out)
        {
            if (s == "Midpoint") { out = SourceDerivationOp::Midpoint; return true; }
            if (s == "Lerp") { out = SourceDerivationOp::Lerp; return true; }
            return false;
        }

        std::string RoleKeyString(const SemanticRoleKey& k)
        {
            return k.Role.Key + "|" + LateralityToString(k.Lat) + "|" + (k.Index.has_value() ? std::to_string(*k.Index) : "null");
        }

        json RoleKeyToJson(const SemanticRoleKey& k)
        {
            json j;
            j["role"] = k.Role.Key;
            j["laterality"] = LateralityToString(k.Lat);
            if (k.Index.has_value()) j["index"] = *k.Index; else j["index"] = nullptr;
            return j;
        }

        bool RoleKeyFromJson(const json& j, SemanticRoleKey& out, std::string& err)
        {
            if (!j.is_object()) { err = "role key must be object"; return false; }
            if (!j.contains("role") || !j["role"].is_string()) { err = "role key.role must be string"; return false; }
            if (!j.contains("laterality") || !j["laterality"].is_string()) { err = "role key.laterality must be string"; return false; }
            SemanticRole role(j["role"].get<std::string>());
            Laterality lat;
            if (!LateralityFromString(j["laterality"].get<std::string>(), lat)) { err = "invalid laterality"; return false; }
            std::optional<std::uint32_t> idx;
            if (j.contains("index") && !j["index"].is_null()) {
                if (!j["index"].is_number_unsigned() && !j["index"].is_number_integer()) { err = "role key.index must be unsigned integer or null"; return false; }
                if (j["index"].is_number_integer() && j["index"].get<long long>() < 0) { err = "role key.index must be non-negative"; return false; }
                idx = j["index"].get<std::uint32_t>();
            }
            out = SemanticRoleKey(role, lat, idx);
            if (!out.IsValid()) { err = "invalid semantic role key"; return false; }
            return true;
        }

        json JointToJson(const SourceJointDescriptor& j)
        {
            json o;
            o["name"] = j.Name;
            if (j.SourceIndex.has_value()) o["source_index"] = *j.SourceIndex; else o["source_index"] = nullptr;
            o["original_path"] = j.OriginalPath;
            o["notes"] = j.Notes;
            return o;
        }

        bool JointFromJson(const json& j, SourceJointDescriptor& out, std::string& err)
        {
            if (!j.is_object()) { err = "joint must be object"; return false; }
            if (!j.contains("name") || !j["name"].is_string()) { err = "joint.name must be string"; return false; }
            out.Name = j["name"].get<std::string>();
            if (j.contains("source_index") && !j["source_index"].is_null()) {
                if (!j["source_index"].is_number_unsigned() && !j["source_index"].is_number_integer()) { err = "joint.source_index must be unsigned integer or null"; return false; }
                if (j["source_index"].is_number_integer() && j["source_index"].get<long long>() < 0) { err = "joint.source_index must be non-negative"; return false; }
                out.SourceIndex = j["source_index"].get<std::uint32_t>();
            } else {
                out.SourceIndex.reset();
            }
            out.OriginalPath = j.value("original_path", std::string{});
            out.Notes = j.value("notes", std::string{});
            if (!out.IsValid()) { err = "joint must have name or source_index"; return false; }
            return true;
        }

        json ExprToJson(const SourceDerivedExpression& e)
        {
            json j;
            j["op"] = OpToString(e.Op);
            j["inputs"] = json::array();
            for (const auto& in : e.InputJointKeys) j["inputs"].push_back(in);
            j["param_t"] = e.ParamT;
            j["min_confidence"] = e.MinConfidence;
            return j;
        }

        bool ExprFromJson(const json& j, SourceDerivedExpression& out, std::string& err)
        {
            if (!j.is_object()) { err = "expression must be object"; return false; }
            for (auto it = j.begin(); it != j.end(); ++it) {
                if (it.key()!="op" && it.key()!="inputs" && it.key()!="param_t" && it.key()!="min_confidence") { err = "Unknown expression field: " + it.key(); return false; }
            }
            if (!j.contains("op") || !j["op"].is_string()) { err = "expression.op must be string"; return false; }
            if (!OpFromString(j["op"].get<std::string>(), out.Op)) { err = "invalid expression.op"; return false; }
            if (!j.contains("inputs") || !j["inputs"].is_array()) { err = "expression.inputs must be array"; return false; }
            out.InputJointKeys.clear();
            for (const auto& in : j["inputs"]) {
                if (!in.is_string()) { err = "expression.inputs entries must be strings"; return false; }
                out.InputJointKeys.push_back(in.get<std::string>());
            }
            out.ParamT = j.value("param_t", 0.5f);
            out.MinConfidence = j.value("min_confidence", 0.0f);
            if (!std::isfinite(out.ParamT)) { err = "expression.param_t must be finite"; return false; }
            if (!std::isfinite(out.MinConfidence) || out.MinConfidence < 0.0f || out.MinConfidence > 1.0f) { err = "expression.min_confidence must be in [0,1]"; return false; }
            return true;
        }

        bool IsFiniteVec(const SourceVec3& v) { return std::isfinite(v.X) && std::isfinite(v.Y) && std::isfinite(v.Z); }

        SourceDerivedEvalResult EvalUnavailable(const std::string& reason)
        {
            SourceDerivedEvalResult r; r.Available=false; r.Reason=reason; return r;
        }
    }

    std::string SourceJointDescriptor::StableKey() const
    {
        if (SourceIndex.has_value()) {
            return "idx:" + std::to_string(*SourceIndex) + "|name:" + Name;
        }
        return "name:" + Name;
    }

    std::string DerivedRoleKey(const Rig::SemanticRoleKey& role)
    {
        return "role:" + RoleKeyString(role);
    }

    static const SourceDerivedRoleAssignment* FindDerivedByRoleInternal(const SourceProfile& profile, const SemanticRoleKey& role)
    {
        for (const auto& d : profile.DerivedMappings) if (d.Role == role) return &d;
        return nullptr;
    }

    SourceProfileValidationResult ValidateSourceProfile(const SourceProfile& profile)
    {
        SourceProfileValidationResult r;
        if (TrimAscii(profile.Name).empty()) r.Errors.push_back({"Profile name is empty", "name"});
        if (TrimAscii(profile.SourceFormat).empty()) r.Errors.push_back({"Source format is empty", "source_format"});

        std::unordered_set<std::string> seenJointKeys;
        std::vector<std::string> seenRoleKeys;
        for (size_t i = 0; i < profile.Mappings.size(); ++i) {
            const auto& m = profile.Mappings[i];
            std::string p = "mappings/" + std::to_string(i);
            if (!m.Joint.IsValid()) {
                r.Errors.push_back({"Source joint is invalid (missing name/index)", p + "/joint"});
                continue;
            }
            std::string jk = m.Joint.StableKey();
            if (!seenJointKeys.insert(jk).second) {
                r.Errors.push_back({"Duplicate source joint identity: " + jk, p + "/joint"});
            }
            if (m.Role.has_value()) {
                if (!m.Role->IsValid()) {
                    r.Errors.push_back({"Invalid semantic role key", p + "/role"});
                } else {
                    if (m.Provenance != SourceMappingProvenance::Observed && m.Provenance != SourceMappingProvenance::Derived && m.Provenance != SourceMappingProvenance::Proxy) {
                        r.Errors.push_back({"Invalid provenance for observed mapping", p + "/provenance"});
                    }
                    // Observed mappings are expected to be Observed (not derived/proxy).
                    if (m.Provenance != SourceMappingProvenance::Observed) {
                        r.Errors.push_back({"Observed joint mapping must use Observed provenance", p + "/provenance"});
                    }
                    std::string rk = RoleKeyString(*m.Role);
                    for (const auto& existing : seenRoleKeys) {
                        if (existing == rk) { r.Errors.push_back({"Duplicate semantic role assignment: " + rk, p + "/role"}); break; }
                    }
                    seenRoleKeys.push_back(rk);
                }
            } else {
                // Unmapped joints have no role/provenance meaning.
            }
        }

        // Derived mappings
        for (size_t i = 0; i < profile.DerivedMappings.size(); ++i) {
            const auto& d = profile.DerivedMappings[i];
            std::string p = "derived_mappings/" + std::to_string(i);
            if (!d.Role.IsValid()) r.Errors.push_back({"Invalid derived role key", p + "/role"});
            if (d.Provenance == SourceMappingProvenance::Observed) r.Errors.push_back({"Derived mapping provenance must be Derived or Proxy", p + "/provenance"});
            if (d.Expression.InputJointKeys.empty()) r.Errors.push_back({"Derived expression inputs are empty", p + "/expression/inputs"});
            if (d.Expression.Op == SourceDerivationOp::Midpoint && d.Expression.InputJointKeys.size() != 2)
                r.Errors.push_back({"Midpoint requires exactly 2 inputs", p + "/expression/inputs"});
            if (d.Expression.Op == SourceDerivationOp::Lerp) {
                if (d.Expression.InputJointKeys.size() != 2) r.Errors.push_back({"Lerp requires exactly 2 inputs", p + "/expression/inputs"});
                if (!std::isfinite(d.Expression.ParamT) || d.Expression.ParamT < 0.0f || d.Expression.ParamT > 1.0f)
                    r.Errors.push_back({"Lerp param_t must be finite and in [0,1]", p + "/expression/param_t"});
            }
            if (!std::isfinite(d.Expression.MinConfidence) || d.Expression.MinConfidence < 0.0f || d.Expression.MinConfidence > 1.0f)
                r.Errors.push_back({"min_confidence must be finite and in [0,1]", p + "/expression/min_confidence"});

            // input keys must exist (observed joint key or derived role key)
            for (size_t k=0;k<d.Expression.InputJointKeys.size();++k) {
                const std::string& in = d.Expression.InputJointKeys[k];
                bool ok = false;
                if (FindMappingByJointKey(profile, in) != nullptr) ok = true;
                else {
                    // derived role reference?
                    for (const auto& other : profile.DerivedMappings) {
                        if (DerivedRoleKey(other.Role) == in) { ok = true; break; }
                    }
                }
                if (!ok) r.Errors.push_back({"Derived expression input not found: " + in, p + "/expression/inputs/" + std::to_string(k)});
            }

            std::string rk = RoleKeyString(d.Role);
            for (const auto& existing : seenRoleKeys) {
                if (existing == rk) { r.Errors.push_back({"Duplicate semantic role assignment: " + rk, p + "/role"}); break; }
            }
            seenRoleKeys.push_back(rk);
        }

        // Cycle detection on derived references
        for (const auto& d : profile.DerivedMappings) {
            std::unordered_set<std::string> visiting;
            std::unordered_set<std::string> visited;
            struct Ctx { const SourceProfile* P; std::unordered_set<std::string>* Visiting; std::unordered_set<std::string>* Visited; bool Cycle=false; };
            // iterative/recursive lambda replacement with explicit stack not needed for small graphs; use std::function-like manual recursion via lambda.
            // but avoid std::function include; use a simple recursive struct.
        }
        // Proper cycle check
        {
            std::unordered_set<std::string> visited;
            std::unordered_set<std::string> stack;
            // recursive helper
            struct Walker {
                const SourceProfile& P;
                std::unordered_set<std::string>& Visited;
                std::unordered_set<std::string>& Stack;
                bool HasCycle = false;
                std::string CycleRole;
                Walker(const SourceProfile& p, std::unordered_set<std::string>& v, std::unordered_set<std::string>& s):P(p),Visited(v),Stack(s){}
                void Visit(const std::string& roleKey) {
                    if (HasCycle) return;
                    if (Stack.count(roleKey)) { HasCycle = true; CycleRole = roleKey; return; }
                    if (Visited.count(roleKey)) return;
                    const SourceDerivedRoleAssignment* d = nullptr;
                    for (const auto& dm : P.DerivedMappings) if (DerivedRoleKey(dm.Role) == roleKey) { d = &dm; break; }
                    if (!d) { Visited.insert(roleKey); return; } // observed/reference to non-derived is terminal
                    Stack.insert(roleKey);
                    for (const auto& in : d->Expression.InputJointKeys) {
                        // only follow derived-role references
                        bool isDerivedRef = false;
                        for (const auto& dm : P.DerivedMappings) if (DerivedRoleKey(dm.Role) == in) { isDerivedRef = true; break; }
                        if (isDerivedRef) Visit(in);
                        if (HasCycle) return;
                    }
                    Stack.erase(roleKey);
                    Visited.insert(roleKey);
                }
            };
            Walker w(profile, visited, stack);
            for (const auto& d : profile.DerivedMappings) {
                w.Visit(DerivedRoleKey(d.Role));
                if (w.HasCycle) { r.Errors.push_back({"Circular derived role dependency detected", "derived_mappings/" + w.CycleRole}); break; }
            }
        }

        return r;
    }

    MotionIOStatus AddSourceJoint(SourceProfile& profile, const SourceJointDescriptor& joint)
    {
        if (!joint.IsValid()) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Invalid source joint descriptor");
        std::string key = joint.StableKey();
        if (FindMappingByJointKey(profile, key) != nullptr)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Duplicate source joint identity", key);
        SourceJointMapping m; m.Joint = joint; m.Role.reset(); m.Provenance = SourceMappingProvenance::Observed;
        profile.Mappings.push_back(std::move(m));
        return MotionIOStatus::Success();
    }

    static bool RoleAssignedAnywhere(const SourceProfile& profile, const Rig::SemanticRoleKey& role, const std::string* exceptJointKey = nullptr)
    {
        for (const auto& m : profile.Mappings) {
            if (m.Role.has_value() && *m.Role == role) {
                if (exceptJointKey && m.Joint.StableKey() == *exceptJointKey) continue;
                return true;
            }
        }
        for (const auto& d : profile.DerivedMappings) {
            if (d.Role == role) return true;
        }
        return false;
    }

    MotionIOStatus AssignRole(SourceProfile& profile, const std::string& jointStableKey, const Rig::SemanticRoleKey& role,
                              SourceMappingProvenance provenance)
    {
        if (!role.IsValid()) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Invalid semantic role key");
        if (provenance != SourceMappingProvenance::Observed)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Observed joint assignment must use Observed provenance");
        SourceJointMapping* m = FindMappingByJointKey(profile, jointStableKey);
        if (!m) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Source joint not found", jointStableKey);
        // enforce one role -> one assignment
        for (const auto& other : profile.Mappings) {
            if (other.Role.has_value() && *other.Role == role && other.Joint.StableKey() != jointStableKey)
                return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Semantic role already assigned to another source joint", other.Joint.StableKey());
        }
        if (FindDerivedMappingByRole(profile, role) != nullptr)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Semantic role already assigned by derived mapping", DerivedRoleKey(role));
        m->Role = role;
        m->Provenance = SourceMappingProvenance::Observed;
        return MotionIOStatus::Success();
    }

    MotionIOStatus ClearRole(SourceProfile& profile, const std::string& jointStableKey)
    {
        SourceJointMapping* m = FindMappingByJointKey(profile, jointStableKey);
        if (!m) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Source joint not found", jointStableKey);
        m->Role.reset();
        m->Provenance = SourceMappingProvenance::Observed;
        return MotionIOStatus::Success();
    }

    MotionIOStatus RemoveSourceJoint(SourceProfile& profile, const std::string& jointStableKey)
    {
        for (size_t i = 0; i < profile.Mappings.size(); ++i) {
            if (profile.Mappings[i].Joint.StableKey() == jointStableKey) {
                profile.Mappings.erase(profile.Mappings.begin() + static_cast<std::ptrdiff_t>(i));
                return MotionIOStatus::Success();
            }
        }
        return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Source joint not found", jointStableKey);
    }

    const SourceJointMapping* FindMappingByJointKey(const SourceProfile& profile, const std::string& jointStableKey)
    {
        for (const auto& m : profile.Mappings) if (m.Joint.StableKey() == jointStableKey) return &m;
        return nullptr;
    }
    SourceJointMapping* FindMappingByJointKey(SourceProfile& profile, const std::string& jointStableKey)
    {
        for (auto& m : profile.Mappings) if (m.Joint.StableKey() == jointStableKey) return &m;
        return nullptr;
    }

    const SourceJointMapping* FindMappingByRole(const SourceProfile& profile, const Rig::SemanticRoleKey& role)
    {
        for (const auto& m : profile.Mappings) if (m.Role.has_value() && *m.Role == role) return &m;
        return nullptr;
    }

    const SourceDerivedRoleAssignment* FindDerivedMappingByRole(const SourceProfile& profile, const Rig::SemanticRoleKey& role)
    {
        for (const auto& d : profile.DerivedMappings) if (d.Role == role) return &d;
        return nullptr;
    }

    MotionIOStatus AddDerivedRoleAssignment(SourceProfile& profile, const SourceDerivedRoleAssignment& assignment)
    {
        if (!assignment.Role.IsValid()) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Invalid derived role key");
        if (assignment.Provenance == SourceMappingProvenance::Observed)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Derived assignment must be Derived or Proxy");
        if (FindMappingByRole(profile, assignment.Role) != nullptr)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Role already assigned to observed source joint");
        if (FindDerivedMappingByRole(profile, assignment.Role) != nullptr)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Derived role already assigned");
        // basic expression checks
        if (assignment.Expression.InputJointKeys.empty()) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Derived expression inputs are empty");
        if ((assignment.Expression.Op == SourceDerivationOp::Midpoint || assignment.Expression.Op == SourceDerivationOp::Lerp) && assignment.Expression.InputJointKeys.size() != 2)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Midpoint/Lerp require exactly 2 inputs");
        if (!std::isfinite(assignment.Expression.ParamT) || assignment.Expression.ParamT < 0.0f || assignment.Expression.ParamT > 1.0f)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Lerp param_t must be finite and in [0,1]");
        if (!std::isfinite(assignment.Expression.MinConfidence) || assignment.Expression.MinConfidence < 0.0f || assignment.Expression.MinConfidence > 1.0f)
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "min_confidence must be in [0,1]");

        profile.DerivedMappings.push_back(assignment);
        // validate full profile (including cycle check)
        auto vr = ValidateSourceProfile(profile);
        if (!vr.Ok()) {
            profile.DerivedMappings.pop_back();
            return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Derived assignment makes profile invalid: " + vr.Errors.front().Message, vr.Errors.front().Path);
        }
        return MotionIOStatus::Success();
    }

    MotionIOStatus RemoveDerivedRoleAssignment(SourceProfile& profile, const Rig::SemanticRoleKey& role)
    {
        std::string key = DerivedRoleKey(role);
        // reject if other derived assignments depend on this one
        for (const auto& d : profile.DerivedMappings) {
            if (d.Role == role) continue;
            for (const auto& in : d.Expression.InputJointKeys) {
                if (in == key) return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Cannot remove derived role: other derived assignments depend on it", DerivedRoleKey(d.Role));
            }
        }
        for (size_t i=0;i<profile.DerivedMappings.size();++i) {
            if (profile.DerivedMappings[i].Role == role) {
                profile.DerivedMappings.erase(profile.DerivedMappings.begin() + static_cast<std::ptrdiff_t>(i));
                return MotionIOStatus::Success();
            }
        }
        return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Derived role assignment not found");
    }

    std::vector<const SourceJointMapping*> GetMappedJoints(const SourceProfile& profile)
    {
        std::vector<const SourceJointMapping*> out;
        for (const auto& m : profile.Mappings) if (m.Role.has_value()) out.push_back(&m);
        return out;
    }
    std::vector<const SourceJointMapping*> GetUnmappedJoints(const SourceProfile& profile)
    {
        std::vector<const SourceJointMapping*> out;
        for (const auto& m : profile.Mappings) if (!m.Role.has_value()) out.push_back(&m);
        return out;
    }

    std::vector<Rig::SemanticRoleKey> GetMissingBaseRoles(const SourceProfile& profile)
    {
        std::vector<Rig::SemanticRoleKey> missing;
        for (const auto& role : SemanticRoles::BaseRoles()) {
            bool found = false;
            for (const auto& m : profile.Mappings) {
                if (m.Role.has_value() && m.Role->Role == role) { found = true; break; }
            }
            if (!found) {
                for (const auto& d : profile.DerivedMappings) {
                    if (d.Role.Role == role) { found = true; break; }
                }
            }
            if (!found) missing.push_back(SemanticRoleKey{role, Laterality::Center, std::nullopt});
        }
        return missing;
    }

    static SourceDerivedEvalResult EvalDerivedInternal(const SourceProfile& profile,
                                                      const std::string& targetKey,
                                                      const std::unordered_map<std::string, SourceJointSample>& observedSamples,
                                                      std::unordered_set<std::string>& visiting,
                                                      std::unordered_set<std::string>& cacheOk,
                                                      std::unordered_map<std::string, SourceDerivedEvalResult>& cache)
    {
        auto cit = cache.find(targetKey);
        if (cit != cache.end()) return cit->second;
        if (visiting.count(targetKey)) return EvalUnavailable("Circular derived dependency");

        // Is it an observed joint?
        auto obsIt = observedSamples.find(targetKey);
        if (obsIt != observedSamples.end()) {
            const auto& s = obsIt->second;
            if (!s.HasPosition) return EvalUnavailable("Observed input missing position: " + targetKey);
            if (!std::isfinite(s.Position.X) || !std::isfinite(s.Position.Y) || !std::isfinite(s.Position.Z))
                return EvalUnavailable("Observed input has non-finite position: " + targetKey);
            SourceDerivedEvalResult r; r.Available = true; r.Position = s.Position;
            r.Confidence = s.HasConfidence ? s.Confidence : 1.0f;
            if (!std::isfinite(r.Confidence) || r.Confidence < 0.0f || r.Confidence > 1.0f)
                return EvalUnavailable("Observed input has invalid confidence: " + targetKey);
            cache[targetKey] = r; return r;
        }

        // Derived role?
        const SourceDerivedRoleAssignment* d = nullptr;
        for (const auto& dm : profile.DerivedMappings) if (DerivedRoleKey(dm.Role) == targetKey) { d = &dm; break; }
        if (!d) return EvalUnavailable("Input not found: " + targetKey);

        visiting.insert(targetKey);

        std::vector<SourceDerivedEvalResult> inputs;
        inputs.reserve(d->Expression.InputJointKeys.size());
        for (const auto& inKey : d->Expression.InputJointKeys) {
            SourceDerivedEvalResult inRes = EvalDerivedInternal(profile, inKey, observedSamples, visiting, cacheOk, cache);
            if (!inRes.Available) {
                visiting.erase(targetKey);
                SourceDerivedEvalResult out = EvalUnavailable("Input unavailable for " + targetKey + ": " + inRes.Reason);
                cache[targetKey] = out; return out;
            }
            if (d->Expression.MinConfidence > 0.0f && inRes.Confidence < d->Expression.MinConfidence) {
                visiting.erase(targetKey);
                SourceDerivedEvalResult out = EvalUnavailable("Input confidence below threshold for " + targetKey);
                cache[targetKey] = out; return out;
            }
            inputs.push_back(inRes);
        }

        // All inputs must be in same coordinate context? We cannot know units/coords here; caller must ensure.
        // We require positions finite (already checked).
        SourceDerivedEvalResult out;
        if (d->Expression.Op == SourceDerivationOp::Midpoint || d->Expression.Op == SourceDerivationOp::Lerp) {
            if (inputs.size() != 2) { visiting.erase(targetKey); return EvalUnavailable("Midpoint/Lerp requires 2 inputs"); }
            float t = (d->Expression.Op == SourceDerivationOp::Midpoint) ? 0.5f : d->Expression.ParamT;
            if (!std::isfinite(t)) { visiting.erase(targetKey); return EvalUnavailable("Invalid param_t"); }
            out.Available = true;
            out.Position.X = inputs[0].Position.X + (inputs[1].Position.X - inputs[0].Position.X) * t;
            out.Position.Y = inputs[0].Position.Y + (inputs[1].Position.Y - inputs[0].Position.Y) * t;
            out.Position.Z = inputs[0].Position.Z + (inputs[1].Position.Z - inputs[0].Position.Z) * t;
            if (!IsFiniteVec(out.Position)) { visiting.erase(targetKey); return EvalUnavailable("Derived result non-finite"); }
            // Conservative confidence: min of inputs
            out.Confidence = std::min(inputs[0].Confidence, inputs[1].Confidence);
        } else {
            visiting.erase(targetKey);
            return EvalUnavailable("Unsupported derivation op");
        }

        visiting.erase(targetKey);
        cache[targetKey] = out;
        return out;
    }

    SourceDerivedEvalResult EvaluateDerivedRoleAssignment(const SourceProfile& profile,
                                                          const Rig::SemanticRoleKey& role,
                                                          const std::unordered_map<std::string, SourceJointSample>& observedSamples)
    {
        const SourceDerivedRoleAssignment* d = FindDerivedMappingByRole(profile, role);
        if (!d) return EvalUnavailable("Derived role assignment not found");
        std::unordered_set<std::string> visiting;
        std::unordered_set<std::string> cacheOk;
        std::unordered_map<std::string, SourceDerivedEvalResult> cache;
        return EvalDerivedInternal(profile, DerivedRoleKey(role), observedSamples, visiting, cacheOk, cache);
    }

    MotionIOResult<std::string> SerializeSourceProfileToJson(const SourceProfile& profile, bool prettyPrint)
    {
        auto vr = ValidateSourceProfile(profile);
        if (!vr.Ok()) {
            return MotionIOResult<std::string>::Failure(MotionIOErrorCode::InvalidInput, "Cannot serialize invalid SourceProfile: " + vr.Errors.front().Message, vr.Errors.front().Path);
        }
        std::vector<SourceJointMapping> mappings = profile.Mappings;
        std::sort(mappings.begin(), mappings.end(), [](const auto& a, const auto& b){ return a.Joint.StableKey() < b.Joint.StableKey(); });
        std::vector<SourceDerivedRoleAssignment> derived = profile.DerivedMappings;
        std::sort(derived.begin(), derived.end(), [](const auto& a, const auto& b){ return RoleKeyString(a.Role) < RoleKeyString(b.Role); });

        json j;
        j["schema"] = "koma.source_profile";
        j["schema_version"] = SourceProfile::kSchemaVersion;
        j["name"] = profile.Name;
        j["id"] = profile.Id;
        j["source_format"] = profile.SourceFormat;
        j["source_convention"] = profile.SourceConvention;
        j["description"] = profile.Description;
        j["mappings"] = json::array();
        for (const auto& m : mappings) {
            json mj;
            mj["joint"] = JointToJson(m.Joint);
            if (m.Role.has_value()) mj["role"] = RoleKeyToJson(*m.Role); else mj["role"] = nullptr;
            mj["provenance"] = ProvenanceToString(m.Role.has_value() ? m.Provenance : SourceMappingProvenance::Observed);
            j["mappings"].push_back(std::move(mj));
        }
        j["derived_mappings"] = json::array();
        for (const auto& d : derived) {
            json dj;
            dj["role"] = RoleKeyToJson(d.Role);
            dj["provenance"] = ProvenanceToString(d.Provenance);
            dj["expression"] = ExprToJson(d.Expression);
            dj["description"] = d.Description;
            dj["limitations"] = d.Limitations;
            j["derived_mappings"].push_back(std::move(dj));
        }
        return MotionIOResult<std::string>::Success(prettyPrint ? j.dump(2) : j.dump());
    }

    MotionIOResult<SourceProfileLoadResult> DeserializeSourceProfileFromJson(std::string_view jsonText, const SourceProfileLoadOptions& options)
    {
        json j;
        try { j = json::parse(jsonText); }
        catch (const std::exception& e) {
            return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, std::string("Invalid JSON: ") + e.what());
        }
        if (!j.is_object()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "SourceProfile JSON must be an object");

        if (j.value("schema", std::string{}) != "koma.source_profile")
            return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::UnsupportedSchema, "Invalid schema identifier");
        if (!j.contains("schema_version") || !j["schema_version"].is_number_unsigned())
            return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::UnsupportedSchema, "Missing/invalid schema_version");
        std::uint32_t schemaVersion = j["schema_version"].get<std::uint32_t>();
        if (schemaVersion != 1 && schemaVersion != 2)
            return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::UnsupportedSchema, "Unsupported SourceProfile schema_version: " + std::to_string(schemaVersion));

        for (auto it = j.begin(); it != j.end(); ++it) {
            const std::string& k = it.key();
            bool allowed = (k=="schema" || k=="schema_version" || k=="name" || k=="id" || k=="source_format" || k=="source_convention" || k=="description" || k=="mappings");
            if (schemaVersion >= 2 && k=="derived_mappings") allowed = true;
            if (!allowed) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Unknown top-level field: " + k);
        }

        SourceProfile p;
        if (!j.contains("name") || !j["name"].is_string()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "name must be string");
        if (!j.contains("source_format") || !j["source_format"].is_string()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "source_format must be string");
        p.Name = j["name"].get<std::string>();
        p.SourceFormat = j["source_format"].get<std::string>();
        p.Id = j.value("id", std::string{});
        p.SourceConvention = j.value("source_convention", std::string{});
        p.Description = j.value("description", std::string{});

        if (!j.contains("mappings") || !j["mappings"].is_array())
            return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "mappings must be array");

        for (size_t i = 0; i < j["mappings"].size(); ++i) {
            const auto& mj = j["mappings"][i];
            std::string ctx = "mappings/" + std::to_string(i);
            if (!mj.is_object()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "mapping must be object", ctx);
            for (auto it = mj.begin(); it != mj.end(); ++it) {
                const std::string& k = it.key();
                bool allowed = (k=="joint" || k=="role");
                if (schemaVersion >= 2 && k=="provenance") allowed = true;
                if (!allowed) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Unknown mapping field: " + k, ctx);
            }
            if (!mj.contains("joint")) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "mapping.joint is required", ctx);
            SourceJointMapping m;
            std::string err;
            if (!JointFromJson(mj["joint"], m.Joint, err)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, err, ctx + "/joint");
            if (mj.contains("role") && !mj["role"].is_null()) {
                SemanticRoleKey rk;
                if (!RoleKeyFromJson(mj["role"], rk, err)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, err, ctx + "/role");
                m.Role = rk;
                m.Provenance = SourceMappingProvenance::Observed;
                if (schemaVersion >= 2 && mj.contains("provenance")) {
                    if (!mj["provenance"].is_string()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "mapping.provenance must be string", ctx);
                    if (!ProvenanceFromString(mj["provenance"].get<std::string>(), m.Provenance)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "invalid mapping.provenance", ctx);
                }
            } else {
                m.Role.reset();
                m.Provenance = SourceMappingProvenance::Observed;
            }
            p.Mappings.push_back(std::move(m));
        }

        if (schemaVersion >= 2 && j.contains("derived_mappings")) {
            if (!j["derived_mappings"].is_array()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "derived_mappings must be array");
            for (size_t i=0;i<j["derived_mappings"].size();++i) {
                const auto& dj = j["derived_mappings"][i];
                std::string ctx = "derived_mappings/" + std::to_string(i);
                if (!dj.is_object()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "derived mapping must be object", ctx);
                for (auto it=dj.begin(); it!=dj.end(); ++it) {
                    const std::string& k = it.key();
                    if (k!="role" && k!="provenance" && k!="expression" && k!="description" && k!="limitations")
                        return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Unknown derived mapping field: " + k, ctx);
                }
                SourceDerivedRoleAssignment d;
                std::string err;
                if (!dj.contains("role")) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "derived.role required", ctx);
                if (!RoleKeyFromJson(dj["role"], d.Role, err)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, err, ctx+"/role");
                if (!dj.contains("provenance") || !dj["provenance"].is_string()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "derived.provenance required", ctx);
                if (!ProvenanceFromString(dj["provenance"].get<std::string>(), d.Provenance)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "invalid derived.provenance", ctx);
                if (!dj.contains("expression")) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "derived.expression required", ctx);
                if (!ExprFromJson(dj["expression"], d.Expression, err)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, err, ctx+"/expression");
                d.Description = dj.value("description", std::string{});
                d.Limitations = dj.value("limitations", std::string{});
                p.DerivedMappings.push_back(std::move(d));
            }
        }

        if (options.Validate) {
            auto vr = ValidateSourceProfile(p);
            if (!vr.Ok()) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Loaded SourceProfile invalid: " + vr.Errors.front().Message, vr.Errors.front().Path);
        }

        SourceProfileLoadResult out;
        out.Profile = std::move(p);
        out.SchemaVersion = schemaVersion;
        return MotionIOResult<SourceProfileLoadResult>::Success(std::move(out));
    }

    MotionIOResult<SourceProfileSaveResult> SaveSourceProfile(const SourceProfile& profile, const std::filesystem::path& path, const SourceProfileSaveOptions& options)
    {
        if (path.empty()) return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InvalidInput, "Empty output path");
        auto jsonRes = SerializeSourceProfileToJson(profile, options.PrettyPrint);
        if (!jsonRes.Ok()) return MotionIOResult<SourceProfileSaveResult>::Failure(jsonRes.Error.Code, jsonRes.Error.Message, jsonRes.Error.Context);

        std::error_code ec;
        std::filesystem::path parent = path.parent_path();
        if (!parent.empty()) { std::filesystem::create_directories(parent, ec); if (ec) return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to create output directory: " + ec.message()); }
        if (!options.OverwriteExisting && std::filesystem::exists(path))
            return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InvalidInput, "Output file already exists");

        std::filesystem::path tmp = path; tmp += ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to open temp file for writing");
            out << jsonRes.Value;
            if (!out.good()) { out.close(); std::filesystem::remove(tmp, ec); return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed writing temp file"); }
            out.flush();
            if (!out.good()) { out.close(); std::filesystem::remove(tmp, ec); return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed flushing temp file"); }
        }

        if (std::filesystem::exists(path)) {
            std::filesystem::path backup = path; backup += ".bak_tmp_replace";
            std::filesystem::remove(backup, ec); ec.clear();
            std::filesystem::rename(path, backup, ec);
            if (ec) { std::filesystem::remove(tmp, ec); return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to replace existing file"); }
            ec.clear();
            std::filesystem::rename(tmp, path, ec);
            if (ec) { std::error_code ec2; std::filesystem::rename(backup, path, ec2); std::filesystem::remove(tmp, ec2); return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to move temp file into place; attempted to restore original"); }
            std::filesystem::remove(backup, ec);
        } else {
            std::filesystem::rename(tmp, path, ec);
            if (ec) { std::filesystem::remove(tmp, ec); return MotionIOResult<SourceProfileSaveResult>::Failure(MotionIOErrorCode::InternalError, "Failed to move temp file into place"); }
        }

        SourceProfileSaveResult res; res.Path = path; res.BytesWritten = jsonRes.Value.size();
        return MotionIOResult<SourceProfileSaveResult>::Success(std::move(res));
    }

    MotionIOResult<SourceProfileLoadResult> LoadSourceProfile(const std::filesystem::path& path, const SourceProfileLoadOptions& options)
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "SourceProfile file not found: " + path.string());
        std::ifstream in(path, std::ios::binary);
        if (!in) return MotionIOResult<SourceProfileLoadResult>::Failure(MotionIOErrorCode::InvalidInput, "Failed to open SourceProfile file: " + path.string());
        std::ostringstream ss; ss << in.rdbuf();
        return DeserializeSourceProfileFromJson(ss.str(), options);
    }

    static SourceJointDescriptor J(const std::string& name, std::optional<std::uint32_t> idx = std::nullopt, const std::string& path = {})
    {
        SourceJointDescriptor d; d.Name = name; d.SourceIndex = idx; d.OriginalPath = path; return d;
    }

    static SourceJointMapping Mapped(const SourceJointDescriptor& j, const SemanticRoleKey& k)
    {
        SourceJointMapping m; m.Joint = j; m.Role = k; m.Provenance = SourceMappingProvenance::Observed; return m;
    }
    static SourceJointMapping Unmapped(const SourceJointDescriptor& j)
    {
        SourceJointMapping m; m.Joint = j; m.Role.reset(); m.Provenance = SourceMappingProvenance::Observed; return m;
    }

    static SourceDerivedRoleAssignment Derived(const SemanticRoleKey& role, SourceMappingProvenance prov,
                                               SourceDerivationOp op, std::vector<std::string> inputs,
                                               float t, float minConf, const std::string& desc, const std::string& limits)
    {
        SourceDerivedRoleAssignment d;
        d.Role = role; d.Provenance = prov;
        d.Expression.Op = op; d.Expression.InputJointKeys = std::move(inputs); d.Expression.ParamT = t; d.Expression.MinConfidence = minConf;
        d.Description = desc; d.Limitations = limits;
        return d;
    }

    SourceProfile MakeMediaPipePoseSourceProfileTemplate()
    {
        SourceProfile p;
        p.Name = "MediaPipe Pose Landmarker 33 (template)";
        p.Id = "koma.template.mediapipe_pose_33";
        p.SourceFormat = "mediapipe_pose_landmarks";
        p.SourceConvention = "mediapipe.tasks.vision.PoseLandmarker.pose_landmarker_33";
        p.Description =
            "Explicit template based on MediaPipe Pose Landmarker 33 landmark topology and Koma MotionExtract schema v1.0.0. "
            "Contains 33 observed landmarks and 12 direct observed role assignments (Shoulder/Elbow/Wrist/Hip/Knee/Ankle L/R). "
            "Adds explicit derived/proxy role assignments for Pelvis, Head, Neck, Spine, Clavicle L/R using only real MediaPipe landmark inputs. "
            "Derived/proxy points are geometric approximations, NOT observed MediaPipe landmarks and NOT anatomical bone/joint ground truth. "
            "No rotations or bone hierarchy are generated. If required inputs/confidence are missing, evaluation must return unavailable (no fictitious positions).";

        const char* names[33] = {
            "nose",
            "left_eye_inner","left_eye","left_eye_outer",
            "right_eye_inner","right_eye","right_eye_outer",
            "left_ear","right_ear",
            "mouth_left","mouth_right",
            "left_shoulder","right_shoulder",
            "left_elbow","right_elbow",
            "left_wrist","right_wrist",
            "left_pinky","right_pinky",
            "left_index","right_index",
            "left_thumb","right_thumb",
            "left_hip","right_hip",
            "left_knee","right_knee",
            "left_ankle","right_ankle",
            "left_heel","right_heel",
            "left_foot_index","right_foot_index"
        };

        auto roleKey = [](const char* role, Laterality lat) { return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); };
        auto idxKey = [&](uint32_t idx, const char* name) { return J(name, idx).StableKey(); };

        struct Map { const char* lm; const char* role; Laterality lat; };
        const Map maps[] = {
            {"left_shoulder","Shoulder",Laterality::Left},
            {"right_shoulder","Shoulder",Laterality::Right},
            {"left_elbow","Elbow",Laterality::Left},
            {"right_elbow","Elbow",Laterality::Right},
            {"left_wrist","Wrist",Laterality::Left},
            {"right_wrist","Wrist",Laterality::Right},
            {"left_hip","Hip",Laterality::Left},
            {"right_hip","Hip",Laterality::Right},
            {"left_knee","Knee",Laterality::Left},
            {"right_knee","Knee",Laterality::Right},
            {"left_ankle","Ankle",Laterality::Left},
            {"right_ankle","Ankle",Laterality::Right},
        };

        for (uint32_t i=0;i<33;++i) {
            SourceJointDescriptor jd = J(names[i], i);
            const Map* found = nullptr;
            for (const auto& mm : maps) if (mm.lm == std::string(names[i])) { found = &mm; break; }
            if (found) p.Mappings.push_back(Mapped(jd, roleKey(found->role, found->lat)));
            else p.Mappings.push_back(Unmapped(jd));
        }

        const std::string leftHip = idxKey(23, "left_hip");
        const std::string rightHip = idxKey(24, "right_hip");
        const std::string leftShoulder = idxKey(11, "left_shoulder");
        const std::string rightShoulder = idxKey(12, "right_shoulder");
        const std::string leftEar = idxKey(7, "left_ear");
        const std::string rightEar = idxKey(8, "right_ear");

        const SemanticRoleKey shoulderCenterRole{SemanticRole("ShoulderCenter"), Laterality::Center, std::nullopt};
        p.DerivedMappings.push_back(Derived(
            shoulderCenterRole, SourceMappingProvenance::Derived,
            SourceDerivationOp::Midpoint, {leftShoulder, rightShoulder}, 0.5f, 0.0f,
            "Geometric midpoint of left_shoulder and right_shoulder.",
            "Derived helper point (not a base semantic role, not an observed landmark). Depends on both shoulder landmarks."));

        const std::string shoulderCenter = DerivedRoleKey(shoulderCenterRole);
        const std::string pelvisKey = DerivedRoleKey(roleKey("Pelvis", Laterality::Center));
        const std::string headKey = DerivedRoleKey(roleKey("Head", Laterality::Center));
        const std::string neckKey = DerivedRoleKey(roleKey("Neck", Laterality::Center));

        p.DerivedMappings.push_back(Derived(
            roleKey("Pelvis", Laterality::Center), SourceMappingProvenance::Derived,
            SourceDerivationOp::Midpoint, {leftHip, rightHip}, 0.5f, 0.0f,
            "Pelvis center proxy = midpoint(left_hip, right_hip).",
            "Derived geometric proxy from observed hips; not a full anatomical pelvis joint/orientation. In MediaPipe world coords origin is hips-midpoint convention."));

        p.DerivedMappings.push_back(Derived(
            roleKey("Head", Laterality::Center), SourceMappingProvenance::Proxy,
            SourceDerivationOp::Midpoint, {leftEar, rightEar}, 0.5f, 0.0f,
            "Head proxy = midpoint(left_ear, right_ear).",
            "Proxy (not observed head bone/joint). Ear midpoint is an approximate head position; may fail in side occlusion or missing ears."));

        p.DerivedMappings.push_back(Derived(
            roleKey("Neck", Laterality::Center), SourceMappingProvenance::Proxy,
            SourceDerivationOp::Lerp, {shoulderCenter, headKey}, 0.5f, 0.0f,
            "Neck proxy = lerp(ShoulderCenter, HeadProxy, t=0.5). t=0.5 is an explicit template parameter (not universal anatomy).",
            "Proxy geometric approximation; not an observed landmark or anatomical cervical joint. Depends on shoulders and head proxy."));

        p.DerivedMappings.push_back(Derived(
            roleKey("Spine", Laterality::Center), SourceMappingProvenance::Proxy,
            SourceDerivationOp::Lerp, {pelvisKey, shoulderCenter}, 0.5f, 0.0f,
            "Spine proxy = lerp(PelvisProxy, ShoulderCenter, t=0.5). t=0.5 is an explicit template parameter (not universal anatomy).",
            "Proxy geometric approximation of torso midpoint; not a real spine joint/chain. Depends on pelvis and shoulders."));

        p.DerivedMappings.push_back(Derived(
            roleKey("Clavicle", Laterality::Left), SourceMappingProvenance::Proxy,
            SourceDerivationOp::Lerp, {neckKey, leftShoulder}, 0.5f, 0.0f,
            "Left clavicle proxy = lerp(NeckProxy, left_shoulder, t=0.5). t=0.5 is an explicit template parameter (not universal anatomy).",
            "Proxy geometric approximation; clavicle not observed by MediaPipe. Depends on neck proxy and left shoulder."));

        p.DerivedMappings.push_back(Derived(
            roleKey("Clavicle", Laterality::Right), SourceMappingProvenance::Proxy,
            SourceDerivationOp::Lerp, {neckKey, rightShoulder}, 0.5f, 0.0f,
            "Right clavicle proxy = lerp(NeckProxy, right_shoulder, t=0.5). t=0.5 is an explicit template parameter (not universal anatomy).",
            "Proxy geometric approximation; clavicle not observed by MediaPipe. Depends on neck proxy and right shoulder."));

        return p;
    }

    SourceProfile MakeSyntheticBvhTestSourceProfileTemplate()
    {
        SourceProfile p;
        p.Name = "Synthetic BVH Test (partial template)";
        p.Id = "koma.template.bvh_synthetic_test_partial";
        p.SourceFormat = "bvh";
        p.SourceConvention = "koma.tests.synthetic_bvh_kSyntheticBvh";
        p.Description = "Explicit partial template for the synthetic BVH in Tests/Pure/MotionIO/bvh_motion_io_test.cpp (kSyntheticBvh). "
                        "Only joints present in that source are listed. Mapped where evidence is direct: Hips->Pelvis(Center), Spine->Spine(Center,index=0), Head->Head(Center). "
                        "LeftLeg has no unambiguous base-role mapping in this fixture (name insufficient to prove Hip/Knee/Ankle role) and is left unmapped. "
                        "End Sites are omitted as non-semantic BVH terminators. Missing base roles: Neck,Clavicle,Shoulder,Elbow,Wrist,Hip,Knee,Ankle.";

        p.Mappings.push_back(Mapped(J("Hips", 0, "Hips"), SemanticRoleKey(SemanticRoles::Pelvis, Laterality::Center, std::nullopt)));
        p.Mappings.push_back(Mapped(J("Spine", 1, "Hips/Spine"), SemanticRoleKey(SemanticRoles::Spine, Laterality::Center, 0u)));
        p.Mappings.push_back(Mapped(J("Head", 2, "Hips/Spine/Head"), SemanticRoleKey(SemanticRoles::Head, Laterality::Center, std::nullopt)));
        p.Mappings.push_back(Unmapped(J("LeftLeg", 3, "Hips/LeftLeg")));
        return p;
    }

    SourceProfile MakeMinimalBvh11RolesSourceProfileTemplate()
    {
        SourceProfile p;
        p.Name = "Minimal BVH 11-Role Test Fixture (template)";
        p.Id = "koma.template.bvh_minimal_11roles";
        p.SourceFormat = "bvh";
        p.SourceConvention = "koma.tests.minimal_11roles_bvh_v1";
        p.Description = "Explicit template for Tests/Data/MotionIO/minimal_11roles.bvh. "
                        "All 11 base semantic roles are assigned with explicit joint-name/index correspondences. "
                        "This is a test fixture BVH (not captured mocap); joint names are intentionally explicit for mapping validation.";

        auto add = [&](const char* name, uint32_t idx, const char* path, const SemanticRole& role, Laterality lat, std::optional<uint32_t> roleIndex) {
            p.Mappings.push_back(Mapped(J(name, idx, path), SemanticRoleKey(role, lat, roleIndex)));
        };

        add("Hips", 0, "Hips", SemanticRoles::Pelvis, Laterality::Center, std::nullopt);
        add("Spine", 1, "Hips/Spine", SemanticRoles::Spine, Laterality::Center, 0u);
        add("Neck", 2, "Hips/Spine/Neck", SemanticRoles::Neck, Laterality::Center, std::nullopt);
        add("Head", 3, "Hips/Spine/Neck/Head", SemanticRoles::Head, Laterality::Center, std::nullopt);

        add("LeftClavicle", 4, "Hips/Spine/LeftClavicle", SemanticRoles::Clavicle, Laterality::Left, std::nullopt);
        add("LeftShoulder", 5, "Hips/Spine/LeftClavicle/LeftShoulder", SemanticRoles::Shoulder, Laterality::Left, std::nullopt);
        add("LeftElbow", 6, "Hips/Spine/LeftClavicle/LeftShoulder/LeftElbow", SemanticRoles::Elbow, Laterality::Left, std::nullopt);
        add("LeftWrist", 7, "Hips/Spine/LeftClavicle/LeftShoulder/LeftElbow/LeftWrist", SemanticRoles::Wrist, Laterality::Left, std::nullopt);

        add("RightClavicle", 8, "Hips/Spine/RightClavicle", SemanticRoles::Clavicle, Laterality::Right, std::nullopt);
        add("RightShoulder", 9, "Hips/Spine/RightClavicle/RightShoulder", SemanticRoles::Shoulder, Laterality::Right, std::nullopt);
        add("RightElbow", 10, "Hips/Spine/RightClavicle/RightShoulder/RightElbow", SemanticRoles::Elbow, Laterality::Right, std::nullopt);
        add("RightWrist", 11, "Hips/Spine/RightClavicle/RightShoulder/RightElbow/RightWrist", SemanticRoles::Wrist, Laterality::Right, std::nullopt);

        add("LeftHip", 12, "Hips/LeftHip", SemanticRoles::Hip, Laterality::Left, std::nullopt);
        add("LeftKnee", 13, "Hips/LeftHip/LeftKnee", SemanticRoles::Knee, Laterality::Left, std::nullopt);
        add("LeftAnkle", 14, "Hips/LeftHip/LeftKnee/LeftAnkle", SemanticRoles::Ankle, Laterality::Left, std::nullopt);

        add("RightHip", 15, "Hips/RightHip", SemanticRoles::Hip, Laterality::Right, std::nullopt);
        add("RightKnee", 16, "Hips/RightHip/RightKnee", SemanticRoles::Knee, Laterality::Right, std::nullopt);
        add("RightAnkle", 17, "Hips/RightHip/RightKnee/RightAnkle", SemanticRoles::Ankle, Laterality::Right, std::nullopt);
        return p;
    }
}
