#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::Rig
{
    enum class Laterality
    {
        Left,
        Right,
        Center
    };

    inline std::string_view ToString(Laterality l)
    {
        switch (l)
        {
        case Laterality::Left: return "Left";
        case Laterality::Right: return "Right";
        case Laterality::Center: return "Center";
        }
        return "Unknown";
    }

    inline bool IsValidLaterality(Laterality l)
    {
        return l == Laterality::Left || l == Laterality::Right || l == Laterality::Center;
    }

    /// Extensible semantic role identified by a stable string key.
    /// Not a closed enum: any client can create custom roles without modifying Engine/Rig.
    struct SemanticRole
    {
        std::string Key;

        SemanticRole() = default;
        explicit SemanticRole(std::string key) : Key(std::move(key)) {}
        explicit SemanticRole(std::string_view key) : Key(key) {}
        SemanticRole(const char* key) : Key(key) {}

        bool IsValid() const { return !Key.empty(); }

        friend bool operator==(const SemanticRole& a, const SemanticRole& b) { return a.Key == b.Key; }
        friend bool operator!=(const SemanticRole& a, const SemanticRole& b) { return !(a == b); }
        friend bool operator<(const SemanticRole& a, const SemanticRole& b) { return a.Key < b.Key; }
    };

    // Base anatomical roles (stable keys).
    namespace SemanticRoles
    {
        inline const SemanticRole Pelvis{"Pelvis"};
        inline const SemanticRole Spine{"Spine"};
        inline const SemanticRole Neck{"Neck"};
        inline const SemanticRole Head{"Head"};
        inline const SemanticRole Clavicle{"Clavicle"};
        inline const SemanticRole Shoulder{"Shoulder"};
        inline const SemanticRole Elbow{"Elbow"};
        inline const SemanticRole Wrist{"Wrist"};
        inline const SemanticRole Hip{"Hip"};
        inline const SemanticRole Knee{"Knee"};
        inline const SemanticRole Ankle{"Ankle"};

        inline std::vector<SemanticRole> BaseRoles()
        {
            return {Pelvis, Spine, Neck, Head, Clavicle, Shoulder, Elbow, Wrist, Hip, Knee, Ankle};
        }
    }

    /// Optional registry for discoverability and explicit custom-role registration.
    /// Registration is not required to use a SemanticRole in associations, but provides
    /// a clear API for clients to register custom roles at runtime.
    class SemanticRoleRegistry
    {
    public:
        SemanticRoleRegistry()
        {
            for (const SemanticRole& r : SemanticRoles::BaseRoles())
                m_Roles.push_back(r);
        }

        bool RegisterRole(SemanticRole role)
        {
            if (!role.IsValid())
                return false;
            if (IsRegistered(role))
                return false;
            m_Roles.push_back(std::move(role));
            return true;
        }

        bool IsRegistered(const SemanticRole& role) const
        {
            for (const SemanticRole& r : m_Roles)
                if (r == role)
                    return true;
            return false;
        }

        const std::vector<SemanticRole>& GetRoles() const { return m_Roles; }

        std::size_t GetBaseRoleCount() const { return 11; }

    private:
        std::vector<SemanticRole> m_Roles;
    };

    /// Query/identity key for semantic bone associations.
    struct SemanticRoleKey
    {
        SemanticRole Role;
        Laterality Lat = Laterality::Center;
        std::optional<std::uint32_t> Index; // optional for roles like Spine

        SemanticRoleKey() = default;
        SemanticRoleKey(SemanticRole role, Laterality lat, std::optional<std::uint32_t> index = std::nullopt)
            : Role(std::move(role)), Lat(lat), Index(index) {}

        bool IsValid() const
        {
            return Role.IsValid() && IsValidLaterality(Lat);
        }

        friend bool operator==(const SemanticRoleKey& a, const SemanticRoleKey& b)
        {
            return a.Role == b.Role && a.Lat == b.Lat && a.Index == b.Index;
        }

        friend bool operator!=(const SemanticRoleKey& a, const SemanticRoleKey& b)
        {
            return !(a == b);
        }
    };
}
