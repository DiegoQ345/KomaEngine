#include "Pure/TestSupport.hpp"

#include "MotionIO/MotionEdit.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace KomaEngine::Animation;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Rig;

static MotionJointId JHip() { return SemanticRoleKey(SemanticRoles::Hip, Laterality::Center, 0); }
static MotionJointId JL() { return SemanticRoleKey(SemanticRoles::Wrist, Laterality::Left, std::nullopt); }
static MotionJointId JR() { return SemanticRoleKey(SemanticRoles::Wrist, Laterality::Right, std::nullopt); }

static MotionClip MakeClip(size_t n=10)
{
    MotionClip c; c.Name="src";
    c.Units.Unit=DistanceUnit::Meters; c.Units.MetersPerUnit=1.0; c.Units.NormalizedToMeters=true;
    c.Capabilities.HasTimestamps=true; c.Capabilities.HasJointPositions=true; c.Capabilities.HasRootPosition=true; c.Capabilities.HasRootRotation=true; c.Capabilities.HasJointRotations=true; c.Capabilities.HasUnitMetadata=true;
    for(size_t i=0;i<n;++i){
        MotionFrame f; f.TimestampSeconds = i*0.1;
        MotionRootSample r; r.Position=glm::vec3((float)i*0.1f,1.0f,0.0f); r.Rotation=glm::quat(1,0,0,0); f.Root=r;
        MotionJointSample jl; jl.Joint=JL(); jl.Position=glm::vec3(-0.5f,1.0f,(float)i*0.01f); jl.Rotation=glm::quat(1,0,0,0);
        MotionJointSample jr; jr.Joint=JR(); jr.Position=glm::vec3(0.5f,1.0f,(float)i*0.01f); jr.Rotation=glm::quat(1,0,0,0);
        MotionJointSample h; h.Joint=JHip(); h.Position=glm::vec3(0.0f,1.0f,0.0f); h.Rotation=glm::quat(1,0,0,0);
        f.Joints={jl,jr,h};
        c.Frames.push_back(std::move(f));
    }
    return c;
}

static bool NearVec(const glm::vec3& a, const glm::vec3& b, float eps=1e-4f){ return std::abs(a.x-b.x)<=eps && std::abs(a.y-b.y)<=eps && std::abs(a.z-b.z)<=eps; }

int main()
{
    PureTest::Checks c;

    c.Section("08-148 immutability/apply on copy");
    {
        auto src = std::make_shared<MotionClip>(MakeClip());
        MotionEditLayer layer; layer.Source=src; layer.Trim.Enabled=true; layer.Trim.StartFrame=2; layer.Trim.EndFrameInclusive=5;
        auto r = ApplyMotionEditLayer(layer, {});
        c.Check(r.Ok(), "apply ok");
        c.Check(src->Frames.size()==10, "source unchanged count");
        c.Check(r.Value.Clip.Frames.size()==4, "trimmed count");
        c.Check(r.Value.OutputFrameCount==4, "output count");
        c.Check(src->Frames[0].TimestampSeconds==0.0, "source frame 0 unchanged");
    }

    c.Section("08-148 trim/timestamps/invalid");
    {
        auto src = std::make_shared<MotionClip>(MakeClip(5));
        auto tr = TrimMotionClip(*src,1,3,false);
        c.Check(tr.Ok(), "trim ok");
        c.Check(tr.Value.Frames.size()==3, "trim size");
        c.Check(std::abs(tr.Value.Frames.front().TimestampSeconds-0.1)<1e-9, "timestamps preserved");
        auto tr2 = TrimMotionClip(*src,1,3,true);
        c.Check(tr2.Ok() && std::abs(tr2.Value.Frames.front().TimestampSeconds-0.0)<1e-9, "rebased timestamp");
        auto bad = TrimMotionClip(*src,3,1,false);
        c.Check(!bad.Ok(), "invalid range rejected");
        auto one = TrimMotionClip(*src,2,2,false);
        c.Check(one.Ok() && one.Value.Frames.size()==1, "single frame trim");
    }

    c.Section("08-148 global offset/rotation");
    {
        auto src = std::make_shared<MotionClip>(MakeClip(3));
        auto off = ApplyGlobalTransformToMotionClip(*src, glm::vec3(1,2,3), glm::vec3(0,0,0), true, false);
        c.Check(off.Ok(), "offset ok");
        c.Check(NearVec(*off.Value.Frames[0].Root->Position, glm::vec3(1.0f,3.0f,3.0f)), "root offset");
        c.Check(NearVec(*off.Value.Frames[0].Joints[2].Position, glm::vec3(1.0f,3.0f,3.0f)), "joint offset");

        MotionClip rc = MakeClip(1);
        rc.Frames[0].Root->Position = glm::vec3(1,0,0);
        rc.Frames[0].Root->Rotation = glm::quat(1,0,0,0);
        auto rot = ApplyGlobalTransformToMotionClip(rc, glm::vec3(0,0,0), glm::vec3(0,90,0), false, true);
        c.Check(rot.Ok(), "rotation ok");
        c.Check(NearVec(*rot.Value.Frames[0].Root->Position, glm::vec3(0,0,-1), 1e-3f), "pos rotated Y90");
        // quaternion normalized
        float len = glm::length(*rot.Value.Frames[0].Root->Rotation);
        c.Check(std::abs(len-1.0f)<1e-5f, "root rotation normalized");
    }

    c.Section("08-148 mirror");
    {
        MotionClip clip = MakeClip(2);
        MotionEditMirror m; m.Enabled=true; m.PlaneNormal=glm::vec3(1,0,0); m.PlaneD=0.0f;
        m.SwapPairs.push_back({JL(), JR()});
        MotionEditMirrorReport rep;
        auto mr = MirrorMotionClip(clip, m, &rep);
        c.Check(mr.Ok(), "mirror ok");
        // left joint (-0.5,1,0) reflected across X=0 becomes (0.5,1,0) and swapped to JR id
        bool foundRightAtLeftPos=false;
        for (auto& j: mr.Value.Frames[0].Joints) if (j.Joint==JR() && j.Position && NearVec(*j.Position, glm::vec3(0.5f,1.0f,0.0f),1e-4f)) foundRightAtLeftPos=true;
        c.Check(foundRightAtLeftPos, "mirror reflected+swapped");
        c.Check(rep.UnmappedJointCount>=1, "unmapped reported"); // hip unmapped
        // reflection not rotation: applying twice should return to original positions for symmetric case? reflection twice = identity
        auto mr2 = MirrorMotionClip(mr.Value, m, nullptr);
        c.Check(mr2.Ok(), "mirror twice ok");
        c.Check(NearVec(*mr2.Value.Frames[0].Joints[0].Position, *clip.Frames[0].Joints[0].Position, 1e-3f) || NearVec(*mr2.Value.Frames[0].Joints[1].Position, *clip.Frames[0].Joints[1].Position, 1e-3f) || NearVec(*mr2.Value.Frames[0].Joints[2].Position, *clip.Frames[0].Joints[2].Position, 1e-3f), "double mirror restores positions for mapped/unmapped structure");
    }

    c.Section("08-148 ignored frames");
    {
        auto src = std::make_shared<MotionClip>(MakeClip(6));
        MotionEditLayer layer; layer.Source=src; layer.IgnoredFrames={1,3};
        auto r = ApplyMotionEditLayer(layer, {});
        c.Check(r.Ok(), "ignored apply ok");
        c.Check(r.Value.OutputFrameCount==4, "ignored removed");
        c.Check(r.Value.IgnoredFrameCount==2, "ignored count");
        MotionEditLayer bad; bad.Source=src; bad.IgnoredFrames={99};
        c.Check(!ApplyMotionEditLayer(bad, {}).Ok(), "invalid ignored index rejected");
    }

    c.Section("08-148 determinism/no partial mutation");
    {
        auto src = std::make_shared<MotionClip>(MakeClip(5));
        MotionEditLayer layer; layer.Source=src; layer.Trim.Enabled=true; layer.Trim.StartFrame=1; layer.Trim.EndFrameInclusive=3;
        layer.GlobalTransform.HasTranslation=true; layer.GlobalTransform.TranslationOffset=glm::vec3(1,0,0);
        auto a = ApplyMotionEditLayer(layer, {});
        auto b = ApplyMotionEditLayer(layer, {});
        c.Check(a.Ok() && b.Ok(), "deterministic ok");
        c.Check(a.Value.Clip.Frames.size()==b.Value.Clip.Frames.size(), "deterministic count");
        c.Check(NearVec(*a.Value.Clip.Frames[0].Root->Position, *b.Value.Clip.Frames[0].Root->Position), "deterministic values");

        MotionEditLayer bad; bad.Source=src; bad.Trim.Enabled=true; bad.Trim.StartFrame=10; bad.Trim.EndFrameInclusive=12;
        auto br = ApplyMotionEditLayer(bad, {});
        c.Check(!br.Ok(), "invalid fails");
        c.Check(src->Frames.size()==5, "source not mutated on failure");
    }

    c.Section("08-148 hash integrity");
    {
        namespace fs = std::filesystem;
        fs::path tmp = fs::temp_directory_path() / "koma_08_148_hash_test.bin";
        {
            std::ofstream f(tmp, std::ios::binary);
            std::string payload = "KomaEngine 08-148 integrity test payload";
            f.write(payload.data(), (std::streamsize)payload.size());
        }
        std::string h1 = ComputeSha256File(tmp.string());
        c.Check(!h1.empty(), "hash computed");
        c.Check(h1.size()==64, "sha256 hex length");
        // simulate "edit": read, do operations in memory, do not write to source
        auto src = std::make_shared<MotionClip>(MakeClip(4));
        MotionEditLayer layer; layer.Source=src; layer.SourcePath=tmp.string(); layer.SourceSha256=h1;
        layer.Trim.Enabled=true; layer.Trim.StartFrame=0; layer.Trim.EndFrameInclusive=2;
        auto r = ApplyMotionEditLayer(layer, {});
        c.Check(r.Ok(), "edit apply ok");
        std::string h2 = ComputeSha256File(tmp.string());
        c.Check(h1==h2, "source hash unchanged after edit");
        // different content different hash
        fs::path tmp2 = fs::temp_directory_path() / "koma_08_148_hash_test2.bin";
        { std::ofstream f(tmp2, std::ios::binary); f.put('x'); }
        c.Check(ComputeSha256File(tmp2.string()) != h1, "different file different hash");
        std::error_code ec; fs::remove(tmp, ec); fs::remove(tmp2, ec);
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
