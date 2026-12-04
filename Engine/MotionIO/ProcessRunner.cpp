#include "ProcessRunner.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
#ifdef _WIN32
    static std::wstring Utf8ToWide(const std::string& s)
    {
        if (s.empty()) return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
        if (len <= 0) return L"";
        std::wstring w(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), len);
        if (!w.empty() && w.back() == L'\0') w.pop_back();
        return w;
    }

    static std::wstring QuoteArg(const std::string& arg)
    {
        std::wstring w = Utf8ToWide(arg);
        bool needQuote = w.empty();
        for (wchar_t c : w) {
            if (c == L' ' || c == L'\t' || c == L'\n' || c == L'\v' || c == L'"') { needQuote = true; break; }
        }
        if (!needQuote) return w;
        std::wstring out = L"\"";
        size_t bs = 0;
        for (wchar_t c : w) {
            if (c == L'\\') { ++bs; }
            else if (c == L'"') { out.append(bs * 2 + 1, L'\\'); out.push_back(L'"'); bs = 0; }
            else { if (bs) { out.append(bs, L'\\'); bs = 0; } out.push_back(c); }
        }
        if (bs) out.append(bs * 2, L'\\');
        out.push_back(L'"');
        return out;
    }

    static std::wstring BuildCommandLine(const std::string& exe, const std::vector<std::string>& args)
    {
        std::wstring cmd = QuoteArg(exe);
        for (const auto& a : args) {
            cmd.push_back(L' ');
            cmd += QuoteArg(a);
        }
        return cmd;
    }

    static std::string ReadAvailable(HANDLE h)
    {
        std::string out;
        if (h == nullptr || h == INVALID_HANDLE_VALUE) return out;
        for (;;) {
            DWORD avail = 0;
            if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr))
                break;
            if (avail == 0) break;
            DWORD toRead = std::min<DWORD>(avail, 4096);
            std::vector<char> buf(toRead);
            DWORD read = 0;
            if (!ReadFile(h, buf.data(), toRead, &read, nullptr) || read == 0)
                break;
            out.append(buf.data(), buf.data() + read);
            if (read < toRead) break;
        }
        return out;
    }

    struct ProcessRunner::Impl
    {
        PROCESS_INFORMATION Pi{};
        HANDLE StdoutRead = nullptr;
        HANDLE StdoutWrite = nullptr;
        HANDLE StderrRead = nullptr;
        HANDLE StderrWrite = nullptr;
        bool Started = false;
        bool Finished = false;
        bool Running = false;
        int ExitCodeValue = -1;
        std::string StartErrorMsg;

        Impl() { ZeroMemory(&Pi, sizeof(Pi)); }

        void CloseChildHandles()
        {
            if (StdoutWrite) { CloseHandle(StdoutWrite); StdoutWrite = nullptr; }
            if (StderrWrite) { CloseHandle(StderrWrite); StderrWrite = nullptr; }
        }

        void CloseAll()
        {
            CloseChildHandles();
            if (StdoutRead) { CloseHandle(StdoutRead); StdoutRead = nullptr; }
            if (StderrRead) { CloseHandle(StderrRead); StderrRead = nullptr; }
            if (Pi.hThread) { CloseHandle(Pi.hThread); Pi.hThread = nullptr; }
            if (Pi.hProcess) { CloseHandle(Pi.hProcess); Pi.hProcess = nullptr; }
        }
    };

    ProcessRunner::ProcessRunner() : m_Impl(new Impl()) {}
    ProcessRunner::~ProcessRunner() { if (m_Impl) { RequestTerminate(); Join(); m_Impl->CloseAll(); delete m_Impl; m_Impl = nullptr; } }

    bool ProcessRunner::Start(const ProcessStartInfo& info)
    {
        m_Impl->StartErrorMsg.clear();
        if (m_Impl->Started) { m_Impl->StartErrorMsg = "Process already started"; return false; }
        if (info.Executable.empty()) { m_Impl->StartErrorMsg = "Empty executable"; return false; }

        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        sa.lpSecurityDescriptor = nullptr;

        if (!CreatePipe(&m_Impl->StdoutRead, &m_Impl->StdoutWrite, &sa, 0)) { m_Impl->StartErrorMsg = "CreatePipe stdout failed"; return false; }
        if (!CreatePipe(&m_Impl->StderrRead, &m_Impl->StderrWrite, &sa, 0)) { m_Impl->StartErrorMsg = "CreatePipe stderr failed"; m_Impl->CloseAll(); return false; }
        SetHandleInformation(m_Impl->StdoutRead, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(m_Impl->StderrRead, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags |= STARTF_USESTDHANDLES;
        si.hStdOutput = m_Impl->StdoutWrite;
        si.hStdError = m_Impl->StderrWrite;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

        std::wstring cmd = BuildCommandLine(info.Executable, info.Args);
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');
        std::wstring wd = Utf8ToWide(info.WorkingDirectory);
        const wchar_t* wdPtr = wd.empty() ? nullptr : wd.c_str();

        ZeroMemory(&m_Impl->Pi, sizeof(m_Impl->Pi));
        BOOL ok = CreateProcessW(
            nullptr,
            cmdBuf.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_NO_WINDOW,
            nullptr,
            wdPtr,
            &si,
            &m_Impl->Pi
        );
        if (!ok) {
            DWORD err = GetLastError();
            m_Impl->StartErrorMsg = "CreateProcessW failed (Win32=" + std::to_string(err) + ")";
            m_Impl->CloseAll();
            return false;
        }

        m_Impl->CloseChildHandles(); // parent does not write
        m_Impl->Started = true;
        m_Impl->Running = true;
        m_Impl->Finished = false;
        m_Impl->ExitCodeValue = -1;
        return true;
    }

    ProcessPollResult ProcessRunner::Poll()
    {
        ProcessPollResult r;
        r.Started = m_Impl->Started;
        r.Running = m_Impl->Running;
        r.Finished = m_Impl->Finished;
        r.ExitCode = m_Impl->ExitCodeValue;
        r.StartError = m_Impl->StartErrorMsg;
        if (!m_Impl->Started) return r;

        r.StdoutChunk = ReadAvailable(m_Impl->StdoutRead);
        r.StderrChunk = ReadAvailable(m_Impl->StderrRead);

        if (m_Impl->Running && m_Impl->Pi.hProcess) {
            DWORD wait = WaitForSingleObject(m_Impl->Pi.hProcess, 0);
            if (wait == WAIT_OBJECT_0) {
                DWORD ec = 0;
                if (GetExitCodeProcess(m_Impl->Pi.hProcess, &ec))
                    m_Impl->ExitCodeValue = static_cast<int>(ec);
                else
                    m_Impl->ExitCodeValue = -1;
                m_Impl->Running = false;
                m_Impl->Finished = true;
                // drain remaining output
                for (;;) {
                    std::string a = ReadAvailable(m_Impl->StdoutRead);
                    std::string b = ReadAvailable(m_Impl->StderrRead);
                    if (a.empty() && b.empty()) break;
                    r.StdoutChunk += a;
                    r.StderrChunk += b;
                }
            }
        }
        r.Running = m_Impl->Running;
        r.Finished = m_Impl->Finished;
        r.ExitCode = m_Impl->ExitCodeValue;
        return r;
    }

    void ProcessRunner::RequestTerminate()
    {
        if (m_Impl && m_Impl->Running && m_Impl->Pi.hProcess) {
            TerminateProcess(m_Impl->Pi.hProcess, 1);
        }
    }

    bool ProcessRunner::Join(uint32_t timeoutMs)
    {
        if (!m_Impl || !m_Impl->Started || !m_Impl->Pi.hProcess) return true;
        if (m_Impl->Running) {
            DWORD wait = WaitForSingleObject(m_Impl->Pi.hProcess, timeoutMs);
            if (wait == WAIT_TIMEOUT) {
                return false;
            }
            DWORD ec = 0;
            if (GetExitCodeProcess(m_Impl->Pi.hProcess, &ec)) m_Impl->ExitCodeValue = static_cast<int>(ec);
            m_Impl->Running = false;
            m_Impl->Finished = true;
        }
        // final drain
        (void)ReadAvailable(m_Impl->StdoutRead);
        (void)ReadAvailable(m_Impl->StderrRead);
        return true;
    }

    bool ProcessRunner::IsRunning() const { return m_Impl && m_Impl->Running; }
    int ProcessRunner::ExitCode() const { return m_Impl ? m_Impl->ExitCodeValue : -1; }
    const std::string& ProcessRunner::StartError() const { static std::string empty; return m_Impl ? m_Impl->StartErrorMsg : empty; }

#else
    struct ProcessRunner::Impl { bool Running=false; bool Finished=false; bool Started=false; int Exit=-1; std::string Err="Process runner not implemented on this platform"; };
    ProcessRunner::ProcessRunner() : m_Impl(new Impl()) {}
    ProcessRunner::~ProcessRunner() { delete m_Impl; }
    bool ProcessRunner::Start(const ProcessStartInfo&) { m_Impl->Err="Process runner not implemented on this platform"; return false; }
    ProcessPollResult ProcessRunner::Poll() { return {false,false,false,-1,"","",m_Impl->Err}; }
    void ProcessRunner::RequestTerminate() {}
    bool ProcessRunner::Join(uint32_t) { return true; }
    bool ProcessRunner::IsRunning() const { return false; }
    int ProcessRunner::ExitCode() const { return -1; }
    const std::string& ProcessRunner::StartError() const { return m_Impl->Err; }
#endif
}
