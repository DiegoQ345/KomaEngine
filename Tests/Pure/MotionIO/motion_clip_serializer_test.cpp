#include "Pure/TestSupport.hpp"

#include "MotionIO/MotionClipSerializer.hpp"
#include "MotionIO/MotionEdit.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Rig;

static MotionJointId JHip() { return SemanticRoleKey(SemanticRoles::Hip, Laterality::Center, 0); }
static MotionJointId JL() { return SemanticRoleKey(SemanticRoles::Wrist, Laterality::Left, std::nullopt); }
static MotionJointId JR() { return SemanticRoleKey(SemanticRoles::Wrist, Laterality::Right, std::nullopt); }

static MotionClip MakeClip()
{
    MotionClip c;
    c.Name = "walk_norm";
    c.Coordinates.UpAxis = AxisDirection::PositiveY;
    c.Coordinates.ForwardAxis = AxisDirection::PositiveZ;
    c.Coordinates.RightAxis = AxisDirection::PositiveX;
    c.Coordinates.Hand = Handedness::RightHanded;
    c.Coordinates.Space = CoordinateSpace::World;
    c.Coordinates.UpProvenance = MetadataProvenance::ConfirmedByFormat;
    c.Coordinates.ForwardProvenance = MetadataProvenance::ExplicitUser;
    c.Coordinates.RightProvenance = MetadataProvenance::EstimatedByRigConventions;
    c.Coordinates.HandProvenance = MetadataProvenance::ConfirmedByFormat;
    c.Coordinates.SpaceProvenance = MetadataProvenance::ExplicitUser;

    c.Units.Unit = DistanceUnit::Meters;
    c.Units.MetersPerUnit = 1.0;
    c.Units.UnitProvenance = MetadataProvenance::ConfirmedByFormat;
    c.Units.ScaleProvenance = MetadataProvenance::ExplicitUser;
    c.Units.NormalizedToMeters = true;
    c.Units.BodyScaleApplied = false;

    c.Capabilities.HasTimestamps = true;
    c.Capabilities.HasJointPositions = true;
    c.Capabilities.HasJointRotations = true;
    c.Capabilities.HasRootPosition = true;
    c.Capabilities.HasRootRotation = true;
    c.Capabilities.HasConfidence = true;
    c.Capabilities.HasCoordinateMetadata = true;
    c.Capabilities.HasUnitMetadata = true;

    for (int i = 0; i < 5; ++i)
    {
        MotionFrame f;
        f.TimestampSeconds = i * (1.0 / 30.0);
        MotionRootSample root;
        root.Position = glm::vec3((float)i * 0.1f, 1.0f, -0.2f);
        root.Rotation = glm::normalize(glm::quat(0.99f, 0.01f * i, 0.0f, -0.02f));
        f.Root = root;

        MotionJointSample jl; jl.Joint = JL(); jl.Position = glm::vec3(-0.5f, 1.2f, (float)i * 0.01f); jl.Rotation = glm::quat(1,0,0,0); jl.Confidence = 0.9f;
        MotionJointSample jr; jr.Joint = JR(); jr.Position = glm::vec3( 0.5f, 1.2f, (float)i * 0.01f); jr.Rotation = glm::normalize(glm::quat(0.8f,0.0f,0.6f,0.0f)); jl.Confidence = 0.8f; jr.Confidence = 0.7f;
        MotionJointSample hip; hip.Joint = JHip(); hip.Position = glm::vec3(0.0f, 1.0f, 0.0f);
        // include a joint with only rotation to exercise optionals
        MotionJointSample rotOnly; rotOnly.Joint = SemanticRoleKey(SemanticRoles::Spine, Laterality::Center, 1); rotOnly.Rotation = glm::quat(1,0,0,0);
        f.Joints = {jl, jr, hip, rotOnly};
        c.Frames.push_back(std::move(f));
    }
    return c;
}

static bool NearlyEq(double a, double b, double eps = 0.0) { return std::abs(a-b) <= eps; }
static bool VecEq(const glm::vec3& a, const glm::vec3& b) { return a.x==b.x && a.y==b.y && a.z==b.z; }
static bool QuatEq(const glm::quat& a, const glm::quat& b) { return a.w==b.w && a.x==b.x && a.y==b.y && a.z==b.z; }

static bool ClipEq(const MotionClip& a, const MotionClip& b)
{
    if (a.Name != b.Name) return false;
    if (a.Coordinates.UpAxis!=b.Coordinates.UpAxis || a.Coordinates.ForwardAxis!=b.Coordinates.ForwardAxis || a.Coordinates.RightAxis!=b.Coordinates.RightAxis) return false;
    if (a.Coordinates.Hand!=b.Coordinates.Hand || a.Coordinates.Space!=b.Coordinates.Space) return false;
    if (a.Coordinates.UpProvenance!=b.Coordinates.UpProvenance || a.Coordinates.ForwardProvenance!=b.Coordinates.ForwardProvenance || a.Coordinates.RightProvenance!=b.Coordinates.RightProvenance) return false;
    if (a.Coordinates.HandProvenance!=b.Coordinates.HandProvenance || a.Coordinates.SpaceProvenance!=b.Coordinates.SpaceProvenance) return false;
    if (a.Units.Unit!=b.Units.Unit || a.Units.MetersPerUnit.has_value()!=b.Units.MetersPerUnit.has_value()) return false;
    if (a.Units.MetersPerUnit.has_value() && *a.Units.MetersPerUnit != *b.Units.MetersPerUnit) return false;
    if (a.Units.UnitProvenance!=b.Units.UnitProvenance || a.Units.ScaleProvenance!=b.Units.ScaleProvenance) return false;
    if (a.Units.NormalizedToMeters!=b.Units.NormalizedToMeters || a.Units.BodyScaleApplied!=b.Units.BodyScaleApplied) return false;

    if (a.Capabilities.HasTimestamps!=b.Capabilities.HasTimestamps) return false;
    if (a.Capabilities.HasJointPositions!=b.Capabilities.HasJointPositions) return false;
    if (a.Capabilities.HasJointRotations!=b.Capabilities.HasJointRotations) return false;
    if (a.Capabilities.HasRootPosition!=b.Capabilities.HasRootPosition) return false;
    if (a.Capabilities.HasRootRotation!=b.Capabilities.HasRootRotation) return false;
    if (a.Capabilities.HasConfidence!=b.Capabilities.HasConfidence) return false;
    if (a.Capabilities.HasCoordinateMetadata!=b.Capabilities.HasCoordinateMetadata) return false;
    if (a.Capabilities.HasUnitMetadata!=b.Capabilities.HasUnitMetadata) return false;

    if (a.Frames.size()!=b.Frames.size()) return false;
    for (size_t i=0;i<a.Frames.size();++i) {
        const auto& fa=a.Frames[i]; const auto& fb=b.Frames[i];
        if (fa.TimestampSeconds != fb.TimestampSeconds) return false;
        if (fa.Root.has_value()!=fb.Root.has_value()) return false;
        if (fa.Root) {
            if (fa.Root->Position.has_value()!=fb.Root->Position.has_value()) return false;
            if (fa.Root->Position && !VecEq(*fa.Root->Position,*fb.Root->Position)) return false;
            if (fa.Root->Rotation.has_value()!=fb.Root->Rotation.has_value()) return false;
            if (fa.Root->Rotation && !QuatEq(*fa.Root->Rotation,*fb.Root->Rotation)) return false;
        }
        if (fa.Joints.size()!=fb.Joints.size()) return false;
        for (size_t j=0;j<fa.Joints.size();++j) {
            const auto& ja=fa.Joints[j]; const auto& jb=fb.Joints[j];
            if (!(ja.Joint == jb.Joint)) return false;
            if (ja.Position.has_value()!=jb.Position.has_value()) return false;
            if (ja.Position && !VecEq(*ja.Position,*jb.Position)) return false;
            if (ja.Rotation.has_value()!=jb.Rotation.has_value()) return false;
            if (ja.Rotation && !QuatEq(*ja.Rotation,*jb.Rotation)) return false;
            if (ja.Confidence.has_value()!=jb.Confidence.has_value()) return false;
            if (ja.Confidence && *ja.Confidence != *jb.Confidence) return false;
        }
    }
    return true;
}

int main()
{
    PureTest::Checks c;
    namespace fs = std::filesystem;

    c.Section("08-149 roundtrip save/load");
    {
        MotionClipDocument doc;
        doc.Clip = MakeClip();
        doc.SourceFormat = "bvh";
        doc.SourcePath = "C:/tmp/source_walk.bvh";
        doc.SourceSha256Hex = std::string(64, 'a');

        auto bytes = SerializeMotionClipDocument(doc);
        c.Check(bytes.Ok(), "serialize ok");
        auto loaded = DeserializeMotionClipDocument(bytes.Value.data(), bytes.Value.size());
        c.Check(loaded.Ok(), "deserialize ok");
        if (loaded.Ok()) {
            c.Check(loaded.Value.FormatVersion == MotionClipFormatVersion(), "format version");
            c.Check(loaded.Value.SchemaVersion == 1, "schema version");
            c.Check(loaded.Value.Document.SourceFormat == "bvh", "source format preserved");
            c.Check(loaded.Value.Document.SourcePath == "C:/tmp/source_walk.bvh", "source path preserved");
            c.Check(loaded.Value.Document.SourceSha256Hex == std::string(64,'a'), "source hash preserved");
            c.Check(ClipEq(doc.Clip, loaded.Value.Document.Clip), "clip semantically equal");
        }

        fs::path p = fs::temp_directory_path() / "koma_08_149_roundtrip.komamotion";
        std::error_code ec; fs::remove(p, ec);
        auto sr = SaveMotionClipDocument(doc, p, {});
        c.Check(sr.Ok(), "save ok");
        c.Check(sr.Ok() && fs::exists(p), "file exists");
        auto lr = LoadMotionClipDocument(p, {});
        c.Check(lr.Ok(), "load ok");
        if (lr.Ok()) c.Check(ClipEq(doc.Clip, lr.Value.Document.Clip), "file roundtrip equal");
        fs::remove(p, ec);
    }

    c.Section("08-149 binary identity");
    {
        MotionClipDocument doc; doc.Clip = MakeClip(); doc.SourceFormat="npz"; doc.SourcePath="x"; doc.SourceSha256Hex=std::string(64,'b');
        auto a = SerializeMotionClipDocument(doc);
        auto b = SerializeMotionClipDocument(doc);
        c.Check(a.Ok() && b.Ok(), "serialize twice ok");
        c.Check(a.Value == b.Value, "byte-identical deterministic");
        auto la = DeserializeMotionClipDocument(a.Value.data(), a.Value.size());
        auto lb = DeserializeMotionClipDocument(b.Value.data(), b.Value.size());
        c.Check(la.Ok() && lb.Ok(), "reload twice ok");
        auto aa = SerializeMotionClipDocument(la.Value.Document);
        auto bb = SerializeMotionClipDocument(lb.Value.Document);
        c.Check(aa.Ok() && bb.Ok() && aa.Value == bb.Value, "re-save bytes identical");
    }

    c.Section("08-149 invalid/corrupt/version");
    {
        MotionClipDocument doc; doc.Clip = MakeClip();
        auto bytes = SerializeMotionClipDocument(doc);
        c.Check(bytes.Ok(), "base bytes ok");

        std::vector<std::uint8_t> badMagic = bytes.Value; badMagic[0] = 'X';
        c.Check(!DeserializeMotionClipDocument(badMagic.data(), badMagic.size()).Ok(), "bad magic rejected");

        std::vector<std::uint8_t> badVer = bytes.Value; badVer[8] = 99; // format version LSB
        c.Check(!DeserializeMotionClipDocument(badVer.data(), badVer.size()).Ok(), "bad version rejected");

        std::vector<std::uint8_t> trunc = bytes.Value; trunc.resize(trunc.size()/2);
        c.Check(!DeserializeMotionClipDocument(trunc.data(), trunc.size()).Ok(), "truncated rejected");

        std::vector<std::uint8_t> extra = bytes.Value; extra.push_back(0);
        c.Check(!DeserializeMotionClipDocument(extra.data(), extra.size()).Ok(), "trailing bytes rejected");
    }

    c.Section("08-149 source hash verification");
    {
        fs::path src = fs::temp_directory_path() / "koma_08_149_src.bin";
        fs::path clipPath = fs::temp_directory_path() / "koma_08_149_hash.komamotion";
        { std::ofstream f(src, std::ios::binary); f << "source-content"; }
        std::string h = ComputeSha256File(src.string());
        c.Check(h.size()==64, "source hash computed");

        MotionClipDocument doc; doc.Clip = MakeClip(); doc.SourcePath = src.string(); doc.SourceSha256Hex = h; doc.SourceFormat="bin";
        auto sr = SaveMotionClipDocument(doc, clipPath, {});
        c.Check(sr.Ok(), "save with hash ok");

        MotionClipLoadOptions opt; opt.VerifySourceHashIfPossible = true;
        auto lr = LoadMotionClipDocument(clipPath, opt);
        c.Check(lr.Ok(), "load verifies hash ok");
        c.Check(lr.Ok() && lr.Value.SourceHashVerified, "hash verified");

        // change source
        { std::ofstream f(src, std::ios::binary | std::ios::trunc); f << "changed-content"; }
        auto bad = LoadMotionClipDocument(clipPath, opt);
        c.Check(!bad.Ok(), "hash mismatch rejected");

        // missing source non-blocking by default
        std::error_code ec; fs::remove(src, ec);
        auto missing = LoadMotionClipDocument(clipPath, opt);
        c.Check(missing.Ok() && !missing.Value.SourceHashVerified, "missing source warns but loads");

        opt.RequireSourceFileForHashVerification = true;
        c.Check(!LoadMotionClipDocument(clipPath, opt).Ok(), "missing source strict rejected");

        fs::remove(clipPath, ec);
    }

    c.Section("08-149 save failure does not corrupt existing");
    {
        fs::path p = fs::temp_directory_path() / "koma_08_149_keep.komamotion";
        std::error_code ec; fs::remove(p, ec);
        MotionClipDocument good; good.Clip = MakeClip(); good.SourceFormat="ok";
        c.Check(SaveMotionClipDocument(good, p, {}).Ok(), "initial save ok");
        auto before = LoadMotionClipDocument(p, {});
        c.Check(before.Ok(), "initial load ok");

        // invalid doc (bad hash string) should fail before overwrite
        MotionClipDocument bad = good; bad.SourceSha256Hex = "not-a-hash";
        auto sr = SaveMotionClipDocument(bad, p, {});
        c.Check(!sr.Ok(), "invalid save fails");
        auto after = LoadMotionClipDocument(p, {});
        c.Check(after.Ok() && ClipEq(good.Clip, after.Value.Document.Clip), "existing file preserved");

        fs::remove(p, ec);
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
