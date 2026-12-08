#pragma once

#include "AuxiliaryBone.hpp"
#include "BoneRef.hpp"
#include "BoneType.hpp"
#include "DeformationChain.hpp"
#include "SemanticRole.hpp"
#include "SkeletonProfile.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::Rig
{
    enum class ValidationSeverity
    {
        Error,
        Warning
    };

    inline std::string_view ToString(ValidationSeverity s)
    {
        switch (s)
        {
        case ValidationSeverity::Error: return "Error";
        case ValidationSeverity::Warning: return "Warning";
        }
        return "Unknown";
    }

    enum class ValidationCode
    {
        RequiredSemanticRoleMissing,
        RequiredSemanticRoleInvalidBone,
        RequiredSemanticRoleUnresolvableBone,
        DuplicateSemanticRoleKey,
        DuplicateDeformationChainId,
        DuplicateChainMainBone,
        DuplicateChainSegmentAuxiliary,
        UnresolvableBoneReference,
        InvalidDeformationChain,
        InvalidSecondaryMotionGroup,
        DuplicateSecondaryMotionGroupId,
        DuplicateSocketId,
        InvalidSocket,
        UnresolvableSocketReference,
        AuxiliaryMissingReference,
        AuxiliaryUnresolvableReference,
        BoneUnclassified
    };

    inline std::string_view ToString(ValidationCode c)
    {
        switch (c)
        {
        case ValidationCode::RequiredSemanticRoleMissing: return "RequiredSemanticRoleMissing";
        case ValidationCode::RequiredSemanticRoleInvalidBone: return "RequiredSemanticRoleInvalidBone";
        case ValidationCode::RequiredSemanticRoleUnresolvableBone: return "RequiredSemanticRoleUnresolvableBone";
        case ValidationCode::DuplicateSemanticRoleKey: return "DuplicateSemanticRoleKey";
        case ValidationCode::DuplicateDeformationChainId: return "DuplicateDeformationChainId";
        case ValidationCode::DuplicateChainMainBone: return "DuplicateChainMainBone";
        case ValidationCode::DuplicateChainSegmentAuxiliary: return "DuplicateChainSegmentAuxiliary";
        case ValidationCode::UnresolvableBoneReference: return "UnresolvableBoneReference";
        case ValidationCode::InvalidDeformationChain: return "InvalidDeformationChain";
        case ValidationCode::InvalidSecondaryMotionGroup: return "InvalidSecondaryMotionGroup";
        case ValidationCode::DuplicateSecondaryMotionGroupId: return "DuplicateSecondaryMotionGroupId";
        case ValidationCode::DuplicateSocketId: return "DuplicateSocketId";
        case ValidationCode::InvalidSocket: return "InvalidSocket";
        case ValidationCode::UnresolvableSocketReference: return "UnresolvableSocketReference";
        case ValidationCode::AuxiliaryMissingReference: return "AuxiliaryMissingReference";
        case ValidationCode::AuxiliaryUnresolvableReference: return "AuxiliaryUnresolvableReference";
        case ValidationCode::BoneUnclassified: return "BoneUnclassified";
        }
        return "Unknown";
    }

    struct ValidationDiagnostic
    {
        ValidationCode Code = ValidationCode::UnresolvableBoneReference;
        ValidationSeverity Severity = ValidationSeverity::Error;
        std::string Message;
        std::optional<BoneRef> Bone;
        std::optional<SemanticRoleKey> RoleKey;
        std::optional<std::string> ChainId;
        std::optional<std::string> GroupId;
    };

    struct ValidationResult
    {
        std::vector<ValidationDiagnostic> Diagnostics;

        const std::vector<ValidationDiagnostic>& GetDiagnostics() const { return Diagnostics; }

        std::size_t ErrorCount() const
        {
            std::size_t n = 0;
            for (const auto& d : Diagnostics)
                if (d.Severity == ValidationSeverity::Error) ++n;
            return n;
        }

        std::size_t WarningCount() const
        {
            std::size_t n = 0;
            for (const auto& d : Diagnostics)
                if (d.Severity == ValidationSeverity::Warning) ++n;
            return n;
        }

        bool HasErrors() const { return ErrorCount() > 0; }
        bool HasWarnings() const { return WarningCount() > 0; }
        bool IsValid() const { return !HasErrors(); }
    };

    struct SkeletonProfileValidationConfig
    {
        std::vector<SemanticRoleKey> RequiredSemanticRoles;
    };

    class SkeletonProfileValidator
    {
    public:
        ValidationResult Validate(const SkeletonProfile& profile, const SkeletonProfileValidationConfig& config = {}) const
        {
            ValidationResult result;
            const std::vector<BoneRef> known = profile.GetKnownUniqueBoneRefs();
            ValidateRequiredSemanticRoles(profile, config, known, result);
            ValidateDuplicates(profile, result);
            ValidateUnresolvableBoneReferences(profile, known, result);
            ValidateDeformationChains(profile, result);
            ValidateAuxiliaryReferences(profile, result);
            ValidateSecondaryMotionGroups(profile, result);
            ValidateSockets(profile, result);
            ValidateUnclassifiedBones(profile, known, result);
            return result;
        }
    private:
        static bool ContainsBone(const std::vector<BoneRef>& known, const BoneRef& bone)
        { for (const BoneRef& b : known) if (b == bone) return true; return false; }
        static std::string BonePath(const BoneRef& bone)
        { return bone.IsValid() ? bone.ToPathString() : "<invalid-bone>"; }
        static std::string RoleKeyText(const SemanticRoleKey& key)
        {
            std::string s = key.Role.Key; s += ":"; s += std::string(ToString(key.Lat));
            if (key.Index.has_value()) { s += "["; s += std::to_string(*key.Index); s += "]"; }
            return s;
        }
        static void AddDiag(ValidationResult& r, ValidationCode code, ValidationSeverity sev, std::string msg,
                            std::optional<BoneRef> bone = std::nullopt,
                            std::optional<SemanticRoleKey> role = std::nullopt,
                            std::optional<std::string> chainId = std::nullopt,
                            std::optional<std::string> groupId = std::nullopt)
        {
            ValidationDiagnostic d; d.Code=code; d.Severity=sev; d.Message=std::move(msg);
            d.Bone=std::move(bone); d.RoleKey=std::move(role); d.ChainId=std::move(chainId); d.GroupId=std::move(groupId);
            r.Diagnostics.push_back(std::move(d));
        }
        static void ValidateRequiredSemanticRoles(const SkeletonProfile& profile, const SkeletonProfileValidationConfig& config,
                                                  const std::vector<BoneRef>& known, ValidationResult& result)
        {
            for (const SemanticRoleKey& req : config.RequiredSemanticRoles)
            {
                const SemanticBoneAssociation* assoc = profile.FindSemanticAssociation(req);
                if (assoc == nullptr)
                { AddDiag(result, ValidationCode::RequiredSemanticRoleMissing, ValidationSeverity::Error,
                          "Required semantic role missing: " + RoleKeyText(req), std::nullopt, req); continue; }
                if (!assoc->Bone.IsValid())
                { AddDiag(result, ValidationCode::RequiredSemanticRoleInvalidBone, ValidationSeverity::Error,
                          "Required semantic role has invalid bone: " + RoleKeyText(req), assoc->Bone, req); continue; }
                if (!ContainsBone(known, assoc->Bone))
                { AddDiag(result, ValidationCode::RequiredSemanticRoleUnresolvableBone, ValidationSeverity::Error,
                          "Required semantic role bone is not resolvable in profile: " + RoleKeyText(req) + " -> " + BonePath(assoc->Bone), assoc->Bone, req); }
            }
        }
        static void ValidateDuplicates(const SkeletonProfile& profile, ValidationResult& result)
        {
            for (std::size_t i=0;i<profile.SemanticAssociations.size();++i)
                for (std::size_t j=i+1;j<profile.SemanticAssociations.size();++j)
                    if (profile.SemanticAssociations[i].Key == profile.SemanticAssociations[j].Key)
                        AddDiag(result, ValidationCode::DuplicateSemanticRoleKey, ValidationSeverity::Error,
                                "Duplicate semantic role key: " + RoleKeyText(profile.SemanticAssociations[i].Key),
                                profile.SemanticAssociations[i].Bone, profile.SemanticAssociations[i].Key);
            for (std::size_t i=0;i<profile.DeformationChains.size();++i)
                for (std::size_t j=i+1;j<profile.DeformationChains.size();++j)
                    if (profile.DeformationChains[i].Id == profile.DeformationChains[j].Id)
                        AddDiag(result, ValidationCode::DuplicateDeformationChainId, ValidationSeverity::Error,
                                "Duplicate deformation chain id: " + profile.DeformationChains[i].Id, std::nullopt, std::nullopt, profile.DeformationChains[i].Id);
            for (const DeformationChain& chain : profile.DeformationChains)
            {
                for (std::size_t i=0;i<chain.MainBones.size();++i)
                    for (std::size_t j=i+1;j<chain.MainBones.size();++j)
                        if (chain.MainBones[i]==chain.MainBones[j])
                            AddDiag(result, ValidationCode::DuplicateChainMainBone, ValidationSeverity::Error,
                                    "Duplicate main bone in chain '" + chain.Id + "': " + BonePath(chain.MainBones[i]), chain.MainBones[i], std::nullopt, chain.Id);
                for (std::size_t si=0; si<chain.Segments.size(); ++si)
                {
                    const DeformationChainSegment& seg = chain.Segments[si];
                    for (std::size_t i=0;i<seg.Auxiliaries.size();++i)
                        for (std::size_t j=i+1;j<seg.Auxiliaries.size();++j)
                            if (seg.Auxiliaries[i].Bone == seg.Auxiliaries[j].Bone)
                                AddDiag(result, ValidationCode::DuplicateChainSegmentAuxiliary, ValidationSeverity::Error,
                                        "Duplicate auxiliary in chain '" + chain.Id + "' segment " + std::to_string(si) + ": " + BonePath(seg.Auxiliaries[i].Bone),
                                        seg.Auxiliaries[i].Bone, std::nullopt, chain.Id);
                }
            }
        }
        static void ReportUnresolvableBoneRef(const std::vector<BoneRef>& known, ValidationResult& result,
                                              const BoneRef& bone, const std::string& where,
                                              std::optional<std::string> chainId = std::nullopt,
                                              std::optional<std::string> groupId = std::nullopt)
        {
            if (!bone.IsValid())
            { AddDiag(result, ValidationCode::UnresolvableBoneReference, ValidationSeverity::Error,
                      "Invalid bone reference in " + where + ": " + BonePath(bone), bone, std::nullopt, chainId, groupId); return; }
            if (!ContainsBone(known, bone))
            { AddDiag(result, ValidationCode::UnresolvableBoneReference, ValidationSeverity::Error,
                      "Unresolvable bone reference in " + where + ": " + BonePath(bone), bone, std::nullopt, chainId, groupId); }
        }
        static void ValidateUnresolvableBoneReferences(const SkeletonProfile& profile, const std::vector<BoneRef>& known, ValidationResult& result)
        {
            for (const auto& a : profile.SemanticAssociations)
                ReportUnresolvableBoneRef(known, result, a.Bone, "semantic association " + RoleKeyText(a.Key));
            for (const auto& g : profile.BodyGroups)
                for (const auto& b : g.Bones)
                    ReportUnresolvableBoneRef(known, result, b, "body group '" + g.Id + "'", std::nullopt, g.Id);
            for (const auto& c : profile.BoneTypeClassifications)
                ReportUnresolvableBoneRef(known, result, c.Bone, "bone type classification");
            for (const auto& chain : profile.DeformationChains)
            {
                for (const auto& b : chain.MainBones)
                    ReportUnresolvableBoneRef(known, result, b, "deformation chain '" + chain.Id + "' main bone", chain.Id);
                for (std::size_t si=0; si<chain.Segments.size(); ++si)
                {
                    const auto& seg = chain.Segments[si];
                    ReportUnresolvableBoneRef(known, result, seg.StartBone, "deformation chain '" + chain.Id + "' segment " + std::to_string(si) + " start", chain.Id);
                    ReportUnresolvableBoneRef(known, result, seg.EndBone, "deformation chain '" + chain.Id + "' segment " + std::to_string(si) + " end", chain.Id);
                    for (const auto& aux : seg.Auxiliaries)
                        ReportUnresolvableBoneRef(known, result, aux.Bone, "deformation chain '" + chain.Id + "' segment " + std::to_string(si) + " auxiliary", chain.Id);
                }
            }
            for (const auto& c : profile.AuxiliaryBoneClassifications)
            {
                ReportUnresolvableBoneRef(known, result, c.Bone, "auxiliary classification");
                // BoneRef reference targets are reported in ValidateAuxiliaryReferences (4.5) as
                // AuxiliaryUnresolvableReference to avoid duplicate diagnostics.
            }
        }
        static void ValidateDeformationChains(const SkeletonProfile& profile, ValidationResult& result)
        {
            for (const DeformationChain& chain : profile.DeformationChains)
            {
                if (profile.ValidateDeformationChain(chain)) continue;
                if (chain.Id.empty())
                    AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain: empty id", std::nullopt, std::nullopt, chain.Id);
                if (chain.MainBones.size() < 2)
                    AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': needs at least 2 main bones", std::nullopt, std::nullopt, chain.Id);
                for (std::size_t i=0;i<chain.MainBones.size();++i)
                {
                    const BoneRef& b = chain.MainBones[i];
                    if (!b.IsValid())
                        AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': invalid main bone at index " + std::to_string(i), b, std::nullopt, chain.Id);
                    for (std::size_t j=i+1;j<chain.MainBones.size();++j)
                        if (b==chain.MainBones[j])
                            AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': duplicate main bone " + BonePath(b), b, std::nullopt, chain.Id);
                    if (i>0 && b.IsValid() && chain.MainBones[i-1].IsValid() && !DeformationChainRules::IsStrictDescendantOf(b, chain.MainBones[i-1]))
                        AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': broken hierarchy between " + BonePath(chain.MainBones[i-1]) + " and " + BonePath(b), b, std::nullopt, chain.Id);
                }
                const std::size_t expectedSegments = (chain.MainBones.size()>=2)?(chain.MainBones.size()-1):0;
                if (chain.Segments.size() != expectedSegments)
                    AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': segment count mismatch", std::nullopt, std::nullopt, chain.Id);
                for (std::size_t i=0; i<chain.Segments.size() && i<expectedSegments; ++i)
                {
                    const auto& seg = chain.Segments[i];
                    if (!(seg.StartBone == chain.MainBones[i]) || !(seg.EndBone == chain.MainBones[i+1]))
                        AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': segment " + std::to_string(i) + " does not match main bones", std::nullopt, std::nullopt, chain.Id);
                    float sum=0.0f;
                    for (std::size_t ai=0; ai<seg.Auxiliaries.size(); ++ai)
                    {
                        const auto& aux = seg.Auxiliaries[ai];
                        if (!aux.Bone.IsValid() || !DeformationChainRules::IsValidAuxiliaryType(aux.Type))
                            AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': invalid auxiliary in segment " + std::to_string(i), aux.Bone, std::nullopt, chain.Id);
                        const BoneType bt = profile.GetBoneType(aux.Bone);
                        if (bt != aux.Type)
                            AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': auxiliary type mismatch for " + BonePath(aux.Bone), aux.Bone, std::nullopt, chain.Id);
                        if (!DeformationChainRules::IsFiniteWeight(aux.Weight) || aux.Weight < 0.0f || aux.Weight > 1.0f)
                            AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': invalid weight for " + BonePath(aux.Bone), aux.Bone, std::nullopt, chain.Id);
                        if (seg.StartBone.IsValid() && seg.EndBone.IsValid() && aux.Bone.IsValid() && !DeformationChainRules::IsOnDirectPath(aux.Bone, seg.StartBone, seg.EndBone))
                            AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': auxiliary outside segment path " + BonePath(aux.Bone), aux.Bone, std::nullopt, chain.Id);
                        for (std::size_t aj=ai+1; aj<seg.Auxiliaries.size(); ++aj)
                            if (aux.Bone == seg.Auxiliaries[aj].Bone)
                                AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': duplicate auxiliary " + BonePath(aux.Bone), aux.Bone, std::nullopt, chain.Id);
                        sum += aux.Weight;
                    }
                    if (!seg.Auxiliaries.empty() && std::fabs(sum - 1.0f) > DeformationChainRules::kWeightSumTolerance)
                        AddDiag(result, ValidationCode::InvalidDeformationChain, ValidationSeverity::Error, "Invalid deformation chain '" + chain.Id + "': auxiliary weight sum mismatch in segment " + std::to_string(i), std::nullopt, std::nullopt, chain.Id);
                }
            }
        }
        static void ValidateAuxiliaryReferences(const SkeletonProfile& profile, ValidationResult& result)
        {
            const std::vector<AuxiliaryReferenceDiagnostic> auxDiags = profile.GetAuxiliaryReferenceDiagnostics();
            for (const AuxiliaryReferenceDiagnostic& d : auxDiags)
            {
                if (d.Reason == AuxiliaryReferenceDiagnosticReason::MissingReference)
                    AddDiag(result, ValidationCode::AuxiliaryMissingReference, ValidationSeverity::Warning,
                            "Auxiliary bone missing reference: " + BonePath(d.Bone) + " type=" + std::string(ToString(d.Type)), d.Bone);
                else if (d.Reason == AuxiliaryReferenceDiagnosticReason::UnresolvableReference)
                    AddDiag(result, ValidationCode::AuxiliaryUnresolvableReference, ValidationSeverity::Error,
                            "Auxiliary bone has unresolvable reference: " + BonePath(d.Bone) + " type=" + std::string(ToString(d.Type)), d.Bone);
            }
        }
        static void ValidateSockets(const SkeletonProfile& profile, ValidationResult& result)
        {
            for (std::size_t i = 0; i < profile.Sockets.size(); ++i)
            {
                const SkeletonSocket& s = profile.Sockets[i];
                if (!s.HasValidId())
                    AddDiag(result, ValidationCode::InvalidSocket, ValidationSeverity::Error,
                            "Socket has empty id (index " + std::to_string(i) + ")", std::nullopt, std::nullopt, std::nullopt, std::nullopt);
                for (std::size_t j = i + 1; j < profile.Sockets.size(); ++j)
                {
                    if (!s.Id.empty() && s.Id == profile.Sockets[j].Id)
                        AddDiag(result, ValidationCode::DuplicateSocketId, ValidationSeverity::Error,
                                "Duplicate socket id: " + s.Id, std::nullopt, std::nullopt, std::nullopt, std::nullopt);
                }
                if (!s.HasValidReference())
                    AddDiag(result, ValidationCode::InvalidSocket, ValidationSeverity::Error,
                            "Socket has invalid reference: " + s.Id, std::nullopt, std::nullopt, std::nullopt, std::nullopt);
                if (!s.HasFiniteLocalOffset())
                    AddDiag(result, ValidationCode::InvalidSocket, ValidationSeverity::Error,
                            "Socket has non-finite local offset: " + s.Id, std::nullopt, std::nullopt, std::nullopt, std::nullopt);
                if (!s.HasValidLocalRotation())
                    AddDiag(result, ValidationCode::InvalidSocket, ValidationSeverity::Error,
                            "Socket has invalid (zero/non-finite) rotation: " + s.Id, std::nullopt, std::nullopt, std::nullopt, std::nullopt);
                if (!s.HasValidLocalScale())
                    AddDiag(result, ValidationCode::InvalidSocket, ValidationSeverity::Error,
                            "Socket has invalid (zero/non-finite) scale: " + s.Id, std::nullopt, std::nullopt, std::nullopt, std::nullopt);

                // Reference resolvability
                if (std::holds_alternative<BoneRef>(s.Reference))
                {
                    const BoneRef& b = std::get<BoneRef>(s.Reference);
                    if (b.IsValid())
                    {
                        const auto known = profile.GetKnownUniqueBoneRefs();
                        if (!ContainsBone(known, b))
                            AddDiag(result, ValidationCode::UnresolvableSocketReference, ValidationSeverity::Error,
                                    "Socket bone reference not resolvable in profile: " + s.Id + " -> " + BonePath(b), b, std::nullopt, std::nullopt, std::nullopt);
                    }
                }
                else if (std::holds_alternative<SemanticRoleKey>(s.Reference))
                {
                    const SemanticRoleKey& k = std::get<SemanticRoleKey>(s.Reference);
                    if (k.IsValid() && profile.FindSemanticAssociation(k) == nullptr)
                        AddDiag(result, ValidationCode::UnresolvableSocketReference, ValidationSeverity::Error,
                                "Socket semantic role reference not resolvable in profile: " + s.Id + " -> " + RoleKeyText(k), std::nullopt, k, std::nullopt, std::nullopt);
                }
            }
        }

        static void ValidateSecondaryMotionGroups(const SkeletonProfile& profile, ValidationResult& result)
        {
            for (std::size_t i = 0; i < profile.SecondaryMotionGroups.size(); ++i)
            {
                const auto& g = profile.SecondaryMotionGroups[i];
                if (!g.IsValidConfig())
                {
                    AddDiag(result, ValidationCode::InvalidSecondaryMotionGroup, ValidationSeverity::Error,
                            "Invalid secondary motion group config: " + g.Id, std::nullopt, std::nullopt, std::nullopt, g.Id);
                }
                for (std::size_t j = i + 1; j < profile.SecondaryMotionGroups.size(); ++j)
                {
                    if (g.Id == profile.SecondaryMotionGroups[j].Id)
                        AddDiag(result, ValidationCode::DuplicateSecondaryMotionGroupId, ValidationSeverity::Error,
                                "Duplicate secondary motion group id: " + g.Id, std::nullopt, std::nullopt, std::nullopt, g.Id);
                }
                // bone compatibility with auxiliary classifications
                for (const auto& chain : g.Chains)
                {
                    for (const auto& bone : chain.Bones)
                    {
                        const AuxiliaryBoneClassification* c = profile.GetAuxiliaryBoneClassification(bone);
                        if (c != nullptr && !SecondaryMotionGroupTypeMatchesAuxiliary(c->Type, g.Type))
                        {
                            AddDiag(result, ValidationCode::InvalidSecondaryMotionGroup, ValidationSeverity::Error,
                                    "Secondary motion group bone has incompatible auxiliary type: " + BonePath(bone) + " group=" + g.Id,
                                    bone, std::nullopt, std::nullopt, g.Id);
                        }
                    }
                }
                // cross-group bone sharing
                for (std::size_t j = i + 1; j < profile.SecondaryMotionGroups.size(); ++j)
                {
                    const auto& other = profile.SecondaryMotionGroups[j];
                    for (const auto& ca : g.Chains)
                        for (const auto& ba : ca.Bones)
                            for (const auto& cb : other.Chains)
                                for (const auto& bb : cb.Bones)
                                    if (ba == bb)
                                        AddDiag(result, ValidationCode::InvalidSecondaryMotionGroup, ValidationSeverity::Error,
                                                "Bone shared across secondary motion groups: " + BonePath(ba) + " groups=" + g.Id + "," + other.Id,
                                                ba, std::nullopt, std::nullopt, g.Id);
                }
            }
        }

        static void ValidateUnclassifiedBones(const SkeletonProfile& profile, const std::vector<BoneRef>& known, ValidationResult& result)
        {
            for (const BoneRef& bone : known)
                if (bone.IsValid() && !profile.HasExplicitBoneType(bone))
                    AddDiag(result, ValidationCode::BoneUnclassified, ValidationSeverity::Warning,
                            "Bone without explicit classification: " + BonePath(bone), bone);
        }
    };
}
