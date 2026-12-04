#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::MotionIO
{
    enum class MotionIOErrorCode
    {
        None = 0,
        EmptyIdentifier,
        DuplicateAdapter,
        AdapterNotFound,
        InvalidInput,
        IntermediateFileUnavailable,
        ExtractionFailed,
        AdaptationFailed,
        InvalidMotionClip,
        NotImplemented,
        InternalError,
        ProcessStartFailed,
        Timeout,
        Cancelled,
        ConfigurationError,
        UnsupportedSchema,
        ImportFailed
    };

    inline std::string_view ToString(MotionIOErrorCode code)
    {
        switch (code)
        {
        case MotionIOErrorCode::None: return "None";
        case MotionIOErrorCode::EmptyIdentifier: return "EmptyIdentifier";
        case MotionIOErrorCode::DuplicateAdapter: return "DuplicateAdapter";
        case MotionIOErrorCode::AdapterNotFound: return "AdapterNotFound";
        case MotionIOErrorCode::InvalidInput: return "InvalidInput";
        case MotionIOErrorCode::IntermediateFileUnavailable: return "IntermediateFileUnavailable";
        case MotionIOErrorCode::ExtractionFailed: return "ExtractionFailed";
        case MotionIOErrorCode::AdaptationFailed: return "AdaptationFailed";
        case MotionIOErrorCode::InvalidMotionClip: return "InvalidMotionClip";
        case MotionIOErrorCode::NotImplemented: return "NotImplemented";
        case MotionIOErrorCode::InternalError: return "InternalError";
        case MotionIOErrorCode::ProcessStartFailed: return "ProcessStartFailed";
        case MotionIOErrorCode::Timeout: return "Timeout";
        case MotionIOErrorCode::Cancelled: return "Cancelled";
        case MotionIOErrorCode::ConfigurationError: return "ConfigurationError";
        case MotionIOErrorCode::UnsupportedSchema: return "UnsupportedSchema";
        case MotionIOErrorCode::ImportFailed: return "ImportFailed";
        }
        return "Unknown";
    }

    struct MotionIOError
    {
        MotionIOErrorCode Code = MotionIOErrorCode::None;
        std::string Message;
        std::string Context;

        bool HasError() const { return Code != MotionIOErrorCode::None; }
    };

    template<typename T>
    struct MotionIOResult
    {
        T Value{};
        MotionIOError Error{};

        bool Ok() const { return !Error.HasError(); }
        bool HasError() const { return Error.HasError(); }

        static MotionIOResult Success(T value)
        {
            return MotionIOResult{std::move(value), {}};
        }

        static MotionIOResult Failure(MotionIOErrorCode code, std::string message, std::string context = {})
        {
            return MotionIOResult{{}, {code, std::move(message), std::move(context)}};
        }
    };

    struct MotionIOStatus
    {
        MotionIOError Error{};

        bool Ok() const { return !Error.HasError(); }
        bool HasError() const { return Error.HasError(); }

        static MotionIOStatus Success() { return {}; }
        static MotionIOStatus Failure(MotionIOErrorCode code, std::string message, std::string context = {})
        {
            return MotionIOStatus{{code, std::move(message), std::move(context)}};
        }
    };

    enum class MotionExtractionJobStatus : std::uint8_t
    {
        Queued = 0,
        Running,
        Succeeded,
        Failed,
        Cancelled,
        TimedOut
    };

    inline std::string_view ToString(MotionExtractionJobStatus s)
    {
        switch (s)
        {
        case MotionExtractionJobStatus::Queued: return "Queued";
        case MotionExtractionJobStatus::Running: return "Running";
        case MotionExtractionJobStatus::Succeeded: return "Succeeded";
        case MotionExtractionJobStatus::Failed: return "Failed";
        case MotionExtractionJobStatus::Cancelled: return "Cancelled";
        case MotionExtractionJobStatus::TimedOut: return "TimedOut";
        }
        return "Unknown";
    }

    inline bool IsTerminal(MotionExtractionJobStatus s)
    {
        return s == MotionExtractionJobStatus::Succeeded
            || s == MotionExtractionJobStatus::Failed
            || s == MotionExtractionJobStatus::Cancelled
            || s == MotionExtractionJobStatus::TimedOut;
    }

    struct MotionExtractionProgress
    {
        std::string Stage; // "start", "model_init", "processing", "complete", "error"
        std::uint64_t FramesProcessed = 0;
        std::uint64_t FramesTotal = 0; // 0 if unknown
        std::uint64_t FramesDetected = 0;
        std::uint64_t FramesWithoutDetection = 0;
        float Percent = -1.0f; // <0 if indeterminate
        std::string Message;
    };

    struct MotionExtractionDiagnostic
    {
        std::string Text;
    };

    struct MotionExtractionInput
    {
        std::string VideoPath;   // Input video path or synthetic input identifier
        std::string InputType;   // Optional hint (e.g. "mp4", "synthetic-video")
    };

    struct MotionExtractionOptions
    {
        // Generic, tool-agnostic options. Backends may ignore unsupported options.
        std::string OutputDirectory;
        std::string PreferredIntermediateFormat; // contract-defined by backend/adapter pair
        bool AllowOverwrite = false;
    };

    struct MotionExtractionOutput
    {
        std::string IntermediateFilePath; // produced intermediate file (contract between backend and adapter)
        std::string BackendId;
        std::string Format; // backend-declared intermediate format identifier
    };
}
