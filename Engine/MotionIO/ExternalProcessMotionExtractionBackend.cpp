#include "ExternalProcessMotionExtractionBackend.hpp"

#include "ProcessRunner.hpp"
#include "MotionNpzImport.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <thread>

namespace KomaEngine::MotionIO
{
    namespace fs = std::filesystem;
    using json = nlohmann::json;

    namespace
    {
        static std::string ToLower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
            return s;
        }

        static bool IsSupportedVideoExt(const std::string& p)
        {
            std::string ext = ToLower(fs::path(p).extension().string());
            return ext==".mp4"||ext==".avi"||ext==".mov"||ext==".mkv"||ext==".webm"||ext==".m4v";
        }

        static std::string JsonGetString(const json& j, const char* key)
        {
            auto it = j.find(key);
            if (it == j.end() || !it->is_string()) return {};
            return it->get<std::string>();
        }

        static uint64_t JsonGetU64(const json& j, const char* key)
        {
            auto it = j.find(key);
            if (it == j.end()) return 0;
            if (it->is_number_unsigned()) return it->get<uint64_t>();
            if (it->is_number_integer()) { auto v=it->get<int64_t>(); return v<0?0:static_cast<uint64_t>(v); }
            return 0;
        }
    }

    class ExternalProcessMotionExtractionJob final : public MotionExtractionJob
    {
    public:
        ExternalProcessMotionExtractionJob(ExternalProcessMotionBackendConfig cfg,
                                           MotionExtractionInput in,
                                           MotionExtractionOptions opt)
            : m_Config(std::move(cfg)), m_Input(std::move(in)), m_Options(std::move(opt))
        {
            m_Status = MotionExtractionJobStatus::Queued;
            m_Progress.Stage = "queued";
            m_Progress.Message = "Queued";
            StartInternal();
        }

        ~ExternalProcessMotionExtractionJob() override
        {
            Cancel();
            // ensure process is reaped
            m_Process.Join();
        }

        MotionExtractionJobStatus GetStatus() const override
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            return m_Status;
        }

        MotionExtractionProgress GetProgress() const override
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            return m_Progress;
        }

        std::vector<std::string> GetDiagnostics() const override
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            return m_Diagnostics;
        }

        MotionIOResult<MotionExtractionOutput> GetResult() const override
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (m_Status == MotionExtractionJobStatus::Succeeded) return MotionIOResult<MotionExtractionOutput>::Success(m_Output);
            if (m_Status == MotionExtractionJobStatus::Failed || m_Status == MotionExtractionJobStatus::Cancelled || m_Status == MotionExtractionJobStatus::TimedOut)
                return MotionIOResult<MotionExtractionOutput>::Failure(m_Error.Code, m_Error.Message, m_Error.Context);
            return MotionIOResult<MotionExtractionOutput>::Failure(MotionIOErrorCode::ExtractionFailed, "Extraction job not finished", "poll");
        }

        void Cancel() override
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (IsTerminal(m_Status)) return;
            m_CancelRequested = true;
            m_Process.RequestTerminate();
            m_Status = MotionExtractionJobStatus::Cancelled;
            m_Progress.Stage = "cancelled";
            m_Progress.Message = "Cancelled";
            m_Error = {MotionIOErrorCode::Cancelled, "Extraction cancelled", m_Input.VideoPath};
            m_Diagnostics.push_back("Cancellation requested");
            CleanupPartialOutput();
        }

        void Poll() override
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (IsTerminal(m_Status)) return;

            auto pr = m_Process.Poll();
            ConsumeStdout(pr.StdoutChunk);
            ConsumeStderr(pr.StderrChunk);

            if (m_CancelRequested) {
                if (pr.Finished) { /* already marked cancelled */ }
                return;
            }

            // timeout
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_StartTime).count();
            if (m_Config.TimeoutMilliseconds > 0 && elapsed > static_cast<long long>(m_Config.TimeoutMilliseconds))
            {
                m_Process.RequestTerminate();
                m_Process.Join();
                m_Status = MotionExtractionJobStatus::TimedOut;
                m_Progress.Stage = "timeout";
                m_Progress.Message = "Timed out";
                m_Error = {MotionIOErrorCode::Timeout, "Motion extraction timed out", m_Input.VideoPath};
                m_Diagnostics.push_back("Timeout after " + std::to_string(elapsed) + " ms");
                CleanupPartialOutput();
                return;
            }

            if (!pr.Finished) return;

            // process finished
            if (pr.ExitCode != 0)
            {
                std::string msg = "External extraction process failed (exit=" + std::to_string(pr.ExitCode) + ")";
                if (!m_LastErrorMessage.empty()) msg += ": " + m_LastErrorMessage;
                m_Status = MotionExtractionJobStatus::Failed;
                m_Progress.Stage = "error";
                m_Progress.Message = msg;
                m_Error = {MotionIOErrorCode::ExtractionFailed, msg, m_Input.VideoPath};
                CleanupPartialOutput();
                return;
            }

            // success exit - validate output exists
            std::error_code ec;
            if (m_OutputPath.empty() || !fs::exists(m_OutputPath, ec))
            {
                m_Status = MotionExtractionJobStatus::Failed;
                m_Error = {MotionIOErrorCode::IntermediateFileUnavailable, "Extraction reported success but NPZ output was not found", m_OutputPath};
                m_Progress.Stage = "error";
                m_Progress.Message = m_Error.Message;
                return;
            }

            // basic NPZ readability check (schema/import validation happens later too)
            auto doc = ReadNpzDocument(m_OutputPath);
            if (!doc.Ok())
            {
                m_Status = MotionExtractionJobStatus::Failed;
                m_Error = {MotionIOErrorCode::ImportFailed, "Produced NPZ is invalid: " + doc.Error.Message, m_OutputPath};
                m_Progress.Stage = "error";
                m_Progress.Message = m_Error.Message;
                CleanupPartialOutput();
                return;
            }

            m_Output.IntermediateFilePath = m_OutputPath;
            m_Output.BackendId = "external.motion_extract";
            m_Output.Format = "koma.motionextract.mediapipe_pose.npz";
            m_Status = MotionExtractionJobStatus::Succeeded;
            m_Progress.Stage = "complete";
            if (m_Progress.Percent < 0.0f) m_Progress.Percent = 100.0f;
            m_Progress.Message = "Completed";
        }

    private:
        void FailStart(MotionIOErrorCode code, const std::string& msg)
        {
            m_Status = MotionExtractionJobStatus::Failed;
            m_Error = {code, msg, m_Input.VideoPath};
            m_Progress.Stage = "error";
            m_Progress.Message = msg;
            m_Diagnostics.push_back(msg);
        }

        void StartInternal()
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            // Validate config
            if (m_Config.PythonExecutable.empty()) { FailStart(MotionIOErrorCode::ConfigurationError, "PythonExecutable is not configured. Configure a Python interpreter (preferably the MotionExtract venv)."); return; }
            if (m_Config.ToolRoot.empty()) { FailStart(MotionIOErrorCode::ConfigurationError, "ToolRoot is not configured. Configure path to Tools/MotionExtract."); return; }
            if (m_Input.VideoPath.empty()) { FailStart(MotionIOErrorCode::InvalidInput, "VideoPath is empty"); return; }

            std::error_code ec;
            if (!fs::exists(m_Config.PythonExecutable, ec)) { FailStart(MotionIOErrorCode::ProcessStartFailed, "Python executable not found: " + m_Config.PythonExecutable); return; }
            if (!fs::exists(m_Config.ToolRoot, ec)) { FailStart(MotionIOErrorCode::ProcessStartFailed, "MotionExtract ToolRoot not found: " + m_Config.ToolRoot); return; }
            if (!fs::exists(m_Input.VideoPath, ec)) { FailStart(MotionIOErrorCode::InvalidInput, "Input video not found: " + m_Input.VideoPath); return; }
            if (!IsSupportedVideoExt(m_Input.VideoPath)) { FailStart(MotionIOErrorCode::InvalidInput, "Unsupported input video extension: " + m_Input.VideoPath); return; }

            // Resolve output
            fs::path outPath;
            if (!m_Options.OutputDirectory.empty()) outPath = fs::path(m_Options.OutputDirectory);
            else outPath = fs::path(m_Input.VideoPath).parent_path();
            fs::create_directories(outPath, ec);
            std::string stem = fs::path(m_Input.VideoPath).stem().string();
            outPath /= (stem + ".motionextract.npz");
            m_OutputPath = fs::absolute(outPath, ec).string();
            if (ec) { FailStart(MotionIOErrorCode::InternalError, "Failed to resolve output path"); return; }

            // Do not leave stale output from previous run
            if (fs::exists(m_OutputPath, ec)) { fs::remove(m_OutputPath, ec); ec.clear(); }

            std::vector<std::string> args;
            if (!m_Config.ModuleName.empty()) { args.push_back("-m"); args.push_back(m_Config.ModuleName); }
            args.push_back("--input"); args.push_back(fs::absolute(m_Input.VideoPath).string());
            args.push_back("--output"); args.push_back(m_OutputPath);
            args.push_back("--model"); args.push_back(m_Config.DefaultModel.empty()?"full":m_Config.DefaultModel);
            args.push_back("--device"); args.push_back(m_Config.DefaultDevice.empty()?"cpu":m_Config.DefaultDevice);
            args.push_back("--progress-format"); args.push_back("jsonl");
            for (const auto& a : m_Config.ExtraArgs) args.push_back(a);

            ProcessStartInfo psi;
            psi.Executable = m_Config.PythonExecutable;
            psi.Args = args;
            psi.WorkingDirectory = m_Config.ToolRoot;

            m_StartTime = std::chrono::steady_clock::now();
            if (!m_Process.Start(psi))
            {
                FailStart(MotionIOErrorCode::ProcessStartFailed, "Failed to start MotionExtract process: " + m_Process.StartError());
                return;
            }

            m_Status = MotionExtractionJobStatus::Running;
            m_Progress.Stage = "start";
            m_Progress.Message = "Process started";
            m_Diagnostics.push_back("Started: " + m_Config.PythonExecutable);
        }

        void ConsumeStderr(const std::string& chunk)
        {
            if (chunk.empty()) return;
            m_StderrBuffer += chunk;
            size_t pos;
            while ((pos = m_StderrBuffer.find('\n')) != std::string::npos) {
                std::string line = m_StderrBuffer.substr(0, pos);
                if (!line.empty() && line.back()=='\r') line.pop_back();
                m_StderrBuffer.erase(0, pos+1);
                if (!line.empty()) m_Diagnostics.push_back("[stderr] " + line);
            }
        }

        void ConsumeStdout(const std::string& chunk)
        {
            if (chunk.empty()) return;
            m_StdoutBuffer += chunk;
            size_t pos;
            while ((pos = m_StdoutBuffer.find('\n')) != std::string::npos) {
                std::string line = m_StdoutBuffer.substr(0, pos);
                if (!line.empty() && line.back()=='\r') line.pop_back();
                m_StdoutBuffer.erase(0, pos+1);
                if (line.empty()) continue;
                try {
                    auto j = json::parse(line);
                    if (!j.is_object()) { m_Diagnostics.push_back(line); continue; }
                    std::string type = JsonGetString(j, "type");
                    std::string stage = JsonGetString(j, "stage");
                    if (!stage.empty()) m_Progress.Stage = stage;
                    m_Progress.FramesProcessed = JsonGetU64(j, "frames_processed");
                    m_Progress.FramesTotal = JsonGetU64(j, "frames_total");
                    m_Progress.FramesDetected = JsonGetU64(j, "frames_detected");
                    m_Progress.FramesWithoutDetection = JsonGetU64(j, "frames_without_detection");
                    auto msgIt = j.find("message");
                    if (msgIt != j.end() && msgIt->is_string()) m_Progress.Message = msgIt->get<std::string>();
                    if (m_Progress.FramesTotal > 0)
                        m_Progress.Percent = 100.0f * (static_cast<float>(m_Progress.FramesProcessed) / static_cast<float>(m_Progress.FramesTotal));
                    else
                        m_Progress.Percent = -1.0f;
                    if (type == "error") {
                        auto eIt = j.find("error");
                        if (eIt != j.end() && eIt->is_string()) m_LastErrorMessage = eIt->get<std::string>();
                    }
                    if (type == "result" && j.value("ok", false) == true) {
                        // final result event - output path may be included
                        std::string op = JsonGetString(j, "output");
                        if (!op.empty()) m_OutputPath = op;
                    }
                } catch (...) {
                    m_Diagnostics.push_back(line);
                }
            }
        }

        void CleanupPartialOutput()
        {
            if (m_OutputPath.empty()) return;
            std::error_code ec;
            if (fs::exists(m_OutputPath, ec)) fs::remove(m_OutputPath, ec);
        }

        ExternalProcessMotionBackendConfig m_Config;
        MotionExtractionInput m_Input;
        MotionExtractionOptions m_Options;
        std::string m_OutputPath;
        std::string m_StdoutBuffer;
        std::string m_StderrBuffer;
        std::string m_LastErrorMessage;
        ProcessRunner m_Process;
        std::chrono::steady_clock::time_point m_StartTime{};
        mutable std::mutex m_Mutex;
        MotionExtractionJobStatus m_Status = MotionExtractionJobStatus::Queued;
        MotionExtractionProgress m_Progress{};
        std::vector<std::string> m_Diagnostics;
        MotionIOError m_Error{};
        MotionExtractionOutput m_Output{};
        bool m_CancelRequested = false;
    };

    static std::string GetEnvVar(const char* name)
    {
#ifdef _WIN32
        char* buf = nullptr;
        size_t sz = 0;
        if (_dupenv_s(&buf, &sz, name) == 0 && buf != nullptr) {
            std::string v(buf);
            std::free(buf);
            return v;
        }
        if (buf) std::free(buf);
        return {};
#else
        const char* v = std::getenv(name);
        return v ? std::string(v) : std::string{};
#endif
    }

    ExternalProcessMotionBackendConfig ExternalProcessMotionBackendConfig::FromEnvironment()
    {
        ExternalProcessMotionBackendConfig cfg;
        auto py = GetEnvVar("KOMA_MOTIONEXTRACT_PYTHON");
        auto root = GetEnvVar("KOMA_MOTIONEXTRACT_TOOL_ROOT");
        auto model = GetEnvVar("KOMA_MOTIONEXTRACT_MODEL");
        auto device = GetEnvVar("KOMA_MOTIONEXTRACT_DEVICE");
        auto timeout = GetEnvVar("KOMA_MOTIONEXTRACT_TIMEOUT_MS");
        if (!py.empty()) cfg.PythonExecutable = py;
        if (!root.empty()) cfg.ToolRoot = root;
        if (!model.empty()) cfg.DefaultModel = model;
        if (!device.empty()) cfg.DefaultDevice = device;
        if (!timeout.empty()) {
            try { auto v = std::stoul(timeout); if (v > 0) cfg.TimeoutMilliseconds = static_cast<std::uint32_t>(v); } catch (...) {}
        }
        return cfg;
    }

    ExternalProcessMotionExtractionBackend::ExternalProcessMotionExtractionBackend(ExternalProcessMotionBackendConfig config)
        : m_Config(std::move(config))
    {
    }

    std::string_view ExternalProcessMotionExtractionBackend::GetId() const { return "external.motion_extract"; }

    std::vector<std::string> ExternalProcessMotionExtractionBackend::GetSupportedInputTypes() const
    {
        return {"mp4","avi","mov","mkv","webm","m4v"};
    }

    MotionIOResult<MotionExtractionOutput> ExternalProcessMotionExtractionBackend::Extract(
        const MotionExtractionInput& input,
        const MotionExtractionOptions& options) const
    {
        auto job = const_cast<ExternalProcessMotionExtractionBackend*>(this)->Start(input, options);
        // blocking wait (keeps compatibility); poll loop
        while (!IsTerminal(job->GetStatus()))
        {
            job->Poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return job->GetResult();
    }

    std::shared_ptr<MotionExtractionJob> ExternalProcessMotionExtractionBackend::Start(
        const MotionExtractionInput& input,
        const MotionExtractionOptions& options)
    {
        return std::make_shared<ExternalProcessMotionExtractionJob>(m_Config, input, options);
    }
}
