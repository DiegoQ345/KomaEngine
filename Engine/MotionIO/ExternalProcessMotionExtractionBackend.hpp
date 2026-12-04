#pragma once

#include "IMotionExtractionBackend.hpp"
#include "MotionExtractionJob.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct ExternalProcessMotionBackendConfig
    {
        std::string PythonExecutable; // e.g. path to venv/Scripts/python.exe
        std::string ToolRoot;         // directory containing Tools/MotionExtract (working dir / import root)
        std::string ModuleName = "motion_extract";
        std::string DefaultModel = "full";
        std::string DefaultDevice = "cpu"; // cpu|gpu
        std::uint32_t TimeoutMilliseconds = 10u * 60u * 1000u; // 10 min
        std::vector<std::string> ExtraArgs; // strictly controlled additional args (no shell interpolation)

        /// Returns true when minimum required fields are set (paths may still not exist).
        bool IsConfigured() const { return !PythonExecutable.empty() && !ToolRoot.empty(); }

        /// Loads config from environment variables. Empty/unset values are left as-is.
        /// Supported: KOMA_MOTIONEXTRACT_PYTHON, KOMA_MOTIONEXTRACT_TOOL_ROOT,
        /// KOMA_MOTIONEXTRACT_MODEL, KOMA_MOTIONEXTRACT_DEVICE, KOMA_MOTIONEXTRACT_TIMEOUT_MS.
        static ExternalProcessMotionBackendConfig FromEnvironment();
    };

    class ExternalProcessMotionExtractionBackend final : public IMotionExtractionBackend
    {
    public:
        explicit ExternalProcessMotionExtractionBackend(ExternalProcessMotionBackendConfig config);

        std::string_view GetId() const override;
        std::vector<std::string> GetSupportedInputTypes() const override;

        MotionIOResult<MotionExtractionOutput> Extract(
            const MotionExtractionInput& input,
            const MotionExtractionOptions& options = {}) const override;

        std::shared_ptr<MotionExtractionJob> Start(
            const MotionExtractionInput& input,
            const MotionExtractionOptions& options = {}) override;

        const ExternalProcessMotionBackendConfig& GetConfig() const { return m_Config; }

    private:
        ExternalProcessMotionBackendConfig m_Config;
    };
}
