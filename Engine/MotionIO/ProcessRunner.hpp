#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct ProcessStartInfo
    {
        std::string Executable; // path to exe
        std::vector<std::string> Args; // argv[1..], not including executable
        std::string WorkingDirectory; // optional
    };

    struct ProcessPollResult
    {
        bool Running = false;
        bool Finished = false;
        bool Started = false;
        int ExitCode = -1;
        std::string StdoutChunk;
        std::string StderrChunk;
        std::string StartError;
    };

    /// Minimal process runner (Windows implementation in .cpp). No shell invocation.
    class ProcessRunner
    {
    public:
        ProcessRunner();
        ~ProcessRunner();

        ProcessRunner(const ProcessRunner&) = delete;
        ProcessRunner& operator=(const ProcessRunner&) = delete;

        bool Start(const ProcessStartInfo& info);
        ProcessPollResult Poll(); // non-blocking
        void RequestTerminate();  // best-effort terminate
        bool Join(uint32_t timeoutMs = 5000); // wait until finished/reaped; returns false on timeout
        bool IsRunning() const;
        int ExitCode() const;
        const std::string& StartError() const;

    private:
        struct Impl;
        Impl* m_Impl = nullptr;
    };
}
