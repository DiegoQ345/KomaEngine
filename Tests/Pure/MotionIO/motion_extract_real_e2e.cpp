#include "MotionIO/ExternalProcessMotionExtractionBackend.hpp"
#include "MotionIO/MotionNpzImport.hpp"
#include "Animation/MotionValidation.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static std::string GetArg(int argc, char** argv, const std::string& name, const std::string& def = {})
{
    for (int i = 1; i + 1 < argc; ++i) {
        if (argv[i] == name) return argv[i + 1];
    }
    return def;
}

static bool HasFlag(int argc, char** argv, const std::string& name)
{
    for (int i = 1; i < argc; ++i) if (argv[i] == name) return true;
    return false;
}

int main(int argc, char** argv)
{
    const std::string python = GetArg(argc, argv, "--python");
    const std::string toolRoot = GetArg(argc, argv, "--tool-root");
    const std::string modelPath = GetArg(argc, argv, "--model-path");
    const std::string video = GetArg(argc, argv, "--video");
    const std::string outDirArg = GetArg(argc, argv, "--output-dir");

    if (python.empty() || toolRoot.empty() || video.empty()) {
        std::cerr << "Usage: motion_extract_real_e2e --python <exe> --tool-root <dir> --video <mp4> [--model-path <.task>] [--output-dir <dir>]\n";
        return 2;
    }

    fs::path outDir = outDirArg.empty()
        ? (fs::temp_directory_path() / "koma_08141_real_e2e")
        : fs::path(outDirArg);
    std::error_code ec;
    fs::remove_all(outDir, ec);
    fs::create_directories(outDir, ec);
    if (ec) {
        std::cerr << "FAIL: cannot create output dir: " << outDir.string() << "\n";
        return 2;
    }

    fs::path expectedOut = outDir / (fs::path(video).stem().string() + ".motionextract.npz");
    if (fs::exists(expectedOut, ec)) fs::remove(expectedOut, ec);

    ExternalProcessMotionBackendConfig cfg;
    cfg.PythonExecutable = python;
    cfg.ToolRoot = toolRoot;
    cfg.ModuleName = "motion_extract";
    cfg.DefaultModel = "full";
    cfg.DefaultDevice = "cpu";
    cfg.TimeoutMilliseconds = 10u * 60u * 1000u;
    if (!modelPath.empty()) {
        cfg.ExtraArgs.push_back("--model-path");
        cfg.ExtraArgs.push_back(modelPath);
    }

    ExternalProcessMotionExtractionBackend backend(cfg);
    MotionExtractionInput in;
    in.VideoPath = fs::absolute(video).string();
    in.InputType = "mp4";
    MotionExtractionOptions opt;
    opt.OutputDirectory = fs::absolute(outDir).string();
    opt.AllowOverwrite = true;

    std::cout << "=== 08-141.1 real E2E ===\n";
    std::cout << "python=" << cfg.PythonExecutable << "\n";
    std::cout << "toolRoot=" << cfg.ToolRoot << "\n";
    std::cout << "video=" << in.VideoPath << "\n";
    std::cout << "outputDir=" << opt.OutputDirectory << "\n";
    std::cout << "expectedOutput=" << expectedOut.string() << "\n";
    if (!modelPath.empty()) std::cout << "modelPath=" << modelPath << "\n";

    auto t0 = std::chrono::steady_clock::now();
    auto job = backend.Start(in, opt);
    if (!job) {
        std::cerr << "FAIL: Start returned null job\n";
        return 1;
    }

    size_t progressEvents = 0;
    uint64_t lastFrames = 0;
    bool sawProgress = false;
    bool sawCompleteStage = false;
    std::string lastStage;
    while (!IsTerminal(job->GetStatus())) {
        job->Poll();
        auto p = job->GetProgress();
        if (!p.Stage.empty()) {
            lastStage = p.Stage;
            sawProgress = true;
            if (p.Stage == "complete") sawCompleteStage = true;
        }
        if (p.FramesProcessed > 0 || p.FramesTotal > 0 || !p.Message.empty()) {
            ++progressEvents;
            if (p.FramesProcessed >= lastFrames) lastFrames = p.FramesProcessed;
            if (progressEvents <= 5 || progressEvents % 20 == 0) {
                std::cout << "progress stage=" << p.Stage
                          << " processed=" << p.FramesProcessed
                          << "/" << p.FramesTotal
                          << " detected=" << p.FramesDetected
                          << " pct=" << p.Percent
                          << " msg=" << p.Message << "\n";
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    // final poll/drain
    job->Poll();
    auto t1 = std::chrono::steady_clock::now();
    double totalSeconds = std::chrono::duration<double>(t1 - t0).count();

    auto status = job->GetStatus();
    auto progress = job->GetProgress();
    auto diags = job->GetDiagnostics();
    auto result = job->GetResult();

    std::cout << "final_status=" << ToString(status) << "\n";
    std::cout << "final_stage=" << progress.Stage << "\n";
    std::cout << "progress_events=" << progressEvents << "\n";
    std::cout << "total_seconds=" << totalSeconds << "\n";
    std::cout << "diagnostics_count=" << diags.size() << "\n";
    for (size_t i = 0; i < diags.size() && i < 20; ++i) {
        std::cout << "diag[" << i << "]=" << diags[i] << "\n";
    }

    if (status != MotionExtractionJobStatus::Succeeded) {
        std::cerr << "FAIL: job status=" << ToString(status)
                  << " code=" << (result.HasError() ? ToString(result.Error.Code) : "none")
                  << " msg=" << (result.HasError() ? result.Error.Message : "") << "\n";
        return 1;
    }
    if (!result.Ok()) {
        std::cerr << "FAIL: result not ok: " << result.Error.Message << "\n";
        return 1;
    }

    std::cout << "output=" << result.Value.IntermediateFilePath << "\n";
    if (!fs::exists(result.Value.IntermediateFilePath, ec)) {
        std::cerr << "FAIL: output NPZ missing\n";
        return 1;
    }
    // Ensure not old NPZ: file must be inside our fresh outDir
    auto outAbs = fs::weakly_canonical(fs::path(result.Value.IntermediateFilePath), ec);
    auto dirAbs = fs::weakly_canonical(outDir, ec);
    auto outStr = outAbs.string();
    auto dirStr = dirAbs.string();
    if (outStr.rfind(dirStr, 0) != 0) {
        std::cerr << "FAIL: output NPZ not in expected temp dir\n";
        return 1;
    }

    auto imp = ImportMotionClipFromNpz(result.Value.IntermediateFilePath);
    if (!imp.Ok()) {
        std::cerr << "FAIL: NPZ import failed: " << imp.Error.Message << " @ " << imp.Error.Context << "\n";
        return 1;
    }

    const auto& clip = imp.Value.Clip;
    auto vr = ValidateMotionClip(clip);
    if (vr.HasErrors()) {
        std::cerr << "FAIL: MotionClip invalid: " << vr.Errors.front().Message << "\n";
        return 1;
    }

    if (clip.Frames.empty()) { std::cerr << "FAIL: no frames\n"; return 1; }
    // timestamps
    for (size_t i = 1; i < clip.Frames.size(); ++i) {
        if (!(clip.Frames[i].TimestampSeconds > clip.Frames[i-1].TimestampSeconds)) {
            std::cerr << "FAIL: timestamps not strictly increasing at " << i << "\n";
            return 1;
        }
    }

    // semantic roles / no rot/root
    size_t framesWithJoints = 0;
    size_t minJ = SIZE_MAX, maxJ = 0;
    bool anyRot = false, anyRoot = false;
    bool hasExpectedRoles = false;
    for (const auto& f : clip.Frames) {
        if (!f.Joints.empty()) ++framesWithJoints;
        minJ = std::min(minJ, f.Joints.size());
        maxJ = std::max(maxJ, f.Joints.size());
        if (f.Root.has_value()) anyRoot = true;
        for (const auto& j : f.Joints) {
            if (j.Rotation.has_value()) anyRot = true;
            auto r = j.Joint.Role.Key;
            auto l = j.Joint.Lat;
            if ((r=="Shoulder"||r=="Elbow"||r=="Wrist"||r=="Hip"||r=="Knee"||r=="Ankle") && (l==Laterality::Left||l==Laterality::Right))
                hasExpectedRoles = true;
        }
    }
    if (minJ == SIZE_MAX) minJ = 0;

    std::cout << "frames=" << clip.Frames.size() << "\n";
    std::cout << "frames_with_joints=" << framesWithJoints << "\n";
    std::cout << "joints_per_frame_min=" << minJ << "\n";
    std::cout << "joints_per_frame_max=" << maxJ << "\n";
    std::cout << "has_expected_semantic_roles=" << (hasExpectedRoles ? 1 : 0) << "\n";
    std::cout << "any_rotation=" << (anyRot ? 1 : 0) << "\n";
    std::cout << "any_root=" << (anyRoot ? 1 : 0) << "\n";
    std::cout << "saw_progress=" << (sawProgress ? 1 : 0) << "\n";
    std::cout << "warnings=" << imp.Value.Warnings.size() << "\n";

    bool ok = true;
    if (!hasExpectedRoles) { std::cerr << "FAIL: expected semantic roles missing\n"; ok = false; }
    if (anyRot) { std::cerr << "FAIL: rotations present\n"; ok = false; }
    if (anyRoot) { std::cerr << "FAIL: root present\n"; ok = false; }
    if (!sawProgress) { std::cerr << "FAIL: no progress observed\n"; ok = false; }
    if (framesWithJoints == 0) { std::cerr << "FAIL: no frames with joints\n"; ok = false; }

    if (!ok) return 1;
    std::cout << "RESULT=PASS\n";
    return 0;
}
