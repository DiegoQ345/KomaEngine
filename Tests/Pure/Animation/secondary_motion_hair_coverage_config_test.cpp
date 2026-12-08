#include "Pure/TestSupport.hpp"

#include "Rig/SecondaryMotionGroup.hpp"
#include "Rig/BoneRef.hpp"

#include <string>
#include <vector>
#include <set>
#include <algorithm>

using namespace KomaEngine::Rig;

static BoneRef Ref(std::initializer_list<const char*> segs) {
    std::vector<std::string> v; for (auto* s : segs) v.emplace_back(s); return BoneRef(v);
}

static SecondaryMotionChain Chain(const std::string& id, std::initializer_list<std::initializer_list<const char*>> bones) {
    SecondaryMotionChain c; c.Id = id;
    for (auto& b : bones) c.Bones.push_back(Ref(b));
    return c;
}

static SecondaryMotionGroup Group(const std::string& id, std::vector<SecondaryMotionChain> chains) {
    SecondaryMotionGroup g; g.Id=id; g.Type=SecondaryMotionGroupType::Hair; g.Enabled=true;
    g.Stiffness=0.25f; g.Damping=0.18f; g.GravityY=-9.8f; g.Limits.MaxAngleDegrees=35.0f; g.Chains=std::move(chains); return g;
}

static std::vector<SecondaryMotionGroup> BuildYanagiHairCoverageGroups() {
    // 08-173G partition (evidence: 08-173F). No bone overlaps.
    const auto P = std::string("RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis/Bip001 Spine/Bip001 Spine1/Bip001 Spine2/Bip001 Neck/Bip001 Head");
    auto H = [&](const std::string& n){ return std::vector<std::string>{ "RootNode","Avatar_Female_Size03_Yanagi","Bip001","Bip001 Pelvis","Bip001 Spine","Bip001 Spine1","Bip001 Spine2","Bip001 Neck","Bip001 Head", n }; };
    auto H2 = [&](const std::string& a, const std::string& b){ auto v=H(a); v.push_back(b); return v; };
    auto H3 = [&](const std::string& a, const std::string& b, const std::string& c){ auto v=H2(a,b); v.push_back(c); return v; };
    auto H4 = [&](const std::string& a, const std::string& b, const std::string& c, const std::string& d){ auto v=H3(a,b,c); v.push_back(d); return v; };
    auto H5 = [&](const std::string& a, const std::string& b, const std::string& c, const std::string& d, const std::string& e){ auto v=H4(a,b,c,d); v.push_back(e); return v; };
    auto H6 = [&](const std::string& a, const std::string& b, const std::string& c, const std::string& d, const std::string& e, const std::string& f){ auto v=H5(a,b,c,d,e); v.push_back(f); return v; };

    std::vector<SecondaryMotionGroup> groups;
    {
        SecondaryMotionGroup g = Group("yanagi.hair.B_main", {});
        SecondaryMotionChain c; c.Id="hair.B.main";
        c.Bones = { BoneRef(H("Ctr_HairB_01")), BoneRef(H2("Ctr_HairB_01","Ctr_HairB_02")), BoneRef(H3("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03")), BoneRef(H4("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04")),
                    BoneRef(H5("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01")),
                    BoneRef(H6("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01","Ctr_HairB_String_02")),
                    BoneRef([&]{ auto v=H6("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01","Ctr_HairB_String_02"); v.push_back("Ctr_HairB_String_03"); return v; }()),
                    BoneRef([&]{ auto v=H6("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01","Ctr_HairB_String_02"); v.push_back("Ctr_HairB_String_03"); v.push_back("Ctr_HairB_String_04"); return v; }()),
                    BoneRef([&]{ auto v=H6("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01","Ctr_HairB_String_02"); v.push_back("Ctr_HairB_String_03"); v.push_back("Ctr_HairB_String_04"); v.push_back("Ctr_HairB_String_05"); return v; }()),
                    BoneRef([&]{ auto v=H6("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01","Ctr_HairB_String_02"); v.push_back("Ctr_HairB_String_03"); v.push_back("Ctr_HairB_String_04"); v.push_back("Ctr_HairB_String_05"); v.push_back("Ctr_HairB_String_06"); return v; }()) };
        g.Chains.push_back(c); groups.push_back(g);
    }
    {
        SecondaryMotionGroup g = Group("yanagi.hair.B_strings", {});
        SecondaryMotionChain a; a.Id="hair.B.stringA"; a.Bones={ BoneRef([&]{ auto v=H5("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01"); v.push_back("Ctr_HairB_StringA_01"); return v; }()), BoneRef([&]{ auto v=H5("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01"); v.push_back("Ctr_HairB_StringA_01"); v.push_back("Ctr_HairB_StringA_02"); return v; }()) };
        SecondaryMotionChain b; b.Id="hair.B.stringB"; b.Bones={ BoneRef([&]{ auto v=H5("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01"); v.push_back("Ctr_HairB_StringB_01"); return v; }()), BoneRef([&]{ auto v=H5("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01"); v.push_back("Ctr_HairB_StringB_01"); v.push_back("Ctr_HairB_StringB_02"); return v; }()) };
        g.Chains={a,b}; groups.push_back(g);
    }
    {
        SecondaryMotionGroup g = Group("yanagi.hair.bands", {});
        SecondaryMotionChain a; a.Id="hair.bandA"; a.Bones={ BoneRef([&]{ auto v=H3("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03"); v.push_back("Ctr_HairbandA_01"); return v; }()), BoneRef([&]{ auto v=H3("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03"); v.push_back("Ctr_HairbandA_01"); v.push_back("Ctr_HairbandA_02"); return v; }()) };
        SecondaryMotionChain b; b.Id="hair.bandB"; b.Bones={ BoneRef([&]{ auto v=H3("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03"); v.push_back("Ctr_HairbandB_01"); return v; }()), BoneRef([&]{ auto v=H3("Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03"); v.push_back("Ctr_HairbandB_01"); v.push_back("Ctr_HairbandB_02"); return v; }()) };
        g.Chains={a,b}; groups.push_back(g);
    }
    auto simple = [&](const std::string& gid, const std::string& cid, const std::vector<std::string>& names){
        SecondaryMotionGroup g = Group(gid, {});
        SecondaryMotionChain c; c.Id=cid;
        for (auto& n : names) c.Bones.push_back(BoneRef(H(n)));
        g.Chains.push_back(c); groups.push_back(g);
    };
    simple("yanagi.hair.C","hair.C",{"Ctr_HairC_01","Ctr_HairC_02","Ctr_HairC_03"});
    simple("yanagi.hair.D","hair.D",{"Ctr_HairD_01","Ctr_HairD_02","Ctr_HairD_03"});
    simple("yanagi.hair.E","hair.E",{"Ctr_HairE_01","Ctr_HairE_02","Ctr_HairE_03"});
    {
        SecondaryMotionGroup g = Group("yanagi.hair.F_full", {});
        SecondaryMotionChain c; c.Id="hair.F.full"; c.Bones={ BoneRef(H("Ctr_HairF_01")), BoneRef(H2("Ctr_HairF_01","Ctr_HairF_02")), BoneRef(H3("Ctr_HairF_01","Ctr_HairF_02","Ctr_HairF_03")), BoneRef(H4("Ctr_HairF_01","Ctr_HairF_02","Ctr_HairF_03","Ctr_HairF_04")), BoneRef(H5("Ctr_HairF_01","Ctr_HairF_02","Ctr_HairF_03","Ctr_HairF_04","Ctr_HairF_05")) };
        g.Chains.push_back(c); groups.push_back(g);
    }
    {
        SecondaryMotionGroup g = Group("yanagi.hair.G", {});
        SecondaryMotionChain c; c.Id="hair.G"; c.Bones={ BoneRef(H3("Ctr_HairF_01","Ctr_HairF_02","Ctr_HairG_01")), BoneRef(H4("Ctr_HairF_01","Ctr_HairF_02","Ctr_HairG_01","Ctr_HairG_02")), BoneRef(H5("Ctr_HairF_01","Ctr_HairF_02","Ctr_HairG_01","Ctr_HairG_02","Ctr_HairG_03")) };
        g.Chains.push_back(c); groups.push_back(g);
    }
    simple("yanagi.hair.A","hair.A",{"Ctr_HairA"});
    return groups;
}

static void TestNoBoneOverlaps(PureTest::Checks& c) {
    auto groups = BuildYanagiHairCoverageGroups();
    std::set<std::string> seen;
    bool overlap=false;
    for (auto& g : groups) {
        for (auto& ch : g.Chains) {
            for (auto& b : ch.Bones) {
                // key by last segment (unique bone name in this rig)
                std::string key = b.PathSegments.empty() ? "" : b.PathSegments.back();
                if (!seen.insert(key).second) { overlap=true; c.Check(false, "no overlap: " + key); }
            }
        }
    }
    c.Check(!overlap, "no bone overlaps across groups/chains");
    c.Check(groups.size() == 9, "9 groups total");
    // count bones
    std::size_t bones=0; for(auto& g:groups) for(auto& ch:g.Chains) bones+=ch.Bones.size();
    c.Check(bones == 36, "36 hair bones covered (all Hair* bones except shadow mesh node)");
}

static void TestAllGroupsValid(PureTest::Checks& c) {
    auto groups = BuildYanagiHairCoverageGroups();
    for (auto& g : groups) {
        c.Check(!g.Id.empty(), "id not empty");
        c.Check(g.Enabled, "enabled: " + g.Id);
        c.Check(!g.Chains.empty(), "has chains: " + g.Id);
        for (auto& ch : g.Chains) {
            c.Check(!ch.Id.empty(), "chain id not empty: " + g.Id);
            c.Check(!ch.Bones.empty(), "chain has bones: " + ch.Id);
            for (auto& b : ch.Bones) c.Check(b.IsValid(), "bone valid: " + ch.Id);
        }
    }
}

int main() {
    PureTest::Checks c;
    c.Section("08-173G hair coverage config");
    TestNoBoneOverlaps(c);
    TestAllGroupsValid(c);
    return c.Failed == 0 ? 0 : 1;
}
