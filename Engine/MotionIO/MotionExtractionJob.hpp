#pragma once

#include "MotionIOTypes.hpp"

#include <memory>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    /// Async extraction job. Implementations must be safe to poll/destroy from the caller thread.
    /// Poll() advances state observation (and may reap process completion) but must not block
    /// indefinitely. Cancel() requests termination and must clean up child process/resources.
    class MotionExtractionJob
    {
    public:
        virtual ~MotionExtractionJob() = default;

        virtual MotionExtractionJobStatus GetStatus() const = 0;
        virtual MotionExtractionProgress GetProgress() const = 0;
        virtual std::vector<std::string> GetDiagnostics() const = 0;

        /// Returns the final extraction output. Valid only when status is Succeeded.
        virtual MotionIOResult<MotionExtractionOutput> GetResult() const = 0;

        /// Requests cancellation. Idempotent. Must not block the caller indefinitely.
        virtual void Cancel() = 0;

        /// Poll/update state. Non-blocking. Safe to call repeatedly.
        virtual void Poll() = 0;
    };

    /// Simple completed job adapter for synchronous backends.
    class CompletedMotionExtractionJob final : public MotionExtractionJob
    {
    public:
        explicit CompletedMotionExtractionJob(MotionIOResult<MotionExtractionOutput> result)
            : m_Result(std::move(result))
        {
            m_Status = m_Result.Ok() ? MotionExtractionJobStatus::Succeeded : MotionExtractionJobStatus::Failed;
            m_Progress.Stage = m_Result.Ok() ? "complete" : "error";
            m_Progress.Message = m_Result.Ok() ? "Completed" : m_Result.Error.Message;
            if (!m_Result.Ok())
                m_Diagnostics.push_back(m_Result.Error.Message);
        }

        MotionExtractionJobStatus GetStatus() const override { return m_Status; }
        MotionExtractionProgress GetProgress() const override { return m_Progress; }
        std::vector<std::string> GetDiagnostics() const override { return m_Diagnostics; }
        MotionIOResult<MotionExtractionOutput> GetResult() const override { return m_Result; }
        void Cancel() override {}
        void Poll() override {}

    private:
        MotionIOResult<MotionExtractionOutput> m_Result;
        MotionExtractionJobStatus m_Status = MotionExtractionJobStatus::Failed;
        MotionExtractionProgress m_Progress{};
        std::vector<std::string> m_Diagnostics;
    };
}
