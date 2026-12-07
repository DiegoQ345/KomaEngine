#pragma once

#include "MotionIOTypes.hpp"
#include "Rig/SemanticRole.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace KomaEngine::MotionIO
{
    enum class SourceMappingProvenance : std::uint8_t
    {
        Observed = 0,
        Derived = 1,
        Proxy = 2
    };

    inline const char* ToString(SourceMappingProvenance p)
    {
        switch (p) {
        case SourceMappingProvenance::Observed: return "Observed";
        case SourceMappingProvenance::Derived:  return "Derived";
        case SourceMappingProvenance::Proxy:    return "Proxy";
        }
        return "Observed";
    }

    enum class SourceDerivationOp : std::uint8_t
    {
        Midpoint = 0,
        Lerp = 1
    };

    inline const char* ToString(SourceDerivationOp op)
    {
        switch (op) {
        case SourceDerivationOp::Midpoint: return "Midpoint";
        case SourceDerivationOp::Lerp:     return "Lerp";
        }
        return "Midpoint";
    }

    /// Stable identity of a joint/landmark in a motion source.
    /// SourceIndex is preferred when available (e.g. MediaPipe landmark index, BVH node order).
    /// Name is always stored for readability/diagnostics. Identity is NOT name-only when index exists.
    struct SourceJointDescriptor
    {
        std::string Name;                        // source-visible name (required)
        std::optional<std::uint32_t> SourceIndex; // stable source index/order when available
        std::string OriginalPath;                 // optional hierarchical/path context (e.g. BVH path)
        std::string Notes;

        bool IsValid() const { return !Name.empty() || SourceIndex.has_value(); }

        // Stable key for matching inside a profile. Explicit and deterministic.
        // Format: "idx:<n>|name:<name>" when index present, else "name:<name>".
        std::string StableKey() const;
    };

    struct SourceJointMapping
    {
        SourceJointDescriptor Joint;
        std::optional<Rig::SemanticRoleKey> Role; // empty = unmapped
        // Provenance of the role assignment (meaningful when Role is set). Default Observed for compatibility.
        SourceMappingProvenance Provenance = SourceMappingProvenance::Observed;
    };

    /// Explicit, typed geometric derivation. No arbitrary expressions.
    /// InputJointKeys reference observed source joints by StableKey() and/or derived roles by DerivedRoleKey().
    struct SourceDerivedExpression
    {
        SourceDerivationOp Op = SourceDerivationOp::Midpoint;
        std::vector<std::string> InputJointKeys; // ordered inputs
        float ParamT = 0.5f;      // used by Lerp: result = a + (b-a)*ParamT
        float MinConfidence = 0.0f; // if any input confidence is known and < MinConfidence => unavailable
    };

    /// Derived/proxy semantic assignment. Does not create fake observed source joints.
    struct SourceDerivedRoleAssignment
    {
        Rig::SemanticRoleKey Role;
        SourceMappingProvenance Provenance = SourceMappingProvenance::Derived; // Derived or Proxy (Observed not expected here)
        SourceDerivedExpression Expression;
        std::string Description;
        std::string Limitations;
    };

    struct SourceProfile
    {
        std::string Name;
        std::string Id;
        std::string SourceFormat;      // e.g. "bvh", "mediapipe_pose_landmarks", "glb"
        std::string SourceConvention;  // template/convention identifier
        std::string Description;
        std::vector<SourceJointMapping> Mappings;
        std::vector<SourceDerivedRoleAssignment> DerivedMappings;

        static constexpr std::uint32_t kSchemaVersion = 2; // v2 adds provenance + derived mappings; v1 load supported
    };

    struct SourceProfileValidationError
    {
        std::string Message;
        std::string Path;
    };

    struct SourceProfileValidationResult
    {
        std::vector<SourceProfileValidationError> Errors;
        bool Ok() const { return Errors.empty(); }
    };

    enum class SourceProfileDuplicatePolicy : std::uint8_t
    {
        Reject = 0,
        Replace
    };

    struct SourceProfileSaveOptions
    {
        bool OverwriteExisting = true;
        bool PrettyPrint = true;
    };

    struct SourceProfileLoadOptions
    {
        bool Validate = true;
    };

    struct SourceProfileSaveResult
    {
        std::filesystem::path Path;
        std::uint64_t BytesWritten = 0;
    };

    struct SourceProfileLoadResult
    {
        SourceProfile Profile;
        std::uint32_t SchemaVersion = 0;
    };

    // --- Evaluation (deterministic, no source mutation) ---
    struct SourceVec3 { float X = 0.0f; float Y = 0.0f; float Z = 0.0f; };
    struct SourceJointSample
    {
        SourceVec3 Position{};
        float Confidence = 1.0f;
        bool HasPosition = false;
        bool HasConfidence = false;
    };
    struct SourceDerivedEvalResult
    {
        bool Available = false;
        SourceVec3 Position{};
        float Confidence = 0.0f;
        std::string Reason;
    };

    // Stable key for referencing a derived role assignment as an input.
    std::string DerivedRoleKey(const Rig::SemanticRoleKey& role);

    // Evaluates a derived role assignment against provided observed-joint samples (keyed by SourceJointDescriptor::StableKey()).
    // Also resolves references to other derived role assignments within the same profile (with cycle protection).
    SourceDerivedEvalResult EvaluateDerivedRoleAssignment(const SourceProfile& profile,
                                                          const Rig::SemanticRoleKey& role,
                                                          const std::unordered_map<std::string, SourceJointSample>& observedSamples);

    // --- Core operations (no name-based inference) ---
    SourceProfileValidationResult ValidateSourceProfile(const SourceProfile& profile);

    // Add a known source joint as unmapped. Fails if duplicate stable key.
    MotionIOStatus AddSourceJoint(SourceProfile& profile, const SourceJointDescriptor& joint);

    // Assign role to an existing observed joint (by stable key). Fails if joint not found.
    // Enforces cardinality: one joint -> at most one role; one role -> at most one assignment (observed or derived).
    MotionIOStatus AssignRole(SourceProfile& profile, const std::string& jointStableKey, const Rig::SemanticRoleKey& role,
                              SourceMappingProvenance provenance = SourceMappingProvenance::Observed);

    // Remove role assignment from a joint (keeps joint as unmapped). Fails if joint not found.
    MotionIOStatus ClearRole(SourceProfile& profile, const std::string& jointStableKey);

    // Remove joint entry entirely.
    MotionIOStatus RemoveSourceJoint(SourceProfile& profile, const std::string& jointStableKey);

    const SourceJointMapping* FindMappingByJointKey(const SourceProfile& profile, const std::string& jointStableKey);
    SourceJointMapping* FindMappingByJointKey(SourceProfile& profile, const std::string& jointStableKey);

    const SourceJointMapping* FindMappingByRole(const SourceProfile& profile, const Rig::SemanticRoleKey& role);
    const SourceDerivedRoleAssignment* FindDerivedMappingByRole(const SourceProfile& profile, const Rig::SemanticRoleKey& role);

    MotionIOStatus AddDerivedRoleAssignment(SourceProfile& profile, const SourceDerivedRoleAssignment& assignment);
    MotionIOStatus RemoveDerivedRoleAssignment(SourceProfile& profile, const Rig::SemanticRoleKey& role);

    std::vector<const SourceJointMapping*> GetMappedJoints(const SourceProfile& profile);
    std::vector<const SourceJointMapping*> GetUnmappedJoints(const SourceProfile& profile);
    std::vector<Rig::SemanticRoleKey> GetMissingBaseRoles(const SourceProfile& profile);

    // --- Serialization (JSON, versioned, deterministic, transactional/atomic) ---
    MotionIOResult<std::string> SerializeSourceProfileToJson(const SourceProfile& profile, bool prettyPrint = true);
    MotionIOResult<SourceProfileLoadResult> DeserializeSourceProfileFromJson(std::string_view jsonText, const SourceProfileLoadOptions& options = {});
    MotionIOResult<SourceProfileSaveResult> SaveSourceProfile(const SourceProfile& profile, const std::filesystem::path& path, const SourceProfileSaveOptions& options = {});
    MotionIOResult<SourceProfileLoadResult> LoadSourceProfile(const std::filesystem::path& path, const SourceProfileLoadOptions& options = {});

    // --- Built-in explicit templates (no inference). ---
    // Returns a template profile. Templates are data; caller may copy/edit.
    SourceProfile MakeMediaPipePoseSourceProfileTemplate();
    // BVH test template for the synthetic BVH used by MotionIO tests (real, exists in repo as test source string).
    // It cannot cover all 11 base roles because the source BVH does not contain those joints; this is reported by validation/missing roles.
    SourceProfile MakeSyntheticBvhTestSourceProfileTemplate();

    // A full 11-role BVH template for a documented test fixture BVH (Tests/Data/MotionIO/minimal_11roles.bvh).
    // The fixture exists in the repository and its joint names/hierarchy are explicit.
    SourceProfile MakeMinimalBvh11RolesSourceProfileTemplate();
}
