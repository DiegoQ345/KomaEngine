#pragma once

#include "IMotionSourceAdapter.hpp"
#include "MotionIOTypes.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::MotionIO
{
    /// Explicit adapter registry (no global singleton).
    /// Ownership: shared_ptr<IMotionSourceAdapter>. The registry owns registered adapters;
    /// callers receive shared_ptr handles for safe shared lifetime. This fits explicit,
    /// testable instances and simple enumeration without transfer-of-ownership pitfalls.
    class MotionAdapterRegistry
    {
    public:
        MotionIOStatus Register(std::shared_ptr<IMotionSourceAdapter> adapter)
        {
            if (!adapter)
                return MotionIOStatus::Failure(MotionIOErrorCode::InvalidInput, "Cannot register null adapter", "register");

            const std::string id(adapter->GetId());
            if (id.empty())
                return MotionIOStatus::Failure(MotionIOErrorCode::EmptyIdentifier, "Adapter id must not be empty", "register");

            if (FindById(id) != nullptr)
                return MotionIOStatus::Failure(MotionIOErrorCode::DuplicateAdapter, "Adapter already registered: " + id, id);

            m_Adapters.push_back(std::move(adapter));
            return MotionIOStatus::Success();
        }

        bool IsRegistered(std::string_view id) const
        {
            return FindById(id) != nullptr;
        }

        std::shared_ptr<IMotionSourceAdapter> FindById(std::string_view id) const
        {
            if (id.empty()) return nullptr;
            for (const auto& a : m_Adapters)
            {
                if (a && a->GetId() == id)
                    return a;
            }
            return nullptr;
        }

        std::vector<std::shared_ptr<IMotionSourceAdapter>> Enumerate() const
        {
            return m_Adapters;
        }

        std::size_t Size() const { return m_Adapters.size(); }

    private:
        std::vector<std::shared_ptr<IMotionSourceAdapter>> m_Adapters;
    };
}
