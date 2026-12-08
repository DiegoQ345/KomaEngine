#pragma once

#include "AuxiliaryBone.hpp"
#include "BodyGroup.hpp"
#include "BoneRef.hpp"
#include "BoneType.hpp"
#include "CorrectiveBoneDriver.hpp"
#include "DeformationChain.hpp"
#include "SecondaryMotionGroup.hpp"
#include "SemanticRole.hpp"
#include "SkeletonSocket.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace KomaEngine::Rig
{
    /// Version of the SkeletonProfile data schema/format.
    /// Increment when the serialized or semantic meaning of fields changes.
    struct SkeletonProfileVersion
    {
        std::uint32_t Major = 1;
        std::uint32_t Minor = 0;

        friend bool operator==(const SkeletonProfileVersion& a, const SkeletonProfileVersion& b)
        {
            return a.Major == b.Major && a.Minor == b.Minor;
        }

        friend bool operator!=(const SkeletonProfileVersion& a, const SkeletonProfileVersion& b)
        {
            return !(a == b);
        }
    };

    /// Semantic association: (Role, Laterality, optional Index) -> BoneRef.
    /// The key is Role+Laterality+Index; BoneRef identity remains path-based.
    struct SemanticBoneAssociation
    {
        SemanticRoleKey Key;
        BoneRef Bone;
    };

    /// Explicit manual bone type classification. Identity by BoneRef path.
    /// Absence of an entry means Unclassified.
    struct BoneTypeClassification
    {
        BoneRef Bone;
        BoneType Type = BoneType::Unclassified;
    };

    /// Independent skeleton profile data model. No dependency on Assets/Model/Skeleton.
    struct SkeletonProfile
    {
        // Metadata
        std::string Name;
        std::string Id;          // Stable profile identifier (optional but recommended).
        std::string Description; // Optional.
        std::string Author;      // Optional provenance/author.

        // Version
        SkeletonProfileVersion Version{};

        // Bone references (hierarchical, independent of runtime Skeleton indices/pointers).
        std::vector<BoneRef> BoneRefs;

        // Semantic associations. Duplicate semantic keys are not allowed silently.
        std::vector<SemanticBoneAssociation> SemanticAssociations;

        // Body groups. Group identity is by Id (stable). Duplicate Ids not allowed.
        std::vector<BodyGroup> BodyGroups;

        // Explicit bone type classifications. Identity by BoneRef path.
        // Absent entry == Unclassified. Unclassified is not stored explicitly.
        std::vector<BoneTypeClassification> BoneTypeClassifications;

        // Deformation chains. Identity by stable Id. Chains are validated before registration.
        std::vector<DeformationChain> DeformationChains;

        // Auxiliary bone classifications. Identity by BoneRef path. One record per auxiliary bone.
        std::vector<AuxiliaryBoneClassification> AuxiliaryBoneClassifications;

        // 08-167: Corrective bone drivers (additive, optional). Old profiles: empty.
        std::vector<CorrectiveBoneDriverConfig> CorrectiveBoneDrivers;

        // 08-171: Secondary motion groups (config only, no solver). Old profiles: empty.
        std::vector<SecondaryMotionGroup> SecondaryMotionGroups;

        // 08-174: Sockets (local anchor points attached to bone/semantic role). Old profiles: empty.
        std::vector<SkeletonSocket> Sockets;

        SkeletonProfile() = default;

        explicit SkeletonProfile(std::string name)
            : Name(std::move(name))
        {
        }

        void AddBoneRef(BoneRef ref)
        {
            BoneRefs.push_back(std::move(ref));
        }

        bool HasBoneRef(const BoneRef& ref) const
        {
            for (const BoneRef& existing : BoneRefs)
            {
                if (existing == ref)
                    return true;
            }
            return false;
        }

        const BoneRef* FindBoneRefByPath(const std::vector<std::string>& pathSegments) const
        {
            for (const BoneRef& ref : BoneRefs)
            {
                if (ref.PathSegments == pathSegments)
                    return &ref;
            }
            return nullptr;
        }

        // --- Semantic associations ---
        // Policy: Add* rejects duplicates (returns false if same key exists).
        // Set* explicitly replaces existing association with same key.
        // Queries return nullptr / false when not found.

        bool AddSemanticAssociation(SemanticRole role, Laterality laterality, std::optional<std::uint32_t> index, BoneRef bone)
        {
            SemanticRoleKey key{std::move(role), laterality, index};
            if (!key.IsValid())
                return false;
            if (FindSemanticAssociation(key) != nullptr)
                return false;
            SemanticAssociations.push_back({std::move(key), std::move(bone)});
            return true;
        }

        bool AddSemanticAssociation(SemanticRole role, Laterality laterality, BoneRef bone)
        {
            return AddSemanticAssociation(std::move(role), laterality, std::nullopt, std::move(bone));
        }

        bool SetSemanticAssociation(SemanticRole role, Laterality laterality, std::optional<std::uint32_t> index, BoneRef bone)
        {
            SemanticRoleKey key{std::move(role), laterality, index};
            if (!key.IsValid())
                return false;
            for (SemanticBoneAssociation& assoc : SemanticAssociations)
            {
                if (assoc.Key == key)
                {
                    assoc.Bone = std::move(bone);
                    return true;
                }
            }
            SemanticAssociations.push_back({std::move(key), std::move(bone)});
            return true;
        }

        bool SetSemanticAssociation(SemanticRole role, Laterality laterality, BoneRef bone)
        {
            return SetSemanticAssociation(std::move(role), laterality, std::nullopt, std::move(bone));
        }

        bool HasSemanticAssociation(const SemanticRole& role, Laterality laterality, std::optional<std::uint32_t> index = std::nullopt) const
        {
            return FindSemanticAssociation(SemanticRoleKey{role, laterality, index}) != nullptr;
        }

        const BoneRef* GetSemanticBoneRef(const SemanticRole& role, Laterality laterality, std::optional<std::uint32_t> index = std::nullopt) const
        {
            const SemanticBoneAssociation* assoc = FindSemanticAssociation(SemanticRoleKey{role, laterality, index});
            return assoc ? &assoc->Bone : nullptr;
        }

        const SemanticBoneAssociation* FindSemanticAssociation(const SemanticRole& role, Laterality laterality, std::optional<std::uint32_t> index = std::nullopt) const
        {
            return FindSemanticAssociation(SemanticRoleKey{role, laterality, index});
        }

        const SemanticBoneAssociation* FindSemanticAssociation(const SemanticRoleKey& key) const
        {
            if (!key.IsValid())
                return nullptr;
            for (const SemanticBoneAssociation& assoc : SemanticAssociations)
            {
                if (assoc.Key == key)
                    return &assoc;
            }
            return nullptr;
        }

        std::vector<const SemanticBoneAssociation*> FindSemanticAssociationsByRoleAndLaterality(
            const SemanticRole& role,
            Laterality laterality) const
        {
            std::vector<const SemanticBoneAssociation*> result;
            for (const SemanticBoneAssociation& assoc : SemanticAssociations)
            {
                if (assoc.Key.Role == role && assoc.Key.Lat == laterality)
                    result.push_back(&assoc);
            }
            return result;
        }

        // Inverse query: bone -> all semantic keys/associations.
        // Comparison uses BoneRef identity (path), not DisplayName/LeafName.
        std::vector<SemanticRoleKey> GetSemanticKeysForBone(const BoneRef& bone) const
        {
            std::vector<SemanticRoleKey> result;
            if (!bone.IsValid())
                return result;
            for (const SemanticBoneAssociation& assoc : SemanticAssociations)
            {
                if (assoc.Bone == bone)
                    result.push_back(assoc.Key);
            }
            return result;
        }

        std::vector<const SemanticBoneAssociation*> FindSemanticAssociationsByBone(const BoneRef& bone) const
        {
            std::vector<const SemanticBoneAssociation*> result;
            if (!bone.IsValid())
                return result;
            for (const SemanticBoneAssociation& assoc : SemanticAssociations)
            {
                if (assoc.Bone == bone)
                    result.push_back(&assoc);
            }
            return result;
        }

        bool RemoveSemanticAssociation(const SemanticRole& role, Laterality laterality, std::optional<std::uint32_t> index = std::nullopt)
        {
            SemanticRoleKey key{role, laterality, index};
            if (!key.IsValid())
                return false;
            for (std::size_t i = 0; i < SemanticAssociations.size(); ++i)
            {
                if (SemanticAssociations[i].Key == key)
                {
                    SemanticAssociations.erase(SemanticAssociations.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        bool RemoveSemanticAssociation(const SemanticRoleKey& key)
        {
            return RemoveSemanticAssociation(key.Role, key.Lat, key.Index);
        }

        // --- Body groups ---
        // Group identity is by stable Id. Name is editable. Bones are BoneRefs (path identity).
        // Policy: duplicate group Id rejected; invalid/empty Id or Name rejected on create/rename;
        // invalid BoneRef rejected; duplicate BoneRef in same group rejected (by path identity);
        // same BoneRef may belong to multiple different groups. Operations on nonexistent groups fail.

        bool CreateBodyGroup(std::string id, std::string name)
        {
            if (id.empty() || name.empty())
                return false;
            if (HasBodyGroup(id))
                return false;
            BodyGroups.push_back(BodyGroup{std::move(id), std::move(name)});
            return true;
        }

        std::size_t CreateBaseBodyGroups()
        {
            std::size_t created = 0;
            for (const BodyGroup& base : ::KomaEngine::Rig::BodyGroups::CreateBaseGroups())
            {
                if (HasBodyGroup(base.Id))
                    continue;
                BodyGroups.push_back(base);
                ++created;
            }
            return created;
        }

        bool RenameBodyGroup(std::string_view id, std::string newName)
        {
            if (newName.empty())
                return false;
            BodyGroup* group = FindBodyGroup(id);
            if (group == nullptr)
                return false;
            group->Name = std::move(newName);
            return true;
        }

        bool RemoveBodyGroup(std::string_view id)
        {
            for (std::size_t i = 0; i < BodyGroups.size(); ++i)
            {
                if (BodyGroups[i].Id == id)
                {
                    BodyGroups.erase(BodyGroups.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        bool AddBoneToBodyGroup(std::string_view groupId, BoneRef bone)
        {
            if (!bone.IsValid())
                return false;
            BodyGroup* group = FindBodyGroup(groupId);
            if (group == nullptr)
                return false;
            for (const BoneRef& existing : group->Bones)
            {
                if (existing == bone) // path identity
                    return false;
            }
            group->Bones.push_back(std::move(bone));
            return true;
        }

        bool RemoveBoneFromBodyGroup(std::string_view groupId, const BoneRef& bone)
        {
            BodyGroup* group = FindBodyGroup(groupId);
            if (group == nullptr)
                return false;
            for (std::size_t i = 0; i < group->Bones.size(); ++i)
            {
                if (group->Bones[i] == bone) // path identity
                {
                    group->Bones.erase(group->Bones.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        bool HasBodyGroup(std::string_view id) const
        {
            return FindBodyGroup(id) != nullptr;
        }

        BodyGroup* FindBodyGroup(std::string_view id)
        {
            for (BodyGroup& group : BodyGroups)
            {
                if (group.Id == id)
                    return &group;
            }
            return nullptr;
        }

        const BodyGroup* FindBodyGroup(std::string_view id) const
        {
            for (const BodyGroup& group : BodyGroups)
            {
                if (group.Id == id)
                    return &group;
            }
            return nullptr;
        }

        const std::vector<BoneRef>* GetBodyGroupBones(std::string_view id) const
        {
            const BodyGroup* group = FindBodyGroup(id);
            return group ? &group->Bones : nullptr;
        }

        // --- Bone type classification ---
        // Identity: BoneRef path. Classification is unique per BoneRef in the profile.
        // Default: Unclassified (absence of explicit entry). Setting Unclassified removes the entry.
        // A bone can be classified even if not in any group. Classification does not modify groups/semantics.
        // No automatic inference from role/laterality/name/path/group.

        bool SetBoneType(const BoneRef& bone, BoneType type)
        {
            if (!bone.IsValid())
                return false;

            for (std::size_t i = 0; i < BoneTypeClassifications.size(); ++i)
            {
                if (BoneTypeClassifications[i].Bone == bone)
                {
                    if (type == BoneType::Unclassified)
                    {
                        BoneTypeClassifications.erase(BoneTypeClassifications.begin() + static_cast<std::ptrdiff_t>(i));
                        return true;
                    }
                    BoneTypeClassifications[i].Type = type;
                    return true;
                }
            }

            if (type == BoneType::Unclassified)
                return true; // already unclassified by absence

            BoneTypeClassifications.push_back({bone, type});
            return true;
        }

        bool ClearBoneType(const BoneRef& bone)
        {
            return SetBoneType(bone, BoneType::Unclassified);
        }

        BoneType GetBoneType(const BoneRef& bone) const
        {
            if (!bone.IsValid())
                return BoneType::Unclassified;
            for (const BoneTypeClassification& entry : BoneTypeClassifications)
            {
                if (entry.Bone == bone)
                    return entry.Type;
            }
            return BoneType::Unclassified;
        }

        bool HasExplicitBoneType(const BoneRef& bone) const
        {
            if (!bone.IsValid())
                return false;
            for (const BoneTypeClassification& entry : BoneTypeClassifications)
            {
                if (entry.Bone == bone)
                    return true;
            }
            return false;
        }

        // Global queries
        const std::vector<BoneTypeClassification>& GetAllClassifiedBones() const
        {
            return BoneTypeClassifications;
        }

        std::vector<BoneTypeClassification> GetBonesByType(BoneType type) const
        {
            std::vector<BoneTypeClassification> result;
            if (type == BoneType::Unclassified)
            {
                // All known unique bones in profile that have no explicit classification.
                std::vector<BoneRef> known = CollectKnownUniqueBoneRefs();
                for (const BoneRef& b : known)
                {
                    if (!HasExplicitBoneType(b))
                        result.push_back({b, BoneType::Unclassified});
                }
                return result;
            }

            for (const BoneTypeClassification& entry : BoneTypeClassifications)
            {
                if (entry.Type == type)
                    result.push_back(entry);
            }
            return result;
        }

        std::vector<BoneRef> GetUnclassifiedBones() const
        {
            std::vector<BoneRef> result;
            std::vector<BoneRef> known = CollectKnownUniqueBoneRefs();
            for (const BoneRef& b : known)
            {
                if (!HasExplicitBoneType(b))
                    result.push_back(b);
            }
            return result;
        }

        // Public read-only access to known unique BoneRefs collected from profile data.
        std::vector<BoneRef> GetKnownUniqueBoneRefs() const
        {
            return CollectKnownUniqueBoneRefs();
        }

        // Group queries. Nonexistent group: returns empty vector; caller can check HasBodyGroup.
        std::vector<BoneTypeClassification> GetBodyGroupBoneClassifications(std::string_view groupId) const
        {
            std::vector<BoneTypeClassification> result;
            const BodyGroup* group = FindBodyGroup(groupId);
            if (group == nullptr)
                return result;
            for (const BoneRef& bone : group->Bones)
            {
                result.push_back({bone, GetBoneType(bone)});
            }
            return result;
        }

        std::vector<BoneTypeClassification> GetBodyGroupBonesByType(std::string_view groupId, BoneType type) const
        {
            std::vector<BoneTypeClassification> result;
            const BodyGroup* group = FindBodyGroup(groupId);
            if (group == nullptr)
                return result;
            for (const BoneRef& bone : group->Bones)
            {
                const BoneType bt = GetBoneType(bone);
                if (bt == type)
                    result.push_back({bone, bt});
            }
            return result;
        }

        std::vector<BoneRef> GetBodyGroupUnclassifiedBones(std::string_view groupId) const
        {
            std::vector<BoneRef> result;
            const BodyGroup* group = FindBodyGroup(groupId);
            if (group == nullptr)
                return result;
            for (const BoneRef& bone : group->Bones)
            {
                if (!HasExplicitBoneType(bone))
                    result.push_back(bone);
            }
            return result;
        }


        // --- Deformation chains ---
        // Chains are ordered main-bone sequences. Identity by stable Id.
        // Main bone continuity: strict descendant in hierarchy (PathSegments prefix), allowing intermediate nodes.
        // Auxiliaries: Twist/Corrective only, must have explicit compatible classification in this profile,
        // must be on the direct hierarchical path of the segment (strict descendant of Start, strict ancestor of End).
        // Weights: finite, [0,1], sum == 1 with tolerance when auxiliaries exist. No silent normalization.
        // Failed operations do not mutate profile state.

        bool ValidateDeformationChain(const DeformationChain& chain) const
        {
            if (chain.Id.empty())
                return false;
            if (chain.MainBones.size() < 2)
                return false;

            for (std::size_t i = 0; i < chain.MainBones.size(); ++i)
            {
                if (!chain.MainBones[i].IsValid())
                    return false;
                for (std::size_t j = 0; j < i; ++j)
                {
                    if (chain.MainBones[i] == chain.MainBones[j])
                        return false;
                }
            }

            for (std::size_t i = 1; i < chain.MainBones.size(); ++i)
            {
                if (!DeformationChainRules::IsStrictDescendantOf(chain.MainBones[i], chain.MainBones[i - 1]))
                    return false;
            }

            const std::size_t expectedSegments = chain.MainBones.size() - 1;
            if (chain.Segments.size() != expectedSegments)
                return false;

            for (std::size_t i = 0; i < expectedSegments; ++i)
            {
                const DeformationChainSegment& seg = chain.Segments[i];
                if (!(seg.StartBone == chain.MainBones[i]))
                    return false;
                if (!(seg.EndBone == chain.MainBones[i + 1]))
                    return false;
                if (!ValidateDeformationChainSegmentAuxiliaries(seg))
                    return false;
            }

            return true;
        }

        bool AddDeformationChain(DeformationChain chain)
        {
            if (HasDeformationChain(chain.Id))
                return false;
            NormalizeDeformationChainSegments(chain);
            if (!ValidateDeformationChain(chain))
                return false;
            DeformationChains.push_back(std::move(chain));
            return true;
        }

        bool HasDeformationChain(std::string_view id) const
        {
            return FindDeformationChain(id) != nullptr;
        }

        const DeformationChain* GetDeformationChain(std::string_view id) const
        {
            return FindDeformationChain(id);
        }

        const std::vector<DeformationChain>& GetDeformationChains() const
        {
            return DeformationChains;
        }

        bool RemoveDeformationChain(std::string_view id)
        {
            for (std::size_t i = 0; i < DeformationChains.size(); ++i)
            {
                if (DeformationChains[i].Id == id)
                {
                    DeformationChains.erase(DeformationChains.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        const std::vector<DeformationChainSegment>* GetDeformationChainSegments(std::string_view id) const
        {
            const DeformationChain* chain = FindDeformationChain(id);
            return chain ? &chain->Segments : nullptr;
        }

        bool AddAuxiliaryToDeformationChainSegment(std::string_view chainId, std::size_t segmentIndex, AuxiliaryBoneWeight aux)
        {
            DeformationChain* chain = FindDeformationChain(chainId);
            if (chain == nullptr)
                return false;
            if (segmentIndex >= chain->Segments.size())
                return false;

            DeformationChain copy = *chain;
            DeformationChainSegment& seg = copy.Segments[segmentIndex];
            for (const AuxiliaryBoneWeight& existing : seg.Auxiliaries)
            {
                if (existing.Bone == aux.Bone)
                    return false;
            }
            seg.Auxiliaries.push_back(std::move(aux));
            if (!ValidateDeformationChain(copy))
                return false;
            *chain = std::move(copy);
            return true;
        }

        bool RemoveAuxiliaryFromDeformationChainSegment(std::string_view chainId, std::size_t segmentIndex, const BoneRef& auxBone)
        {
            DeformationChain* chain = FindDeformationChain(chainId);
            if (chain == nullptr)
                return false;
            if (segmentIndex >= chain->Segments.size())
                return false;

            DeformationChain copy = *chain;
            DeformationChainSegment& seg = copy.Segments[segmentIndex];
            bool removed = false;
            for (std::size_t i = 0; i < seg.Auxiliaries.size(); ++i)
            {
                if (seg.Auxiliaries[i].Bone == auxBone)
                {
                    seg.Auxiliaries.erase(seg.Auxiliaries.begin() + static_cast<std::ptrdiff_t>(i));
                    removed = true;
                    break;
                }
            }
            if (!removed)
                return false;
            if (!ValidateDeformationChain(copy))
                return false;
            *chain = std::move(copy);
            return true;
        }

        bool SetDeformationChainSegmentAuxiliaries(std::string_view chainId, std::size_t segmentIndex, std::vector<AuxiliaryBoneWeight> auxiliaries)
        {
            DeformationChain* chain = FindDeformationChain(chainId);
            if (chain == nullptr)
                return false;
            if (segmentIndex >= chain->Segments.size())
                return false;
            DeformationChain copy = *chain;
            copy.Segments[segmentIndex].Auxiliaries = std::move(auxiliaries);
            if (!ValidateDeformationChain(copy))
                return false;
            *chain = std::move(copy);
            return true;
        }


        // --- Auxiliary bone classifications ---
        // Identity: BoneRef path. One record per auxiliary bone.
        // AuxiliaryBoneType is specific auxiliary function; BoneType remains general structural classification.
        // Twist/Corrective auxiliaries require matching explicit BoneType (Twist/Corrective) in profile; no auto-fix.
        // Hair/Clothing/Cape/Tail/Accessory do not auto-modify BoneType.
        // References are optional: BoneRef or SemanticRoleKey (mutually exclusive via variant). No auto-resolve.
        // Secondary group uses stable BodyGroup Id; must exist if provided. No auto-create.

        bool RegisterAuxiliaryBone(const BoneRef& bone, AuxiliaryBoneType type,
                                   std::optional<AuxiliaryBoneReference> reference = std::nullopt,
                                   std::optional<std::string> secondaryGroupId = std::nullopt)
        {
            if (!bone.IsValid())
                return false;
            if (!IsValidAuxiliaryBoneType(type))
                return false;
            if (FindAuxiliaryBoneClassification(bone) != nullptr)
                return false;
            if (!ValidateAuxiliaryBoneReference(reference))
                return false;
            if (!ValidateAuxiliarySecondaryGroupId(secondaryGroupId))
                return false;
            if (!ValidateAuxiliaryBoneTypeCompatibility(bone, type))
                return false;

            AuxiliaryBoneClassification c;
            c.Bone = bone;
            c.Type = type;
            c.Reference = std::move(reference);
            c.SecondaryGroupId = std::move(secondaryGroupId);
            AuxiliaryBoneClassifications.push_back(std::move(c));
            return true;
        }

        bool SetAuxiliaryBoneType(const BoneRef& bone, AuxiliaryBoneType type)
        {
            if (!IsValidAuxiliaryBoneType(type))
                return false;
            AuxiliaryBoneClassification* c = FindAuxiliaryBoneClassification(bone);
            if (c == nullptr)
                return false;
            if (!ValidateAuxiliaryBoneTypeCompatibility(bone, type))
                return false;
            c->Type = type;
            return true;
        }

        bool SetAuxiliaryBoneReference(const BoneRef& bone, std::optional<AuxiliaryBoneReference> reference)
        {
            if (!ValidateAuxiliaryBoneReference(reference))
                return false;
            AuxiliaryBoneClassification* c = FindAuxiliaryBoneClassification(bone);
            if (c == nullptr)
                return false;
            c->Reference = std::move(reference);
            return true;
        }

        bool ClearAuxiliaryBoneReference(const BoneRef& bone)
        {
            return SetAuxiliaryBoneReference(bone, std::nullopt);
        }

        bool SetAuxiliaryBoneSecondaryGroup(const BoneRef& bone, std::optional<std::string> secondaryGroupId)
        {
            if (!ValidateAuxiliarySecondaryGroupId(secondaryGroupId))
                return false;
            AuxiliaryBoneClassification* c = FindAuxiliaryBoneClassification(bone);
            if (c == nullptr)
                return false;
            c->SecondaryGroupId = std::move(secondaryGroupId);
            return true;
        }

        bool RemoveAuxiliaryBoneClassification(const BoneRef& bone)
        {
            if (!bone.IsValid())
                return false;
            for (std::size_t i = 0; i < AuxiliaryBoneClassifications.size(); ++i)
            {
                if (AuxiliaryBoneClassifications[i].Bone == bone)
                {
                    AuxiliaryBoneClassifications.erase(AuxiliaryBoneClassifications.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        const AuxiliaryBoneClassification* GetAuxiliaryBoneClassification(const BoneRef& bone) const
        {
            return FindAuxiliaryBoneClassification(bone);
        }

        bool HasAuxiliaryBoneClassification(const BoneRef& bone) const
        {
            return FindAuxiliaryBoneClassification(bone) != nullptr;
        }

        const std::vector<AuxiliaryBoneClassification>& GetAllAuxiliaryBoneClassifications() const
        {
            return AuxiliaryBoneClassifications;
        }

        std::vector<const AuxiliaryBoneClassification*> GetAuxiliaryBonesByType(AuxiliaryBoneType type) const
        {
            std::vector<const AuxiliaryBoneClassification*> result;
            for (const AuxiliaryBoneClassification& c : AuxiliaryBoneClassifications)
            {
                if (c.Type == type)
                    result.push_back(&c);
            }
            return result;
        }

        std::vector<const AuxiliaryBoneClassification*> GetAuxiliaryBonesBySecondaryGroup(std::string_view groupId) const
        {
            std::vector<const AuxiliaryBoneClassification*> result;
            for (const AuxiliaryBoneClassification& c : AuxiliaryBoneClassifications)
            {
                if (c.SecondaryGroupId.has_value() && *c.SecondaryGroupId == groupId)
                    result.push_back(&c);
            }
            return result;
        }

        std::vector<AuxiliaryReferenceDiagnostic> GetAuxiliaryReferenceDiagnostics() const
        {
            std::vector<AuxiliaryReferenceDiagnostic> result;
            for (const AuxiliaryBoneClassification& c : AuxiliaryBoneClassifications)
            {
                if (!c.Reference.has_value())
                {
                    result.push_back({c.Bone, c.Type, AuxiliaryReferenceDiagnosticReason::MissingReference});
                    continue;
                }

                if (!IsAuxiliaryReferenceResolvable(*c.Reference))
                {
                    result.push_back({c.Bone, c.Type, AuxiliaryReferenceDiagnosticReason::UnresolvableReference});
                }
            }
            return result;
        }

        // --- Sockets (08-174) ---
        // Identity by stable Id. Reference: BoneRef or SemanticRoleKey (variant).
        // No runtime global cache. Global is evaluated on demand from current pose.
        const SkeletonSocket* FindSocket(std::string_view id) const
        {
            for (const auto& s : Sockets) if (s.Id == id) return &s;
            return nullptr;
        }
        SkeletonSocket* FindSocket(std::string_view id)
        {
            for (auto& s : Sockets) if (s.Id == id) return &s;
            return nullptr;
        }
        bool HasSocket(std::string_view id) const { return FindSocket(id) != nullptr; }
        const std::vector<SkeletonSocket>& GetSockets() const { return Sockets; }

        bool AddSocket(SkeletonSocket socket)
        {
            if (!socket.IsValid()) return false;
            if (HasSocket(socket.Id)) return false;
            Sockets.push_back(std::move(socket));
            return true;
        }

        bool UpdateSocket(const SkeletonSocket& socket)
        {
            if (!socket.IsValid()) return false;
            SkeletonSocket* existing = FindSocket(socket.Id);
            if (existing == nullptr) return false;
            *existing = socket;
            return true;
        }

        bool RemoveSocket(std::string_view id)
        {
            for (std::size_t i = 0; i < Sockets.size(); ++i)
            {
                if (Sockets[i].Id == id)
                {
                    Sockets.erase(Sockets.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        // Resolve socket reference to BoneRef.
        // - BoneRef reference: returned directly.
        // - SemanticRoleKey reference: resolved via profile semantic association (role+laterality+index).
        std::optional<BoneRef> ResolveSocketBoneRef(const SkeletonSocket& socket) const
        {
            if (std::holds_alternative<BoneRef>(socket.Reference))
            {
                const BoneRef& b = std::get<BoneRef>(socket.Reference);
                if (!b.IsValid()) return std::nullopt;
                return b;
            }
            if (std::holds_alternative<SemanticRoleKey>(socket.Reference))
            {
                const SemanticRoleKey& key = std::get<SemanticRoleKey>(socket.Reference);
                const BoneRef* b = GetSemanticBoneRef(key.Role, key.Lat, key.Index);
                if (b == nullptr || !b->IsValid()) return std::nullopt;
                return *b;
            }
            return std::nullopt;
        }

        // Evaluate socket global transform for the current pose.
        // Convention: socketGlobal = boneGlobal * socketLocal
        std::optional<glm::mat4> EvaluateSocketGlobalTransform(const SkeletonSocket& socket, const SocketEvaluationContext& ctx) const
        {
            const std::optional<BoneRef> boneRef = ResolveSocketBoneRef(socket);
            if (!boneRef.has_value()) return std::nullopt;
            return ::KomaEngine::Rig::EvaluateSocketGlobalTransform(socket, *boneRef, ctx);
        }

        std::optional<glm::mat4> EvaluateSocketGlobalTransform(std::string_view socketId, const SocketEvaluationContext& ctx) const
        {
            const SkeletonSocket* socket = FindSocket(socketId);
            if (socket == nullptr) return std::nullopt;
            return EvaluateSocketGlobalTransform(*socket, ctx);
        }

        // --- Secondary motion groups (08-171, config only / no solver) ---
        // Identity by stable Id. Type is one of Hair/Clothing/Cape/Tail/Accessory.
        // Group config is independent. No automatic bone resolution/creation/classification.

        const SecondaryMotionGroup* FindSecondaryMotionGroup(std::string_view id) const
        {
            for (const auto& g : SecondaryMotionGroups)
                if (g.Id == id) return &g;
            return nullptr;
        }
        SecondaryMotionGroup* FindSecondaryMotionGroup(std::string_view id)
        {
            for (auto& g : SecondaryMotionGroups)
                if (g.Id == id) return &g;
            return nullptr;
        }
        bool HasSecondaryMotionGroup(std::string_view id) const { return FindSecondaryMotionGroup(id) != nullptr; }

        const std::vector<SecondaryMotionGroup>& GetAllSecondaryMotionGroups() const { return SecondaryMotionGroups; }

        std::vector<const SecondaryMotionGroup*> GetSecondaryMotionGroupsByType(SecondaryMotionGroupType type) const
        {
            std::vector<const SecondaryMotionGroup*> out;
            for (const auto& g : SecondaryMotionGroups)
                if (g.Type == type) out.push_back(&g);
            return out;
        }

        bool AddSecondaryMotionGroup(SecondaryMotionGroup group)
        {
            if (!group.IsValidConfig()) return false;
            if (HasSecondaryMotionGroup(group.Id)) return false;
            if (!ValidateSecondaryMotionGroupBoneCompatibility(group)) return false;
            if (HasSecondaryMotionGroupBoneConflict(group, std::string_view{})) return false;
            SecondaryMotionGroups.push_back(std::move(group));
            return true;
        }

        bool UpdateSecondaryMotionGroup(const SecondaryMotionGroup& group)
        {
            // Replace existing group with same Id (identity stable). Fails if missing or invalid.
            if (!group.IsValidConfig()) return false;
            SecondaryMotionGroup* existing = FindSecondaryMotionGroup(group.Id);
            if (existing == nullptr) return false;
            if (!ValidateSecondaryMotionGroupBoneCompatibility(group)) return false;
            if (HasSecondaryMotionGroupBoneConflict(group, group.Id)) return false;
            *existing = group;
            return true;
        }

        bool RemoveSecondaryMotionGroup(std::string_view id)
        {
            for (std::size_t i = 0; i < SecondaryMotionGroups.size(); ++i)
            {
                if (SecondaryMotionGroups[i].Id == id)
                {
                    SecondaryMotionGroups.erase(SecondaryMotionGroups.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        bool SetSecondaryMotionGroupEnabled(std::string_view id, bool enabled)
        {
            SecondaryMotionGroup* g = FindSecondaryMotionGroup(id);
            if (g == nullptr) return false;
            g->Enabled = enabled;
            return true;
        }

        bool GetSecondaryMotionGroupEnabled(std::string_view id, bool& outEnabled) const
        {
            const SecondaryMotionGroup* g = FindSecondaryMotionGroup(id);
            if (g == nullptr) return false;
            outEnabled = g->Enabled;
            return true;
        }

    private:

        bool ValidateSecondaryMotionGroupBoneCompatibility(const SecondaryMotionGroup& group) const
        {
            // If a bone is explicitly classified as an auxiliary, its aux type must match group type.
            // If classified as a non-secondary aux type (Twist/Corrective) or mismatched secondary type, reject.
            for (const auto& chain : group.Chains)
            {
                for (const auto& bone : chain.Bones)
                {
                    const AuxiliaryBoneClassification* c = FindAuxiliaryBoneClassification(bone);
                    if (c == nullptr) continue;
                    if (!SecondaryMotionGroupTypeMatchesAuxiliary(c->Type, group.Type))
                        return false;
                }
            }
            return true;
        }

        // Returns true when group shares any bone with another existing group (excluding ignoreId).
        bool HasSecondaryMotionGroupBoneConflict(const SecondaryMotionGroup& group, std::string_view ignoreId) const
        {
            for (const auto& other : SecondaryMotionGroups)
            {
                if (!ignoreId.empty() && other.Id == ignoreId) continue;
                for (const auto& chainA : group.Chains)
                    for (const auto& boneA : chainA.Bones)
                        for (const auto& chainB : other.Chains)
                            for (const auto& boneB : chainB.Bones)
                                if (boneA == boneB) return true;
            }
            return false;
        }

        DeformationChain* FindDeformationChain(std::string_view id)
        {
            for (DeformationChain& chain : DeformationChains)
            {
                if (chain.Id == id)
                    return &chain;
            }
            return nullptr;
        }

        const DeformationChain* FindDeformationChain(std::string_view id) const
        {
            for (const DeformationChain& chain : DeformationChains)
            {
                if (chain.Id == id)
                    return &chain;
            }
            return nullptr;
        }

        static void NormalizeDeformationChainSegments(DeformationChain& chain)
        {
            const std::size_t expected = (chain.MainBones.size() >= 2) ? (chain.MainBones.size() - 1) : 0;
            if (expected == 0)
                return;
            if (chain.Segments.size() == expected)
                return;

            // If no segments provided, build empty segment shells matching main bones.
            if (chain.Segments.empty())
            {
                chain.Segments.clear();
                for (std::size_t i = 0; i < expected; ++i)
                {
                    DeformationChainSegment seg;
                    seg.StartBone = chain.MainBones[i];
                    seg.EndBone = chain.MainBones[i + 1];
                    chain.Segments.push_back(std::move(seg));
                }
            }
            // Otherwise keep as-is; validation will reject mismatched segments.
        }

        bool ValidateDeformationChainSegmentAuxiliaries(const DeformationChainSegment& seg) const
        {
            float sum = 0.0f;
            for (std::size_t i = 0; i < seg.Auxiliaries.size(); ++i)
            {
                const AuxiliaryBoneWeight& aux = seg.Auxiliaries[i];
                if (!aux.Bone.IsValid())
                    return false;
                if (!DeformationChainRules::IsValidAuxiliaryType(aux.Type))
                    return false;

                const BoneType classified = GetBoneType(aux.Bone);
                if (classified != aux.Type)
                    return false; // requires explicit compatible classification

                if (!DeformationChainRules::IsFiniteWeight(aux.Weight))
                    return false;
                if (aux.Weight < 0.0f || aux.Weight > 1.0f)
                    return false;

                // Auxiliary must belong to the segment branch: on direct hierarchical path between Start and End.
                if (!DeformationChainRules::IsOnDirectPath(aux.Bone, seg.StartBone, seg.EndBone))
                    return false;

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (seg.Auxiliaries[j].Bone == aux.Bone)
                        return false;
                }

                sum += aux.Weight;
            }

            if (!seg.Auxiliaries.empty())
            {
                const float diff = std::fabs(sum - 1.0f);
                if (diff > DeformationChainRules::kWeightSumTolerance)
                    return false;
            }

            return true;
        }


        AuxiliaryBoneClassification* FindAuxiliaryBoneClassification(const BoneRef& bone)
        {
            if (!bone.IsValid())
                return nullptr;
            for (AuxiliaryBoneClassification& c : AuxiliaryBoneClassifications)
            {
                if (c.Bone == bone)
                    return &c;
            }
            return nullptr;
        }

        const AuxiliaryBoneClassification* FindAuxiliaryBoneClassification(const BoneRef& bone) const
        {
            if (!bone.IsValid())
                return nullptr;
            for (const AuxiliaryBoneClassification& c : AuxiliaryBoneClassifications)
            {
                if (c.Bone == bone)
                    return &c;
            }
            return nullptr;
        }

        bool ValidateAuxiliaryBoneReference(const std::optional<AuxiliaryBoneReference>& reference) const
        {
            if (!reference.has_value())
                return true;
            if (std::holds_alternative<BoneRef>(*reference))
            {
                return std::get<BoneRef>(*reference).IsValid();
            }
            if (std::holds_alternative<SemanticRoleKey>(*reference))
            {
                return std::get<SemanticRoleKey>(*reference).IsValid();
            }
            return false;
        }

        bool ValidateAuxiliarySecondaryGroupId(const std::optional<std::string>& secondaryGroupId) const
        {
            if (!secondaryGroupId.has_value())
                return true;
            if (secondaryGroupId->empty())
                return false;
            return HasBodyGroup(*secondaryGroupId);
        }

        bool ValidateAuxiliaryBoneTypeCompatibility(const BoneRef& bone, AuxiliaryBoneType auxType) const
        {
            if (!AuxiliaryBoneTypeRequiresBoneTypeMatch(auxType))
                return true;
            const BoneType bt = GetBoneType(bone);
            return IsAuxiliaryBoneTypeCompatibleWithBoneType(auxType, bt);
        }

        bool IsAuxiliaryReferenceResolvable(const AuxiliaryBoneReference& reference) const
        {
            if (std::holds_alternative<BoneRef>(reference))
            {
                const BoneRef& ref = std::get<BoneRef>(reference);
                if (!ref.IsValid())
                    return false;
                const std::vector<BoneRef> known = CollectKnownUniqueBoneRefs();
                for (const BoneRef& b : known)
                {
                    if (b == ref)
                        return true;
                }
                return false;
            }
            if (std::holds_alternative<SemanticRoleKey>(reference))
            {
                const SemanticRoleKey& key = std::get<SemanticRoleKey>(reference);
                return FindSemanticAssociation(key) != nullptr;
            }
            return false;
        }

        void AppendUniqueKnownBoneRef(std::vector<BoneRef>& out, const BoneRef& bone) const
        {
            if (!bone.IsValid())
                return;
            for (const BoneRef& existing : out)
            {
                if (existing == bone)
                    return;
            }
            out.push_back(bone);
        }

        std::vector<BoneRef> CollectKnownUniqueBoneRefs() const
        {
            std::vector<BoneRef> out;
            for (const BoneRef& b : BoneRefs)
                AppendUniqueKnownBoneRef(out, b);
            for (const BodyGroup& g : BodyGroups)
                for (const BoneRef& b : g.Bones)
                    AppendUniqueKnownBoneRef(out, b);
            for (const SemanticBoneAssociation& a : SemanticAssociations)
                AppendUniqueKnownBoneRef(out, a.Bone);
            for (const BoneTypeClassification& c : BoneTypeClassifications)
                AppendUniqueKnownBoneRef(out, c.Bone);
            for (const AuxiliaryBoneClassification& c : AuxiliaryBoneClassifications)
                AppendUniqueKnownBoneRef(out, c.Bone);
            for (const DeformationChain& chain : DeformationChains)
            {
                for (const BoneRef& b : chain.MainBones)
                    AppendUniqueKnownBoneRef(out, b);
                for (const DeformationChainSegment& seg : chain.Segments)
                    for (const AuxiliaryBoneWeight& aux : seg.Auxiliaries)
                        AppendUniqueKnownBoneRef(out, aux.Bone);
            }
            for (const SecondaryMotionGroup& g : SecondaryMotionGroups)
                for (const SecondaryMotionChain& ch : g.Chains)
                    for (const BoneRef& b : ch.Bones)
                        AppendUniqueKnownBoneRef(out, b);
            for (const SkeletonSocket& s : Sockets)
            {
                if (std::holds_alternative<BoneRef>(s.Reference))
                    AppendUniqueKnownBoneRef(out, std::get<BoneRef>(s.Reference));
                // SemanticRoleKey refs resolve through SemanticAssociations (already collected).
            }
            return out;
        }
    };
}
