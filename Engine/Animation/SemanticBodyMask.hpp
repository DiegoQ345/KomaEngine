#pragma once

#include "Rig/SemanticRole.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-162: Semantic body-group mask.
    // Works on stable semantic identifiers (SemanticRoleKey / role+laterality), never on bone indices.
    //
    // Default-constructed mask is FULL BODY (all roles allowed).
    // A mask can also be constructed as empty (no roles allowed).
    //
    // Matching rules:
    // - If explicit role keys are present, they take precedence for that exact key.
    // - Otherwise group rules apply (role name + laterality categories).
    // - "Full body" flag allows all valid role keys.
    // - Root position/rotation/scale are controlled separately (default: allowed for full body).

    enum class SemanticBodyGroup : std::uint8_t
    {
        RootPelvis = 0,
        Spine,
        HeadNeck,
        LeftArm,
        RightArm,
        LeftLeg,
        RightLeg,
        FullBody
    };

    inline std::string_view ToString(SemanticBodyGroup g)
    {
        switch (g)
        {
        case SemanticBodyGroup::RootPelvis: return "RootPelvis";
        case SemanticBodyGroup::Spine: return "Spine";
        case SemanticBodyGroup::HeadNeck: return "HeadNeck";
        case SemanticBodyGroup::LeftArm: return "LeftArm";
        case SemanticBodyGroup::RightArm: return "RightArm";
        case SemanticBodyGroup::LeftLeg: return "LeftLeg";
        case SemanticBodyGroup::RightLeg: return "RightLeg";
        case SemanticBodyGroup::FullBody: return "FullBody";
        }
        return "Unknown";
    }

    class SemanticBodyMask
    {
    public:
        static SemanticBodyMask FullBody()
        {
            SemanticBodyMask m;
            m.m_FullBody = true;
            m.m_IncludeRootPosition = true;
            m.m_IncludeRootRotation = true;
            m.m_IncludeBodyScale = true;
            return m;
        }

        static SemanticBodyMask Empty()
        {
            SemanticBodyMask m;
            m.m_FullBody = false;
            m.m_IncludeRootPosition = false;
            m.m_IncludeRootRotation = false;
            m.m_IncludeBodyScale = false;
            return m;
        }

        static SemanticBodyMask FromGroups(const std::vector<SemanticBodyGroup>& groups)
        {
            SemanticBodyMask m = Empty();
            for (auto g : groups) m.AddGroup(g);
            return m;
        }

        void Clear()
        {
            m_FullBody = false;
            m_Groups.clear();
            m_ExplicitAllowed.clear();
            m_ExplicitDenied.clear();
            m_IncludeRootPosition = false;
            m_IncludeRootRotation = false;
            m_IncludeBodyScale = false;
        }

        void SetFullBody(bool v)
        {
            m_FullBody = v;
            if (v)
            {
                m_IncludeRootPosition = true;
                m_IncludeRootRotation = true;
                m_IncludeBodyScale = true;
            }
        }

        bool IsFullBody() const { return m_FullBody; }

        void AddGroup(SemanticBodyGroup g)
        {
            if (g == SemanticBodyGroup::FullBody)
            {
                SetFullBody(true);
                return;
            }
            if (!HasGroup(g)) m_Groups.push_back(g);
            if (g == SemanticBodyGroup::RootPelvis)
            {
                m_IncludeRootPosition = true;
                m_IncludeRootRotation = true;
                m_IncludeBodyScale = true;
            }
        }

        void RemoveGroup(SemanticBodyGroup g)
        {
            if (g == SemanticBodyGroup::FullBody) { m_FullBody = false; return; }
            m_Groups.erase(std::remove(m_Groups.begin(), m_Groups.end(), g), m_Groups.end());
            if (g == SemanticBodyGroup::RootPelvis && !HasGroup(SemanticBodyGroup::RootPelvis))
            {
                // keep root flags as explicitly set; do not force off if user wanted them.
            }
        }

        bool HasGroup(SemanticBodyGroup g) const
        {
            if (g == SemanticBodyGroup::FullBody) return m_FullBody;
            return std::find(m_Groups.begin(), m_Groups.end(), g) != m_Groups.end();
        }

        // Explicit per-role override (stable semantic key string).
        void AllowRole(const Rig::SemanticRoleKey& key) { m_ExplicitAllowed.insert(KeyStr(key)); m_ExplicitDenied.erase(KeyStr(key)); }
        void DenyRole(const Rig::SemanticRoleKey& key) { m_ExplicitDenied.insert(KeyStr(key)); m_ExplicitAllowed.erase(KeyStr(key)); }
        void ClearRoleOverride(const Rig::SemanticRoleKey& key) { m_ExplicitAllowed.erase(KeyStr(key)); m_ExplicitDenied.erase(KeyStr(key)); }

        void SetIncludeRootPosition(bool v) { m_IncludeRootPosition = v; }
        void SetIncludeRootRotation(bool v) { m_IncludeRootRotation = v; }
        void SetIncludeBodyScale(bool v) { m_IncludeBodyScale = v; }
        bool IncludesRootPosition() const { return m_FullBody || m_IncludeRootPosition; }
        bool IncludesRootRotation() const { return m_FullBody || m_IncludeRootRotation; }
        bool IncludesBodyScale() const { return m_FullBody || m_IncludeBodyScale; }

        bool AllowsRole(const Rig::SemanticRoleKey& key) const
        {
            if (!key.IsValid()) return false;
            const std::string ks = KeyStr(key);
            if (m_ExplicitDenied.find(ks) != m_ExplicitDenied.end()) return false;
            if (m_ExplicitAllowed.find(ks) != m_ExplicitAllowed.end()) return true;
            if (m_FullBody) return true;

            for (auto g : m_Groups)
            {
                if (GroupMatchesRole(g, key)) return true;
            }
            return false;
        }

        float RoleWeight(const Rig::SemanticRoleKey& key) const
        {
            return AllowsRole(key) ? 1.0f : 0.0f;
        }

    private:
        static std::string KeyStr(const Rig::SemanticRoleKey& key)
        {
            return key.Role.Key + std::string("|") + std::string(Rig::ToString(key.Lat)) + "|" + (key.Index.has_value() ? std::to_string(*key.Index) : std::string("none"));
        }

        static bool IsArmRole(const std::string& role)
        {
            return role == "Clavicle" || role == "Shoulder" || role == "Elbow" || role == "Wrist" || role == "Hand";
        }
        static bool IsLegRole(const std::string& role)
        {
            return role == "Hip" || role == "Knee" || role == "Ankle" || role == "Foot";
        }
        static bool IsSpineRole(const std::string& role)
        {
            return role == "Spine" || role == "Chest" || role == "UpperChest";
        }
        static bool IsHeadNeckRole(const std::string& role)
        {
            return role == "Neck" || role == "Head";
        }
        static bool IsRootPelvisRole(const std::string& role)
        {
            return role == "Pelvis" || role == "Root" || role == "Hips";
        }

        static bool GroupMatchesRole(SemanticBodyGroup g, const Rig::SemanticRoleKey& key)
        {
            const std::string& role = key.Role.Key;
            const auto lat = key.Lat;
            switch (g)
            {
            case SemanticBodyGroup::FullBody: return true;
            case SemanticBodyGroup::RootPelvis: return IsRootPelvisRole(role);
            case SemanticBodyGroup::Spine: return IsSpineRole(role);
            case SemanticBodyGroup::HeadNeck: return IsHeadNeckRole(role);
            case SemanticBodyGroup::LeftArm: return lat == Rig::Laterality::Left && IsArmRole(role);
            case SemanticBodyGroup::RightArm: return lat == Rig::Laterality::Right && IsArmRole(role);
            case SemanticBodyGroup::LeftLeg: return lat == Rig::Laterality::Left && IsLegRole(role);
            case SemanticBodyGroup::RightLeg: return lat == Rig::Laterality::Right && IsLegRole(role);
            }
            return false;
        }

        bool m_FullBody = true;
        std::vector<SemanticBodyGroup> m_Groups;
        std::unordered_set<std::string> m_ExplicitAllowed;
        std::unordered_set<std::string> m_ExplicitDenied;
        bool m_IncludeRootPosition = true;
        bool m_IncludeRootRotation = true;
        bool m_IncludeBodyScale = true;
    };
}
