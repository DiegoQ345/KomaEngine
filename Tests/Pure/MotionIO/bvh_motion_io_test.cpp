#include "Pure/TestSupport.hpp"

#include "MotionIO/BvhParser.hpp"
#include "MotionIO/BvhImport.hpp"
#include "MotionIO/BvhMotionSourceAdapter.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace KomaEngine::MotionIO;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static fs::path TempDir(const std::string& name)
{
    fs::path p = fs::temp_directory_path() / "koma_08143" / name;
    std::error_code ec; fs::remove_all(p, ec); fs::create_directories(p, ec);
    return p;
}

static const char* kSyntheticBvh = R"(HIERARCHY
ROOT Hips
{
    OFFSET 0 1 0
    CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation
    JOINT Spine
    {
        OFFSET 0 0.5 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        JOINT Head
        {
            OFFSET 0 0.4 0
            CHANNELS 3 Zrotation Yrotation Xrotation
            End Site
            {
                OFFSET 0 0.2 0
            }
        }
    }
    JOINT LeftLeg
    {
        OFFSET 0.2 0 0
        CHANNELS 3 Xrotation Yrotation Zrotation
        End Site
        {
            OFFSET 0 -0.5 0
        }
    }
}
MOTION
Frames: 3
Frame Time: 0.5
0 1 0 10 20 30  1 2 3  40 50 60  7 8 9
1 2 3 11 21 31  4 5 6  41 51 61  10 11 12
2 3 4 12 22 32  7 8 9  42 52 62  13 14 15
)";

static void TestParser(PureTest::Checks& c)
{
    c.Section("08-143 BVH parser");
    auto r = ParseBvhFromString(kSyntheticBvh, "synthetic.bvh");
    c.Check(r.Ok(), "synthetic bvh parses");
    const auto& b = r.Value;
    c.Check(b.RootIndex == 0, "root index");
    c.Check(b.Nodes.size() == 6, "node count incl end sites");
    c.Check(b.FrameCount == 3, "frame count");
    c.Check(std::abs(b.FrameTime - 0.5) < 1e-9, "frame time");
    c.Check(b.ChannelCount == 15, "channel count"); // 6+3+3+3 = 15
    c.Check(b.Nodes[0].Name == "Hips", "root name");
    c.Check(b.Nodes[0].ParentIndex == -1, "root parent");
    c.Check(b.Nodes[0].Channels.size() == 6, "root channels");
    c.Check(b.Nodes[0].Channels[3] == BvhChannelType::Zrotation, "root channel order preserved");
    c.Check(b.Nodes[0].Channels[4] == BvhChannelType::Xrotation, "root channel order preserved 2");
    c.Check(b.Nodes[0].Channels[5] == BvhChannelType::Yrotation, "root channel order preserved 3");

    // hierarchy
    int hips=-1, spine=-1, head=-1, leftLeg=-1; int endSites=0;
    for (size_t i=0;i<b.Nodes.size();++i) {
        const auto& n=b.Nodes[i];
        if (n.Name=="Hips") hips=(int)i;
        if (n.Name=="Spine") spine=(int)i;
        if (n.Name=="Head") head=(int)i;
        if (n.Name=="LeftLeg") leftLeg=(int)i;
        if (n.IsEndSite) ++endSites;
    }
    c.Check(hips==0, "hips found");
    c.Check(spine>=0 && b.Nodes[spine].ParentIndex==hips, "spine child of hips");
    c.Check(head>=0 && b.Nodes[head].ParentIndex==spine, "head child of spine");
    c.Check(leftLeg>=0 && b.Nodes[leftLeg].ParentIndex==hips, "leftleg child of hips");
    c.Check(endSites==2, "two end sites");

    // offsets
    c.Check(std::abs(b.Nodes[hips].OffsetY - 1.0f) < 1e-6f, "hips offset");
    c.Check(std::abs(b.Nodes[spine].OffsetY - 0.5f) < 1e-6f, "spine offset");

    // frame data
    c.Check(b.FrameData.size() == 45, "frame data size");
    c.Check(std::abs(b.FrameData[0] - 0.0f) < 1e-6f, "frame0 hips x");
    c.Check(std::abs(b.FrameData[1] - 1.0f) < 1e-6f, "frame0 hips y");
}


static bool QuatSameOrientation(const glm::quat& a, const glm::quat& b, float tol)
{
    glm::quat na = glm::normalize(a);
    glm::quat nb = glm::normalize(b);
    float d = std::abs(glm::dot(na, nb));
    return d >= 1.0f - tol;
}

static bool Mat3Orthonormal(const glm::mat3& m, float tol)
{
    glm::mat3 mtm = glm::transpose(m) * m;
    glm::mat3 id(1.0f);
    float err = 0.0f;
    for (int r=0;r<3;++r) for (int c2=0;c2<3;++c2) err = std::max(err, std::abs(mtm[r][c2] - id[r][c2]));
    return err <= tol;
}

static void TestEuler(PureTest::Checks& c)
{
    c.Section("08-143 BVH Euler/rotation");

    // XYZ and ZXY channel order composition
    std::vector<BvhChannelType> xyz = {BvhChannelType::Xrotation, BvhChannelType::Yrotation, BvhChannelType::Zrotation};
    std::vector<BvhChannelType> zxy = {BvhChannelType::Zrotation, BvhChannelType::Xrotation, BvhChannelType::Yrotation};

    // Non-trivial angles in degrees
    float xyzAngles[3] = {30.0f, -20.0f, 45.0f};
    // Equivalent ZXY angles (precomputed): Z=42.18077922559461, X=8.28572627324281, Y=-34.67604981358655
    float zxyAngles[3] = {42.18077922559461f, 8.28572627324281f, -34.67604981358655f};

    glm::mat3 mXyz = BvhEulerToMat3(xyz, xyzAngles, 3);
    glm::mat3 mZxy = BvhEulerToMat3(zxy, zxyAngles, 3);
    glm::quat qXyz = BvhEulerToQuat(xyz, xyzAngles, 3);
    glm::quat qZxy = BvhEulerToQuat(zxy, zxyAngles, 3);

    c.Check(Mat3Orthonormal(mXyz, 1e-5f), "XYZ matrix orthonormal");
    c.Check(Mat3Orthonormal(mZxy, 1e-5f), "ZXY matrix orthonormal");
    float detXyz = glm::determinant(mXyz);
    float detZxy = glm::determinant(mZxy);
    c.Check(std::abs(detXyz - 1.0f) < 1e-5f, "XYZ determinant +1");
    c.Check(std::abs(detZxy - 1.0f) < 1e-5f, "ZXY determinant +1");
    c.Check(QuatSameOrientation(qXyz, qZxy, 1e-4f), "XYZ/ZXY equivalent pose (q or -q)");

    // Matrix equivalence
    float maxDiff = 0.0f;
    for (int r=0;r<3;++r) for (int col=0;col<3;++col) maxDiff = std::max(maxDiff, std::abs(mXyz[col][r] - mZxy[col][r]));
    c.Check(maxDiff < 1e-4f, "XYZ/ZXY matrix equivalence within tolerance");

    // Deg/rad conversion
    c.Check(std::abs(BvhDegreesToRadians(180.0) - 3.14159265358979323846) < 1e-12, "deg to rad 180");
    c.Check(std::abs(BvhDegreesToRadians(0.0)) < 1e-12, "deg to rad 0");

    // Combined rotations on 3 axes, non-trivial
    float angles2[3] = {-45.0f, 33.0f, 77.0f};
    glm::mat3 m2 = BvhEulerToMat3(xyz, angles2, 3);
    c.Check(Mat3Orthonormal(m2, 1e-5f), "combined 3-axis orthonormal");
    c.Check(std::abs(glm::determinant(m2) - 1.0f) < 1e-5f, "combined 3-axis det +1");

    // Order matters (different order, same angle values -> generally different)
    glm::quat qXyzSame = BvhEulerToQuat(xyz, xyzAngles, 3);
    glm::quat qZxySameVals = BvhEulerToQuat(zxy, xyzAngles, 3);
    c.Check(!QuatSameOrientation(qXyzSame, qZxySameVals, 1e-3f), "different order with same values is generally different");
}

static void TestImport(PureTest::Checks& c)
{
    c.Section("08-143 BVH import/conversion");
    auto parsed = ParseBvhFromString(kSyntheticBvh, "synthetic.bvh");
    c.Check(parsed.Ok(), "parse for import");

    BvhImportOptions opt;
    opt.ImportRootMotion = true;
    // Explicit mapping only; no auto mapping. Map Spine->Spine, Head->Head, LeftLeg->Hip(Left) just for test? better use real semantic roles.
    opt.JointNameToId["Spine"] = SemanticRoleKey(SemanticRoles::Spine, Laterality::Center, 0);
    opt.JointNameToId["Head"] = SemanticRoleKey(SemanticRoles::Head, Laterality::Center, std::nullopt);

    auto imp = ImportBvhClip(parsed.Value, opt);
    c.Check(imp.Ok(), "import ok");
    const auto& clip = imp.Value.Clip;
    c.Check(clip.Frames.size() == 3, "3 frames");
    c.Check(clip.Capabilities.HasTimestamps, "cap timestamps");
    c.Check(std::abs(clip.Frames[0].TimestampSeconds - 0.0) < 1e-9, "ts0");
    c.Check(std::abs(clip.Frames[1].TimestampSeconds - 0.5) < 1e-9, "ts1");
    c.Check(std::abs(clip.Frames[2].TimestampSeconds - 1.0) < 1e-9, "ts2");
    double duration = clip.Frames.back().TimestampSeconds - clip.Frames.front().TimestampSeconds;
    c.Check(std::abs(duration - (2 * 0.5)) < 1e-9, "duration matches frames*frameTime");

    // Root motion
    c.Check(clip.Capabilities.HasRootPosition, "cap root pos");
    c.Check(clip.Capabilities.HasRootRotation, "cap root rot");
    c.Check(clip.Frames[0].Root.has_value(), "root present");
    c.Check(clip.Frames[0].Root->Position.has_value(), "root position present");
    c.Check(clip.Frames[0].Root->Rotation.has_value(), "root rotation present");
    c.Check(std::abs(clip.Frames[0].Root->Position->x - 0.0f) < 1e-5f, "root x f0");
    c.Check(std::abs(clip.Frames[0].Root->Position->y - 1.0f) < 1e-5f, "root y f0");
    c.Check(std::abs(clip.Frames[1].Root->Position->x - 1.0f) < 1e-5f, "root x f1");

    // Mapped joints
    c.Check(clip.Capabilities.HasJointRotations, "cap joint rot");
    bool foundSpine=false, foundHead=false;
    for (const auto& j : clip.Frames[0].Joints) {
        if (j.Joint.Role == SemanticRoles::Spine) { foundSpine=true; c.Check(j.Rotation.has_value(), "spine has rotation"); }
        if (j.Joint.Role == SemanticRoles::Head) { foundHead=true; c.Check(j.Rotation.has_value(), "head has rotation"); }
    }
    c.Check(foundSpine, "spine mapped");
    c.Check(foundHead, "head mapped");

    // Unmapped nodes reported
    bool leftLegUnmapped = false;
    for (const auto& n : imp.Value.UnmappedNodes) if (n == "LeftLeg") leftLegUnmapped = true;
    c.Check(leftLegUnmapped, "LeftLeg reported unmapped");
    c.Check(!imp.Value.Warnings.empty(), "warnings present");

    // No root rotation/pos invented when not present? our synthetic has both.
    c.Check(ValidateMotionClip(clip).Ok(), "converted clip valid");

    // Adapter
    auto dir = TempDir("adapter");
    fs::path pth = dir / "test.bvh";
    { std::ofstream f(pth, std::ios::binary); f << kSyntheticBvh; }
    BvhMotionSourceAdapter adapter(opt);
    MotionSourceInput in{pth.string(), "bvh"};
    auto ar = adapter.Read(in);
    c.Check(ar.Ok(), "adapter read ok");
    c.Check(ar.Value.Clip.Frames.size() == 3, "adapter frames");

    auto dr = adapter.ReadDetailed(in);
    c.Check(dr.Ok(), "adapter detailed ok");
    c.Check(dr.Value.Source.Nodes.size() == 6, "detailed preserves bvh nodes");
}

static void TestNegative(PureTest::Checks& c)
{
    c.Section("08-143 BVH negative cases");
    auto bad = ParseBvhFromString("", "empty");
    c.Check(!bad.Ok(), "empty file rejected");

    c.Check(!ParseBvhFile("nonexistent_08143.bvh").Ok(), "nonexistent rejected");

    // incomplete hierarchy
    c.Check(!ParseBvhFromString("HIERARCHY\nROOT Hips\n{\nOFFSET 0 0 0\n", "inc").Ok(), "incomplete hierarchy rejected");

    // unknown channel
    const char* badCh = "HIERARCHY\nROOT H\n{\nOFFSET 0 0 0\nCHANNELS 1 Wrotation\n}\nMOTION\nFrames: 1\nFrame Time: 1\n0\n";
    c.Check(!ParseBvhFromString(badCh, "badch").Ok(), "unknown channel rejected");

    // wrong value count / truncated
    const char* trunc = "HIERARCHY\nROOT H\n{\nOFFSET 0 0 0\nCHANNELS 3 Xposition Yposition Zposition\n}\nMOTION\nFrames: 2\nFrame Time: 1\n0 0 0\n1 2\n";
    c.Check(!ParseBvhFromString(trunc, "trunc").Ok(), "truncated frame rejected");

    // invalid frame time
    const char* badFt = "HIERARCHY\nROOT H\n{\nOFFSET 0 0 0\nCHANNELS 3 Xposition Yposition Zposition\n}\nMOTION\nFrames: 1\nFrame Time: 0\n0 0 0\n";
    c.Check(!ParseBvhFromString(badFt, "badft").Ok(), "invalid frame time rejected");

    // non-finite
    const char* nanv = "HIERARCHY\nROOT H\n{\nOFFSET 0 0 0\nCHANNELS 3 Xposition Yposition Zposition\n}\nMOTION\nFrames: 1\nFrame Time: 1\nNaN 0 0\n";
    c.Check(!ParseBvhFromString(nanv, "nan").Ok(), "non-finite rejected");

    // frame count incompatible (more declared than data)
    const char* badFc = "HIERARCHY\nROOT H\n{\nOFFSET 0 0 0\nCHANNELS 3 Xposition Yposition Zposition\n}\nMOTION\nFrames: 2\nFrame Time: 1\n0 0 0\n";
    c.Check(!ParseBvhFromString(badFc, "badfc").Ok(), "incompatible frame count rejected");
}

int main()
{
    PureTest::Checks c;
    TestParser(c);
    TestEuler(c);
    TestImport(c);
    TestNegative(c);
    std::cout << "\n=== 08-143 BVH summary ===\n";
    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\nTotal:  " << c.Total() << "\n";
    return c.Failed == 0 ? 0 : 1;
}
