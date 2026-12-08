#include "Assets/Import/ModelImporter.hpp"
#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Animation/SemanticPoseApplier.hpp"
#include "Core/AssetPaths.hpp"
#include "Core/Logger.hpp"
#include "Renderer/OpenGL/Material.hpp"
#include "Renderer/OpenGL/ModelRenderer.hpp"
#include "Renderer/OpenGL/Renderer.hpp"
#include "Renderer/OpenGL/Shader.hpp"
#include "Renderer/OpenGL/SkinningMatrices.hpp"
#include "Renderer/OpenGL/Texture2D.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt) { return SemanticRoleKey(SemanticRole(role), lat, idx); }
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }

static bool SaveBMP(const std::string& path, int w, int h, const std::vector<std::uint8_t>& rgb)
{
    std::ofstream f(path, std::ios::binary); if (!f) return false;
    const std::uint32_t rowSize = ((3u * (std::uint32_t)w + 3u) / 4u) * 4u;
    const std::uint32_t pixelData = rowSize * (std::uint32_t)h;
    const std::uint32_t fileSize = 54u + pixelData;
    auto u16=[&](std::uint16_t v){ f.put((char)(v&0xFF)); f.put((char)((v>>8)&0xFF)); };
    auto u32=[&](std::uint32_t v){ f.put((char)(v&0xFF)); f.put((char)((v>>8)&0xFF)); f.put((char)((v>>16)&0xFF)); f.put((char)((v>>24)&0xFF)); };
    f.put('B'); f.put('M'); u32(fileSize); u16(0); u16(0); u32(54);
    u32(40); u32((std::uint32_t)w); u32((std::uint32_t)h); u16(1); u16(24); u32(0); u32(pixelData); u32(2835); u32(2835); u32(0); u32(0);
    std::vector<std::uint8_t> pad(rowSize - 3u*(std::uint32_t)w, 0);
    for (int y=0; y<h; ++y) { const std::uint8_t* row = rgb.data() + (std::size_t)y * (std::size_t)w * 3;
        for (int x=0; x<w; ++x) { f.put((char)row[x*3+2]); f.put((char)row[x*3+1]); f.put((char)row[x*3+0]); }
        if (!pad.empty()) f.write((const char*)pad.data(), (std::streamsize)pad.size()); }
    return true;
}

struct PoseCase { std::string name; std::string fileName; SemanticPose pose; std::vector<std::string> rolesUsed; std::vector<std::string> rotationsDesc; };
static void AddRot(PoseCase& pc, const char* role, Laterality lat, float deg, glm::vec3 axis, const std::string& desc) {
    pc.pose.SetRotation(RK(role,lat), QDeg(deg, axis));
    pc.rolesUsed.push_back(std::string(role) + (lat==Laterality::Left?"_L":lat==Laterality::Right?"_R":"_C"));
    pc.rotationsDesc.push_back(desc);
}

static void SetCommonUniforms(const std::shared_ptr<Shader>& sh, const glm::mat4& vp, const glm::mat4& view, const glm::vec3& camPos) {
    if (!sh) return;
    sh->Bind();
    sh->SetMat4("u_ViewProjection", vp);
    sh->SetMat4("u_View", view);
    sh->SetMat4("u_LightSpaceMatrix", glm::mat4(1.0f));
    sh->SetVec3("u_CameraPos", camPos);
    sh->SetVec3("u_LightDir", glm::normalize(glm::vec3(-0.3f,-1.0f,-0.4f)));
    sh->SetVec3("u_LightColor", glm::vec3(1.0f,0.97f,0.94f));
    sh->SetFloat("u_AmbientStrength", 0.35f);
    sh->SetFloat("u_ShadowStrength", 0.0f);
    sh->SetInt("u_UseShadows", 0);
}

int main()
{
    std::cout.setf(std::ios::unitbuf); std::cerr.setf(std::ios::unitbuf);
    const std::string outDir = "Docs/Diagnostics/08-169";
    std::filesystem::create_directories(outDir);

    try {
        if (glfwInit() == GLFW_FALSE) throw std::runtime_error("glfwInit failed");
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
        const int W=1280, H=720;
        GLFWwindow* window = glfwCreateWindow(W,H,"KomaEngine 08-169 Yanagi Visual Deformation",nullptr,nullptr);
        if (!window) { glfwTerminate(); throw std::runtime_error("window creation failed"); }
        glfwMakeContextCurrent(window);
        if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0) throw std::runtime_error("GLAD init failed");
        glEnable(GL_DEPTH_TEST);

        Renderer renderer;
        renderer.SetClearColor(0.14f,0.14f,0.16f,1.0f);

        ModelImporter importer;
        auto model = std::make_shared<Model>(importer.Load(AssetPath("Models/Yanagi/Yanagi.fbx").string().c_str()));
        std::cout << "Model: " << model->Name << " meshes=" << model->Meshes.size() << " bones=" << (model->SkeletonData?model->SkeletonData->bones.size():0) << "\n";

        auto shader = std::make_shared<Shader>(AssetPath("Shaders/basic.vert").string().c_str(), AssetPath("Shaders/basic.frag").string().c_str());
        std::vector<std::shared_ptr<Material>> materials;
        materials.reserve(model->Materials.size());
        for (const ImportedMaterial& info : model->Materials) {
            std::shared_ptr<Texture2D> tex = nullptr;
            if (!info.TexturePath.empty()) { try { tex = std::make_shared<Texture2D>(info.TexturePath.string()); } catch(...) { tex = nullptr; } }
            auto mat = std::make_shared<Material>(shader, tex);
            mat->SetBaseColor(info.DiffuseColor);
            materials.push_back(mat);
        }
        if (materials.empty()) materials.push_back(std::make_shared<Material>(shader, nullptr));
        while (materials.size() < model->Materials.size()) materials.push_back(materials.back());
        ModelRenderer modelRenderer(model, materials);

        auto refPoseOpt = ReferencePose::CaptureBindPose(*model);
        if (!refPoseOpt || !refPoseOpt->IsValid()) throw std::runtime_error("ReferencePose capture failed");
        const ReferencePose& refPose = *refPoseOpt;

        // --- Profile (diagnostic mapping only; no bone indices in poses) ---
        SkeletonProfile profile("YanagiDiagProfile");
        auto Add = [&](const char* role, Laterality lat, const std::string& path) {
            profile.AddBoneRef(BoneRef::FromPathString(path));
            profile.AddSemanticAssociation(SemanticRole(role), lat, std::nullopt, BoneRef::FromPathString(path));
        };
        const std::string P = "RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis";
        const std::string S = P + "/Bip001 Spine";
        const std::string S1 = S + "/Bip001 Spine1";
        const std::string S2 = S1 + "/Bip001 Spine2";
        Add("Hip", Laterality::Left,  P + "/Bip001 L Thigh");
        Add("Knee",Laterality::Left,  P + "/Bip001 L Thigh/Bip001 L Calf");
        Add("Ankle",Laterality::Left, P + "/Bip001 L Thigh/Bip001 L Calf/Bip001 L Foot");
        Add("Hip", Laterality::Right, P + "/Bip001 R Thigh");
        Add("Knee",Laterality::Right, P + "/Bip001 R Thigh/Bip001 R Calf");
        Add("Ankle",Laterality::Right,P + "/Bip001 R Thigh/Bip001 R Calf/Bip001 R Foot");
        Add("Shoulder",Laterality::Left,  S2 + "/Bip001 L Clavicle/Bip001 L UpperArm");
        Add("Elbow",   Laterality::Left,  S2 + "/Bip001 L Clavicle/Bip001 L UpperArm/Bip001 L Forearm");
        Add("Wrist",   Laterality::Left,  S2 + "/Bip001 L Clavicle/Bip001 L UpperArm/Bip001 L Forearm/Bip001 L Hand");
        Add("Shoulder",Laterality::Right, S2 + "/Bip001 R Clavicle/Bip001 R UpperArm");
        Add("Elbow",   Laterality::Right, S2 + "/Bip001 R Clavicle/Bip001 R UpperArm/Bip001 R Forearm");
        Add("Wrist",   Laterality::Right, S2 + "/Bip001 R Clavicle/Bip001 R UpperArm/Bip001 R Forearm/Bip001 R Hand");
        Add("Spine", Laterality::Center, S1);
        Add("Head",  Laterality::Center, S2 + "/Bip001 Neck/Bip001 Head");
        Add("RootPelvis", Laterality::Center, P);

        std::cout << "Mapped roles: " << profile.SemanticAssociations.size() << "\n";
        for (auto& a : profile.SemanticAssociations) {
            std::cout << "  role: " << a.Bone.ToPathString() << "\n";
        }

        // 6 poses (semantic roles only)
        std::vector<PoseCase> poses;
        { PoseCase p; p.name="01_BindPose"; p.fileName="01_BindPose.bmp"; poses.push_back(p); }
        { PoseCase p; p.name="02_ArmsRaised"; p.fileName="02_ArmsRaised.bmp";
          AddRot(p,"Shoulder",Laterality::Left,-75.0f,glm::vec3(0,0,1),"Left Shoulder -75deg Z");
          AddRot(p,"Shoulder",Laterality::Right,75.0f,glm::vec3(0,0,1),"Right Shoulder +75deg Z");
          poses.push_back(p); }
        { PoseCase p; p.name="03_LeftElbowFlexion"; p.fileName="03_LeftElbowFlexion.bmp";
          AddRot(p,"Shoulder",Laterality::Left,-35.0f,glm::vec3(0,0,1),"Left Shoulder -35deg Z");
          AddRot(p,"Elbow",Laterality::Left,-70.0f,glm::vec3(0,1,0),"Left Elbow -70deg Y");
          poses.push_back(p); }
        { PoseCase p; p.name="04_RightElbowFlexion"; p.fileName="04_RightElbowFlexion.bmp";
          AddRot(p,"Shoulder",Laterality::Right,35.0f,glm::vec3(0,0,1),"Right Shoulder +35deg Z");
          AddRot(p,"Elbow",Laterality::Right,70.0f,glm::vec3(0,1,0),"Right Elbow +70deg Y");
          poses.push_back(p); }
        { PoseCase p; p.name="05_KneeFlexion"; p.fileName="05_KneeFlexion.bmp";
          AddRot(p,"Hip",Laterality::Left,-30.0f,glm::vec3(1,0,0),"Left Hip -30deg X");
          AddRot(p,"Knee",Laterality::Left,60.0f,glm::vec3(1,0,0),"Left Knee +60deg X");
          poses.push_back(p); }
        { PoseCase p; p.name="06_TorsoBendTwist"; p.fileName="06_TorsoBendTwist.bmp";
          glm::quat combined = glm::normalize(QDeg(25.0f,glm::vec3(0,1,0)) * QDeg(20.0f,glm::vec3(1,0,0)));
          p.pose.SetRotation(RK("Spine",Laterality::Center), combined);
          p.rolesUsed.push_back("Spine_C"); p.rotationsDesc.push_back("Spine combined bend+20deg X twist+25deg Y");
          AddRot(p,"RootPelvis",Laterality::Center,-8.0f,glm::vec3(1,0,0),"RootPelvis -8deg X counter");
          poses.push_back(p); }

        // Camera (framed for Yanagi)
        glm::vec3 camTarget(0.0f, 90.0f, 0.0f);
        glm::vec3 camPos = camTarget + glm::vec3(0.0f, 25.0f, 220.0f);
        glm::mat4 proj = glm::perspective(glm::radians(35.0f), (float)W/(float)H, 0.1f, 5000.0f);
        glm::mat4 view = glm::lookAt(camPos, camTarget, glm::vec3(0,1,0));
        glm::mat4 vp = proj * view;

        auto renderPose = [&](const PoseCase& pc) {
            std::cout << "\n=== " << pc.name << " ===\n";
            for (auto& r : pc.rotationsDesc) std::cout << "  rotation: " << r << "\n";
            for (auto& r : pc.rolesUsed) std::cout << "  roleUsed: " << r << "\n";

            SemanticPoseApplyResult applyRes = ApplySemanticPoseToRig(profile, refPose, *model, pc.pose);
            std::cout << "  appliedRoles=" << applyRes.AppliedRotationCount
                      << " twistDistributed=" << applyRes.TwistDistributedNodeCount
                      << " correctives=" << applyRes.CorrectiveBonesAppliedCount
                      << " diagnostics=" << applyRes.Diagnostics.size() << " ok=" << (applyRes.Ok?"true":"false") << "\n";
            for (auto& dg : applyRes.Diagnostics) std::cout << "    diag: " << dg.Message << "\n";

            std::size_t diffNodes=0; float maxDiff=0;
            for (size_t i=0;i<applyRes.Pose.LocalTransforms.size() && i<applyRes.Pose.ReferenceLocalTransforms.size();++i) {
                float md=0; for(int cc=0;cc<4;++cc) for(int rr=0;rr<4;++rr) md=std::max(md,std::abs(applyRes.Pose.LocalTransforms[i][cc][rr]-applyRes.Pose.ReferenceLocalTransforms[i][cc][rr]));
                if(md>1e-6f) diffNodes++; maxDiff=std::max(maxDiff,md);
            }
            std::cout << "  vsReference: diffNodes=" << diffNodes << " maxAbsDiff=" << maxDiff << "\n";

            SkinningBuildResult skin = BuildSkinningData(*model, applyRes.Pose.LocalTransforms);
            std::cout << "  palette: matrices=" << skin.totalMatricesGenerated << " meshesWithPalette=" << skin.meshesWithPalette
                      << " nanInf=" << skin.nanInfMatrices << " invalidBones=" << skin.invalidBoneNodeIndices.size() << "\n";
            if (!modelRenderer.UpdateSkinningData(skin)) std::cout << "  WARN: UpdateSkinningData failed\n";

            // render
            glfwPollEvents();
            glViewport(0,0,W,H);
            renderer.Clear();
            // set uniforms on materials + skinned shader
            for (auto& mat : materials) SetCommonUniforms(mat->GetShader(), vp, view, camPos);
            SetCommonUniforms(std::shared_ptr<Shader>(modelRenderer.GetSkinnedBasicShader(), [](Shader*){}), vp, view, camPos);
            // light dir/color also expected by basic shader names
            for (auto& shv : {std::shared_ptr<Shader>(modelRenderer.GetSkinnedBasicShader(), [](Shader*){})}) {
                if(!shv) continue; shv->Bind();
                shv->SetMat4("u_ViewProjection", vp);
                shv->SetMat4("u_View", view);
                shv->SetMat4("u_LightSpaceMatrix", glm::mat4(1.0f));
                shv->SetVec3("u_CameraPos", camPos);
                shv->SetVec3("u_LightDir", glm::normalize(glm::vec3(-0.3f,-1.0f,-0.4f)));
                shv->SetVec3("u_LightColor", glm::vec3(1.0f,0.97f,0.94f));
                shv->SetFloat("u_AmbientStrength", 0.35f);
            }
            modelRenderer.Draw(glm::mat4(1.0f), renderer);
            glfwSwapBuffers(window);

            std::vector<std::uint8_t> pixels((size_t)W*(size_t)H*3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0,0,W,H,GL_RGB,GL_UNSIGNED_BYTE, pixels.data());
            std::string outPath = outDir + "/" + pc.fileName;
            bool saved = SaveBMP(outPath, W, H, pixels);
            std::cout << "  capture: " << outPath << (saved?" [saved]":" [FAILED]") << "\n";
        };

        for (auto& p : poses) renderPose(p);

        // Restore bind pose check
        std::cout << "\n=== RESTORE_BIND ===\n";
        SemanticPose neutral;
        auto r1 = ApplySemanticPoseToRig(profile, refPose, *model, neutral);
        auto r2 = ApplySemanticPoseToRig(profile, refPose, *model, neutral);
        float maxD=0; for(size_t i=0;i<r1.Pose.LocalTransforms.size();++i) for(int cc=0;cc<4;++cc) for(int rr=0;rr<4;++rr) maxD=std::max(maxD,std::abs(r1.Pose.LocalTransforms[i][cc][rr]-r2.Pose.LocalTransforms[i][cc][rr]));
        std::cout << "  deterministic neutral maxDiff="<<maxD<<"\n";
        float maxDRef=0; for(size_t i=0;i<r1.Pose.LocalTransforms.size();++i) for(int cc=0;cc<4;++cc) for(int rr=0;rr<4;++rr) maxDRef=std::max(maxDRef,std::abs(r1.Pose.LocalTransforms[i][cc][rr]-r1.Pose.ReferenceLocalTransforms[i][cc][rr]));
        std::cout << "  neutral vs reference maxDiff="<<maxDRef<<"\n";

        glfwDestroyWindow(window);
        glfwTerminate();
        std::cout << "DONE\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "EXCEPTION: " << ex.what() << "\n";
        return 1;
    }
}
