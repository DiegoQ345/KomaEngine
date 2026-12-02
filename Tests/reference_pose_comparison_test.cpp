#include "TestSupport.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/ReferencePoseComparator.hpp"
#include "Assets/Animation.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;

namespace
{
    struct Fnv1a64
    {
        uint64_t Value = 1469598103934665603ull;
        void AppendBytes(const void* data, std::size_t size)
        {
            const auto* bytes = static_cast<const unsigned char*>(data);
            for (std::size_t i = 0; i < size; ++i) { Value ^= static_cast<uint64_t>(bytes[i]); Value *= 1099511628211ull; }
        }
    };
    void HashU64(Fnv1a64& h, uint64_t v) { unsigned char b[8]; for (int i=0;i<8;++i) b[i]=static_cast<unsigned char>((v>>(i*8))&0xFFu); h.AppendBytes(b,8); }
    void HashU32(Fnv1a64& h, uint32_t v) { unsigned char b[4]; for (int i=0;i<4;++i) b[i]=static_cast<unsigned char>((v>>(i*8))&0xFFu); h.AppendBytes(b,4); }
    bool HashFloat(Fnv1a64& h, float v) { if(!std::isfinite(v)) return false; uint32_t bits=0; std::memcpy(&bits,&v,4); HashU32(h,bits); return true; }
    bool HashMat4(Fnv1a64& h, const glm::mat4& m) { for(int c=0;c<4;++c) for(int r=0;r<4;++r) if(!HashFloat(h,m[c][r])) return false; return true; }
    void HashString(Fnv1a64& h, const std::string& s) { HashU64(h, static_cast<uint64_t>(s.size())); if(!s.empty()) h.AppendBytes(s.data(), s.size()); }

    bool HashNodeTable(Fnv1a64& h, const Model& model)
    {
        HashU64(h, static_cast<uint64_t>(model.NodeTable.size()));
        for (const auto& n : model.NodeTable) { if(!n) return false; HashString(h, n->Name); if(!HashMat4(h,n->LocalTransform)) return false; }
        return true;
    }
    bool HashRootNode(Fnv1a64& h, const ModelNode& node)
    {
        HashString(h,node.Name); if(!HashMat4(h,node.LocalTransform)) return false;
        HashU64(h,node.MeshIndices.size()); for(auto idx:node.MeshIndices) HashU64(h,idx);
        HashU64(h,node.Children.size()); for(const auto& c:node.Children) if(!HashRootNode(h,c)) return false; return true;
    }
    bool HashSkeleton(Fnv1a64& h, const Model& model)
    {
        HashU32(h, model.SkeletonData?1u:0u); if(!model.SkeletonData) return true;
        const auto& sk=*model.SkeletonData; HashU64(h,sk.bones.size());
        for(const auto& b:sk.bones){ HashString(h,b.name); HashU64(h,b.modelNodeIndex); HashU32(h,static_cast<uint32_t>(static_cast<int32_t>(b.parentBoneIndex))); if(!HashMat4(h,b.localBindTransform)) return false; }
        std::vector<std::string> keys; keys.reserve(sk.nameToIndex.size()); for(const auto& kv:sk.nameToIndex) keys.push_back(kv.first); std::sort(keys.begin(),keys.end());
        HashU64(h,keys.size()); for(const auto& k:keys){ HashString(h,k); auto it=sk.nameToIndex.find(k); HashU64(h, static_cast<uint64_t>(it==sk.nameToIndex.end()?kInvalidModelNodeIndex:it->second)); }
        return true;
    }
    bool HashBindings(Fnv1a64& h, const Model& model)
    {
        HashU64(h,model.Meshes.size());
        for(const auto& mesh:model.Meshes){ HashU64(h,mesh.BoneBindings.size()); for(const auto& bb:mesh.BoneBindings){ HashU64(h,bb.skeletonBoneIndex); if(!HashMat4(h,bb.inverseBindMatrix)) return false; } }
        return true;
    }
    struct ModelHashes { uint64_t NodeTable=0, Root=0, Skeleton=0, Bindings=0; bool Ok=false; };
    ModelHashes ComputeHashes(const Model& m)
    {
        ModelHashes out; Fnv1a64 a,b,c,d;
        if(!HashNodeTable(a,m)||!HashRootNode(b,m.RootNode)||!HashSkeleton(c,m)||!HashBindings(d,m)) return out;
        out.NodeTable=a.Value; out.Root=b.Value; out.Skeleton=c.Value; out.Bindings=d.Value; out.Ok=true; return out;
    }
    bool Same(const ModelHashes& x, const ModelHashes& y){ return x.Ok&&y.Ok&&x.NodeTable==y.NodeTable&&x.Root==y.Root&&x.Skeleton==y.Skeleton&&x.Bindings==y.Bindings; }

    std::shared_ptr<Model> MakeSimpleModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "Simple";
        ModelNode root; root.Name="Root"; root.LocalTransform=glm::mat4(1.0f);
        ModelNode shoulder; shoulder.Name="Shoulder"; shoulder.LocalTransform=glm::translate(glm::mat4(1.0f), glm::vec3(0,1,0));
        ModelNode arm; arm.Name="Arm"; arm.LocalTransform=glm::translate(glm::mat4(1.0f), glm::vec3(1,0,0));
        ModelNode hand; hand.Name="Hand"; hand.LocalTransform=glm::translate(glm::mat4(1.0f), glm::vec3(1,0,0));
        ModelNode leg; leg.Name="Leg"; leg.LocalTransform=glm::translate(glm::mat4(1.0f), glm::vec3(0,-1,0));
        arm.Children.push_back(hand);
        shoulder.Children.push_back(arm);
        root.Children.push_back(shoulder);
        root.Children.push_back(leg);
        model->RootNode=root;
        BuildNodeTable(*model);
        model->SkeletonData=std::make_shared<Skeleton>();
        auto addBone=[&](const std::string& name, size_t nodeIdx, int parent){
            Bone b; b.name=name; b.modelNodeIndex=nodeIdx; b.parentBoneIndex=parent; b.localBindTransform=model->NodeTable[nodeIdx]->LocalTransform;
            model->SkeletonData->nameToIndex[name]=model->SkeletonData->bones.size(); model->SkeletonData->bones.push_back(b);
        };
        // DFS: Root(0), Shoulder(1), Arm(2), Hand(3), Leg(4)
        addBone("Root",0,-1); addBone("Shoulder",1,0); addBone("Arm",2,1); addBone("Hand",3,2); addBone("Leg",4,0);
        ModelMesh mesh; BoneBinding bb; bb.skeletonBoneIndex=2; bb.inverseBindMatrix=glm::inverse(glm::translate(glm::mat4(1.0f),glm::vec3(2,1,0))); mesh.BoneBindings={bb}; mesh.SkinWeights.resize(1);
        model->Meshes.push_back(mesh);
        return model;
    }

    uint64_t HashPoseTransforms(const ReferencePose& p)
    {
        Fnv1a64 h; HashU64(h, p.GetNodeLocalTransforms().size());
        for(const auto& m : p.GetNodeLocalTransforms()) HashMat4(h,m);
        return h.Value;
    }
}

int main()
{
    TestChecks checks;
    try
    {
        checks.Section("1. Identical poses -> zero angle");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto b = ReferencePose::CaptureBindPose(*model);
            checks.Check(a.has_value() && b.has_value(), "identical: captures ok");
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 5.0f);
            checks.Check(r.Ok, "identical: compare ok");
            checks.Check(r.BoneDifferences.size()==model->SkeletonData->bones.size(), "identical: one result per bone");
            bool allZero=true; bool noneExceed=true;
            for(const auto& d:r.BoneDifferences){ if(d.AngleDegrees>1e-4f) allZero=false; if(d.ExceedsThreshold) noneExceed=false; }
            checks.Check(allZero, "identical: all angles ~0");
            checks.Check(noneExceed, "identical: none exceed threshold");
        }

        checks.Section("2. Single rotation modified");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto b = ReferencePose::CaptureBindPose(*model);
            checks.Check(b->SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(30.0f), glm::vec3(0,0,1))), "single: set rotation");
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 1.0f);
            checks.Check(r.Ok, "single: compare ok");
            for(const auto& d:r.BoneDifferences)
            {
                if(d.BoneIndex==2) { checks.Check(d.AngleDegrees>29.0f && d.AngleDegrees<31.0f, "single: Arm ~30deg"); checks.Check(d.ExceedsThreshold, "single: Arm exceeds"); }
                else { checks.Check(d.AngleDegrees<1e-3f, "single: other bone ~0"); checks.Check(!d.ExceedsThreshold, "single: other not exceed"); }
            }
        }

        checks.Section("3. Above/below threshold");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto b = ReferencePose::CaptureBindPose(*model);
            checks.Check(b->SetBoneRotation(*model, 1, glm::angleAxis(glm::radians(10.0f), glm::vec3(0,1,0))), "thresh: shoulder 10deg");
            checks.Check(b->SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(30.0f), glm::vec3(0,0,1))), "thresh: arm 30deg");
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 20.0f);
            checks.Check(r.Ok, "thresh: compare ok");
            for(const auto& d:r.BoneDifferences)
            {
                if(d.BoneIndex==1){ checks.Check(!d.ExceedsThreshold, "thresh: 10deg below 20"); }
                if(d.BoneIndex==2){ checks.Check(d.ExceedsThreshold, "thresh: 30deg above 20"); }
            }
        }

        checks.Section("4. Angular differences 0/45/90/180");
        {
            auto model = MakeSimpleModel();
            auto base = ReferencePose::CaptureBindPose(*model);
            const std::vector<float> angles = {0.f,45.f,90.f,180.f};
            for(float ang:angles)
            {
                auto b = ReferencePose::CaptureBindPose(*model);
                if(ang>0.f) checks.Check(b->SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(ang), glm::vec3(0,0,1))), "angles: set");
                auto r = ReferencePoseComparator::Compare(*base,*b,*model, 360.0f); // invalid threshold check later; use 180
            }
            for(float ang:angles)
            {
                auto b = ReferencePose::CaptureBindPose(*model);
                if(ang>0.f) b->SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(ang), glm::vec3(0,0,1)));
                auto r = ReferencePoseComparator::Compare(*base,*b,*model, 180.0f);
                checks.Check(r.Ok, "angles: compare ok");
                float got = r.BoneDifferences[2].AngleDegrees;
                checks.Check(std::fabs(got-ang) < 0.05f, "angles: expected " + std::to_string(ang) + " got " + std::to_string(got));
            }
        }

        checks.Section("5. Equivalent quaternions opposite sign");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto b = ReferencePose::CaptureBindPose(*model);
            glm::quat q = glm::angleAxis(glm::radians(45.0f), glm::vec3(0,1,0));
            checks.Check(b->SetBoneRotation(*model, 2, q), "qsign: set q");
            checks.Check(a->SetBoneRotation(*model, 2, glm::quat(-q.w,-q.x,-q.y,-q.z)), "qsign: set -q");
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 1.0f);
            checks.Check(r.Ok, "qsign: compare ok");
            checks.Check(r.BoneDifferences[2].AngleDegrees < 1e-3f, "qsign: opposite sign zero diff");
        }

        checks.Section("6. Position/scale only changes -> no angular diff");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            // build current pose buffer with same rotation but different T/S for Arm node
            std::vector<glm::mat4> buf = a->GetNodeLocalTransforms();
            const size_t armNode = model->SkeletonData->bones[2].modelNodeIndex;
            glm::vec3 t,s; glm::quat rot;
            checks.Check(ReferencePose::DecomposeLocalTransformTRS(buf[armNode],t,rot,s), "trs: decompose");
            buf[armNode] = glm::translate(glm::mat4(1.0f), t + glm::vec3(5,0,0)) * glm::mat4_cast(rot) * glm::scale(glm::mat4(1.0f), s*2.0f);
            auto b = ReferencePose::CaptureFromCurrentPose(*model, buf);
            checks.Check(b.has_value(), "posscale: capture ok");
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 0.5f);
            checks.Check(r.Ok, "posscale: compare ok");
            checks.Check(r.BoneDifferences[2].AngleDegrees < 1e-3f, "posscale: no angular diff");
            checks.Check(!r.BoneDifferences[2].ExceedsThreshold, "posscale: not flagged");
        }

        checks.Section("7. Incompatible poses rejected");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto model2 = MakeSimpleModel();
            model2->RootNode.Children[0].Children[0].Name = "ArmRenamed";
            BuildNodeTable(*model2);
            model2->SkeletonData->bones[2].name = "ArmRenamed";
            model2->SkeletonData->nameToIndex.clear();
            for(size_t i=0;i<model2->SkeletonData->bones.size();++i) model2->SkeletonData->nameToIndex[model2->SkeletonData->bones[i].name]=i;
            auto b = ReferencePose::CaptureBindPose(*model2);
            checks.Check(b.has_value(), "incompat: capture b ok");
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 5.0f);
            checks.Check(!r.Ok, "incompat: rejected");
            checks.Check(r.BoneDifferences.empty(), "incompat: no partial results");
        }

        checks.Section("8. Integrity: poses and model unchanged");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto b = ReferencePose::CaptureBindPose(*model);
            b->SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(20.0f), glm::vec3(0,0,1)));
            auto ha = ComputeHashes(*model);
            uint64_t pa = HashPoseTransforms(*a);
            uint64_t pb = HashPoseTransforms(*b);
            auto r = ReferencePoseComparator::Compare(*a,*b,*model, 5.0f);
            checks.Check(r.Ok, "integrity: compare ok");
            auto ha2 = ComputeHashes(*model);
            checks.Check(Same(ha,ha2), "integrity: model hashes unchanged");
            checks.Check(pa == HashPoseTransforms(*a), "integrity: pose A unchanged");
            checks.Check(pb == HashPoseTransforms(*b), "integrity: pose B unchanged");
        }

        checks.Section("9. Validations / clear failures");
        {
            auto model = MakeSimpleModel();
            auto a = ReferencePose::CaptureBindPose(*model);
            auto b = ReferencePose::CaptureBindPose(*model);
            checks.Check(a.has_value() && b.has_value(), "valid: captures ok");

            auto r1 = ReferencePoseComparator::Compare(*a,*b,*model, -1.0f);
            checks.Check(!r1.Ok && r1.BoneDifferences.empty(), "valid: negative threshold rejected");
            auto r2 = ReferencePoseComparator::Compare(*a,*b,*model, std::numeric_limits<float>::quiet_NaN());
            checks.Check(!r2.Ok && r2.BoneDifferences.empty(), "valid: NaN threshold rejected");
            auto r3 = ReferencePoseComparator::Compare(*a,*b,*model, std::numeric_limits<float>::infinity());
            checks.Check(!r3.Ok && r3.BoneDifferences.empty(), "valid: Inf threshold rejected");
            auto r4 = ReferencePoseComparator::Compare(*a,*b,*model, 181.0f);
            checks.Check(!r4.Ok && r4.BoneDifferences.empty(), "valid: >180 threshold rejected");

            ReferencePose invalid;
            auto r5 = ReferencePoseComparator::Compare(invalid,*b,*model, 5.0f);
            checks.Check(!r5.Ok && r5.BoneDifferences.empty(), "valid: invalid pose A rejected");

            auto other = MakeSimpleModel();
            other->RootNode.Children.push_back(ModelNode{"Extra",glm::mat4(1.0f),{},{}});
            BuildNodeTable(*other);
            checks.Check(!ReferencePoseComparator::Compare(*a,*b,*other,5.0f).Ok, "valid: model incompatible rejected");

            // Invalid bone node index
            auto badModel = MakeSimpleModel();
            auto a2 = ReferencePose::CaptureBindPose(*badModel);
            auto b2 = ReferencePose::CaptureBindPose(*badModel);
            badModel->SkeletonData->bones[2].modelNodeIndex = 9999;
            auto r6 = ReferencePoseComparator::Compare(*a2,*b2,*badModel,5.0f);
            checks.Check(!r6.Ok && r6.BoneDifferences.empty(), "valid: invalid bone modelNodeIndex rejected");

            // Non-decomposable matrix
            auto m2 = MakeSimpleModel();
            std::vector<glm::mat4> buf = m2->NodeTable.size() ? std::vector<glm::mat4>(m2->NodeTable.size(), glm::mat4(1.0f)) : std::vector<glm::mat4>{};
            for(size_t i=0;i<m2->NodeTable.size();++i) buf[i]=m2->NodeTable[i]->LocalTransform;
            buf[m2->SkeletonData->bones[2].modelNodeIndex] = glm::mat4(1.0f);
            buf[m2->SkeletonData->bones[2].modelNodeIndex][0][1] = 0.5f; // shear
            auto shearPose = ReferencePose::CaptureFromCurrentPose(*m2, buf);
            auto basePose = ReferencePose::CaptureBindPose(*m2);
            checks.Check(shearPose.has_value() && basePose.has_value(), "valid: shear pose captured");
            auto r7 = ReferencePoseComparator::Compare(*basePose,*shearPose,*m2,5.0f);
            checks.Check(!r7.Ok && r7.BoneDifferences.empty(), "valid: non-decomposable matrix rejected");
        }

        checks.Section("10. Yanagi T-pose vs A-pose (arms at different height)");
        {
            const std::filesystem::path yanagiPath = "Assets/Models/Yanagi/Yanagi.fbx";
            if (!std::filesystem::exists(yanagiPath))
            {
                std::cout << "Yanagi model not found at " << yanagiPath.generic_string() << "; skipping Yanagi comparison test\n";
            }
            else
            {
                TestGlContext gl;
                ModelImporter importer;
                Model model = importer.Load(yanagiPath.string());
                checks.Check(model.SkeletonData != nullptr, "yanagi: skeleton loaded");

                if (model.SkeletonData)
                {
                    // Capture baseline (bind pose) as T-pose reference.
                    auto tPoseOpt = ReferencePose::CaptureBindPose(model);
                    checks.Check(tPoseOpt.has_value(), "yanagi: T-pose capture ok");
                    auto aPoseOpt = ReferencePose::CaptureBindPose(model);
                    checks.Check(aPoseOpt.has_value(), "yanagi: A-pose capture base ok");

                    if (tPoseOpt.has_value() && aPoseOpt.has_value())
                    {
                        ReferencePose tPose = *tPoseOpt;
                        ReferencePose aPose = *aPoseOpt;

                        // Select arm/shoulder bones to modify by name (no invented expected list: we choose the bones we rotate).
                        const std::vector<std::string> targetNames = {
                            "Bip001 L Clavicle",
                            "Bip001 L UpperArm",
                            "Bip001 R Clavicle",
                            "Bip001 R UpperArm"
                        };
                        std::vector<size_t> modifiedBoneIndices;
                        for (const std::string& name : targetNames)
                        {
                            auto it = model.SkeletonData->nameToIndex.find(name);
                            checks.Check(it != model.SkeletonData->nameToIndex.end(), "yanagi: bone exists " + name);
                            if (it == model.SkeletonData->nameToIndex.end()) continue;
                            const size_t boneIndex = it->second;
                            const size_t nodeIndex = model.SkeletonData->bones[boneIndex].modelNodeIndex;
                            checks.Check(nodeIndex < aPose.GetNodeLocalTransforms().size(), "yanagi: node index valid " + name);

                            glm::vec3 t,s; glm::quat r;
                            checks.Check(ReferencePose::DecomposeLocalTransformTRS(aPose.GetNodeLocalTransforms()[nodeIndex], t, r, s), "yanagi: decompose " + name);
                            // Lower arms: rotate around local X with opposite signs for left/right to move downward in a plausible way.
                            float deg = 0.0f;
                            if (name.find("L UpperArm") != std::string::npos) deg = -35.0f;
                            else if (name.find("R UpperArm") != std::string::npos) deg = -35.0f;
                            else if (name.find("L Clavicle") != std::string::npos) deg = -10.0f;
                            else if (name.find("R Clavicle") != std::string::npos) deg = -10.0f;
                            glm::quat delta = glm::angleAxis(glm::radians(deg), glm::vec3(1,0,0));
                            glm::quat newRot = glm::normalize(delta * r);
                            checks.Check(aPose.SetBoneRotation(model, boneIndex, newRot), "yanagi: set rotation " + name);
                            modifiedBoneIndices.push_back(boneIndex);
                        }

                        const float threshold = 0.5f;
                        auto cmp = ReferencePoseComparator::Compare(tPose, aPose, model, threshold);
                        checks.Check(cmp.Ok, "yanagi: compare ok");
                        if (cmp.Ok)
                        {
                            std::vector<size_t> exceeded;
                            for (const auto& d : cmp.BoneDifferences)
                                if (d.ExceedsThreshold) exceeded.push_back(d.BoneIndex);

                            // All modified bones must exceed threshold
                            for (size_t idx : modifiedBoneIndices)
                            {
                                bool found=false;
                                for (const auto& d : cmp.BoneDifferences)
                                    if (d.BoneIndex==idx) { found=true; checks.Check(d.ExceedsThreshold, "yanagi: modified bone exceeds " + d.BoneName + " angle=" + std::to_string(d.AngleDegrees)); }
                                checks.Check(found, "yanagi: modified bone present in results");
                            }

                            // No other bones should exceed threshold
                            for (const auto& d : cmp.BoneDifferences)
                            {
                                bool isModified = std::find(modifiedBoneIndices.begin(), modifiedBoneIndices.end(), d.BoneIndex) != modifiedBoneIndices.end();
                                if (!isModified)
                                    checks.Check(!d.ExceedsThreshold, "yanagi: non-modified bone should not exceed: " + d.BoneName + " angle=" + std::to_string(d.AngleDegrees));
                            }

                            checks.Check(exceeded.size() == modifiedBoneIndices.size(), "yanagi: only modified bones exceed threshold");

                            std::cout << "Yanagi comparison threshold=" << threshold << " deg\n";
                            for (const auto& d : cmp.BoneDifferences)
                                if (d.ExceedsThreshold)
                                    std::cout << "  CHANGED bone=" << d.BoneIndex << " name=" << d.BoneName << " angle=" << d.AngleDegrees << "\n";

                            // Integrity
                            auto hModel = ComputeHashes(model);
                            uint64_t pt = HashPoseTransforms(tPose);
                            uint64_t pa = HashPoseTransforms(aPose);
                            auto cmp2 = ReferencePoseComparator::Compare(tPose, aPose, model, threshold);
                            checks.Check(cmp2.Ok, "yanagi: compare again ok");
                            checks.Check(Same(hModel, ComputeHashes(model)), "yanagi: model hash unchanged");
                            checks.Check(pt == HashPoseTransforms(tPose), "yanagi: tPose unchanged");
                            checks.Check(pa == HashPoseTransforms(aPose), "yanagi: aPose unchanged");
                        }
                    }
                }
            }
        }
    }
    catch(const std::exception& e) { checks.Check(false, std::string("unexpected: ")+e.what()); }

    std::cout << "reference_pose_comparison_test: " << (checks.Failures==0?"PASS":"FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures==0?0:1;
}