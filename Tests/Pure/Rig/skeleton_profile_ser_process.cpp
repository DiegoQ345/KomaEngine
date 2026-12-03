#include "Rig/Serialization/SkeletonProfileSerializer.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace KomaEngine::Rig;
namespace fs = std::filesystem;

static SkeletonProfile MakeProfile() {
    SkeletonProfile p("ProcTest"); p.Id="proc"; p.Version={1,0};
    BoneRef hips({"Root","Hips"},"Hips"); BoneRef spine({"Root","Hips","Spine"},"Spine");
    p.BoneRefs={hips,spine};
    p.AddSemanticAssociation(SemanticRoles::Pelvis, Laterality::Center, hips);
    p.CreateBaseBodyGroups(); p.AddBoneToBodyGroup("Torso", hips);
    p.SetBoneType(hips,BoneType::Deform); p.SetBoneType(spine,BoneType::Deform);
    return p;
}

static std::string ReadAll(const fs::path& p){ std::ifstream i(p,std::ios::binary); std::ostringstream s; s<<i.rdbuf(); return s.str(); }

int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "usage\n"; return 2; }
    std::string mode = argv[1];
    fs::path file = argv[2];
    if (mode == "--write") {
        auto r = SkeletonProfileSerializer::SaveToFile(MakeProfile(), file);
        if (!r.Ok) { std::cerr << "write failed\n"; return 1; }
        return 0;
    }
    if (mode == "--read") {
        auto r = SkeletonProfileSerializer::LoadFromFile(file);
        if (!r.Ok) { std::cerr << "read failed\n"; return 1; }
        SkeletonProfile expected = MakeProfile();
        auto s1 = SkeletonProfileSerializer::Serialize(expected);
        auto s2 = SkeletonProfileSerializer::Serialize(r.Value);
        if (!s1.Ok || !s2.Ok || s1.Value != s2.Value) { std::cerr << "mismatch\n"; return 1; }
        // byte-for-byte on re-save
        fs::path f2 = fs::path(file.string() + ".roundtrip.json");
        auto rs = SkeletonProfileSerializer::SaveToFile(r.Value, f2);
        if (!rs.Ok) { std::cerr << "resave failed\n"; return 1; }
        std::string b1 = ReadAll(file), b2 = ReadAll(f2);
        std::error_code ec; fs::remove(f2, ec);
        if (b1 != b2) { std::cerr << "byte mismatch\n"; return 1; }
        std::error_code ec2; fs::remove(file, ec2);
        return 0;
    }
    std::cerr << "bad mode\n"; return 2;
}
