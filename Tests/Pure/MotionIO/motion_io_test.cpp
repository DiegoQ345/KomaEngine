#include "Pure/TestSupport.hpp"

#include "MotionIO/DummyMotionExtractionBackend.hpp"
#include "MotionIO/DummyMotionSourceAdapter.hpp"
#include "MotionIO/MotionAdapterRegistry.hpp"
#include "Animation/MotionValidation.hpp"

#include <memory>

using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Animation;

static void TestInterfaces(PureTest::Checks& c)
{
    c.Section("08-138 Interfaces");
    DummyMotionSourceAdapter adapter;
    DummyMotionExtractionBackend backend;

    c.Check(adapter.GetId() == "dummy.motion_source", "adapter id");
    c.Check(backend.GetId() == "dummy.motion_extraction", "backend id");
    auto srcTypes = adapter.GetSupportedSourceTypes();
    c.Check(!srcTypes.empty() && srcTypes[0] == "koma.synthetic.motion", "adapter supported source types");
    auto inTypes = backend.GetSupportedInputTypes();
    c.Check(inTypes.size() == 2, "backend supported input types");
}

static void TestRegistry(PureTest::Checks& c)
{
    c.Section("08-138 Registry");
    MotionAdapterRegistry reg;
    c.Check(reg.Size() == 0, "registry starts empty");
    c.Check(!reg.IsRegistered("dummy.motion_source"), "not registered initially");

    auto a1 = std::make_shared<DummyMotionSourceAdapter>();
    auto r1 = reg.Register(a1);
    c.Check(r1.Ok(), "register ok");
    c.Check(reg.Size() == 1, "size 1 after register");
    c.Check(reg.IsRegistered("dummy.motion_source"), "is registered");
    c.Check(reg.FindById("dummy.motion_source") != nullptr, "find by id");
    c.Check(reg.Enumerate().size() == 1, "enumerate size 1");

    auto rDup = reg.Register(std::make_shared<DummyMotionSourceAdapter>());
    c.Check(!rDup.Ok() && rDup.Error.Code == MotionIOErrorCode::DuplicateAdapter, "duplicate rejected");
    c.Check(reg.Size() == 1, "size unchanged after duplicate");

    auto rNull = reg.Register(nullptr);
    c.Check(!rNull.Ok() && rNull.Error.Code == MotionIOErrorCode::InvalidInput, "null rejected");

    // empty id adapter
    class EmptyIdAdapter final : public IMotionSourceAdapter {
    public:
        std::string_view GetId() const override { return ""; }
        std::vector<std::string> GetSupportedSourceTypes() const override { return {}; }
        MotionCapabilities GetCapabilities(const MotionSourceInput&) const override { return {}; }
        MotionIOResult<MotionSourceOutput> Read(const MotionSourceInput&) const override {
            return MotionIOResult<MotionSourceOutput>::Failure(MotionIOErrorCode::InvalidInput,"","");
        }
    };
    auto rEmpty = reg.Register(std::make_shared<EmptyIdAdapter>());
    c.Check(!rEmpty.Ok() && rEmpty.Error.Code == MotionIOErrorCode::EmptyIdentifier, "empty id rejected");
    c.Check(reg.Size() == 1, "size unchanged after empty id");

    c.Check(reg.FindById("missing") == nullptr, "missing adapter returns null");

    // independence between instances
    MotionAdapterRegistry reg2;
    c.Check(reg2.Size() == 0, "second registry independent");
    c.Check(!reg2.IsRegistered("dummy.motion_source"), "second registry does not share registrations");
}

static void TestDummyBackend(PureTest::Checks& c)
{
    c.Section("08-138 Dummy backend");
    DummyMotionExtractionBackend backend;
    MotionExtractionInput in{"video.mp4", "mp4-test"};
    auto ok = backend.Extract(in, {});
    c.Check(ok.Ok(), "valid extraction ok");
    c.Check(ok.Value.IntermediateFilePath == "video.mp4.koma_synth_motion", "intermediate path");
    c.Check(ok.Value.BackendId == "dummy.motion_extraction", "backend id in output");
    c.Check(ok.Value.Format == "koma.synthetic.motion", "format");

    MotionExtractionInput badPath{"", "mp4-test"};
    auto bad1 = backend.Extract(badPath);
    c.Check(!bad1.Ok() && bad1.Error.Code == MotionIOErrorCode::InvalidInput, "empty path rejected");

    MotionExtractionInput badType{"video.mp4", ""};
    auto bad2 = backend.Extract(badType);
    c.Check(!bad2.Ok() && bad2.Error.Code == MotionIOErrorCode::InvalidInput, "empty type rejected");

    MotionExtractionInput badUnsupported{"video.mov", "mov"};
    auto bad3 = backend.Extract(badUnsupported);
    c.Check(!bad3.Ok() && bad3.Error.Code == MotionIOErrorCode::InvalidInput, "unsupported type rejected");
}

static void TestDummyAdapter(PureTest::Checks& c)
{
    c.Section("08-138 Dummy adapter");
    DummyMotionSourceAdapter adapter;
    MotionSourceInput in{"video.mp4.koma_synth_motion", "koma.synthetic.motion"};
    auto caps = adapter.GetCapabilities(in);
    c.Check(caps.HasJointPositions && caps.HasRootPosition && caps.HasTimestamps, "capabilities declared");

    auto ok = adapter.Read(in);
    c.Check(ok.Ok(), "read ok");
    c.Check(ValidateMotionClip(ok.Value.Clip).Ok(), "clip valid");
    c.Check(ok.Value.Capabilities.HasJointPositions == true, "output capabilities positions");
    c.Check(ok.Value.Capabilities.HasJointRotations == false, "output capabilities no rotations");
    c.Check(ok.Value.Clip.Capabilities.HasJointPositions == ok.Value.Capabilities.HasJointPositions, "clip caps coherent");

    MotionSourceInput badEmpty{"", "koma.synthetic.motion"};
    auto bad1 = adapter.Read(badEmpty);
    c.Check(!bad1.Ok() && bad1.Error.Code == MotionIOErrorCode::InvalidInput, "empty path rejected");

    MotionSourceInput badType{"file.x", "unknown"};
    auto bad2 = adapter.Read(badType);
    c.Check(!bad2.Ok() && bad2.Error.Code == MotionIOErrorCode::InvalidInput, "unsupported type rejected");

    MotionSourceInput unavailable{"unavailable.koma_synth_motion", "koma.synthetic.motion"};
    auto bad3 = adapter.Read(unavailable);
    c.Check(!bad3.Ok() && bad3.Error.Code == MotionIOErrorCode::IntermediateFileUnavailable, "unavailable intermediate rejected");

    MotionSourceInput badClip{"badclip.koma_synth_motion", "koma.synthetic.motion"};
    auto bad4 = adapter.Read(badClip);
    c.Check(!bad4.Ok() && bad4.Error.Code == MotionIOErrorCode::InvalidMotionClip, "invalid clip rejected");
}

static void TestIntegratedFlow(PureTest::Checks& c)
{
    c.Section("08-138 Integrated flow");
    DummyMotionExtractionBackend backend;
    DummyMotionSourceAdapter adapter;

    MotionExtractionInput vin{"capture.mp4", "mp4-test"};
    auto extracted = backend.Extract(vin);
    c.Check(extracted.Ok(), "backend produced intermediate");

    MotionSourceInput sin{extracted.Value.IntermediateFilePath, extracted.Value.Format};
    auto adapted = adapter.Read(sin);
    c.Check(adapted.Ok(), "adapter consumed intermediate");
    c.Check(ValidateMotionClip(adapted.Value.Clip).Ok(), "integrated MotionClip valid");
    c.Check(adapted.Value.Capabilities.HasJointPositions, "integrated capabilities positions");
    c.Check(adapted.Value.Capabilities.HasConfidence, "integrated capabilities confidence");
    c.Check(adapted.Value.Clip.Frames.size() == 3, "integrated clip has frames");
}

int main()
{
    PureTest::Checks c;
    TestInterfaces(c);
    TestRegistry(c);
    TestDummyBackend(c);
    TestDummyAdapter(c);
    TestIntegratedFlow(c);

    std::cout << "\n=== 08-138 MotionIO summary ===\n";
    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\nTotal:  " << c.Total() << "\n";
    return c.Failed == 0 ? 0 : 1;
}
