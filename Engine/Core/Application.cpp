#include "Application.hpp"

#include "Animation/AnimationArtisticParameters.hpp"
#include "Animation/AnimationCurve.hpp"
#include "Animation/AnticipationModifier.hpp"
#include "Animation/BoneInspector.hpp"
#include "Animation/Pose.hpp"
#include "Assets/AssetManager.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Core/AssetPaths.hpp"
#include "Core/Logger.hpp"
#include "Platform/Input/Input.hpp"
#include "Core/Camera.hpp"
#include "Core/CameraController.hpp"
#include "Core/GameObject.hpp"
#include "Core/Scene.hpp"
#include "Core/Transform.hpp"
#include "Platform/Window/Window.hpp"
#include "Renderer/OpenGL/Mesh.hpp"
#include "Renderer/OpenGL/Material.hpp"
#include "Renderer/OpenGL/Mesh.hpp"
#include "Renderer/OpenGL/DebugLineRenderer.hpp"
#include "Renderer/OpenGL/ModelRenderer.hpp"
#include "Renderer/OpenGL/Renderer.hpp"
#include "Renderer/OpenGL/ShadowMap.hpp"
#include "Renderer/OpenGL/SkinningMatrices.hpp"
#include "Renderer/OpenGL/Skybox.hpp"
#include "Renderer/OpenGL/Texture2D.hpp"

#include <glm/vec3.hpp>
#include <glm/vec2.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <glad/gl.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

void Application::Run()
{
    Window window(1280, 720, "KomaEngine");

    if (!gladLoadGL((GLADloadfunc)glfwGetProcAddress))
    {
        Logger::Error("Failed to initialize GLAD");
        throw std::runtime_error("Failed to initialize GLAD");
    }

    GLint majorVersion = 0;
    GLint minorVersion = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &majorVersion);
    glGetIntegerv(GL_MINOR_VERSION, &minorVersion);

    if (majorVersion < 4 || (majorVersion == 4 && minorVersion < 6))
    {
        Logger::Error(
            "OpenGL 4.6 Core required, but got " + std::to_string(majorVersion) + "." +
            std::to_string(minorVersion)
        );
        throw std::runtime_error("OpenGL 4.6 Core context is not available");
    }

    Logger::Info(
        "OpenGL " + std::to_string(majorVersion) + "." + std::to_string(minorVersion) +
        " Core validated"
    );

    Logger::Info("OpenGL initialized successfully");
    Logger::Info(std::string("Version: ") + reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    Logger::Info(std::string("Renderer: ") + reinterpret_cast<const char*>(glGetString(GL_RENDERER)));

    Camera camera;
    camera.SetPosition(glm::vec3(-0.19f, 0.5f, -0.3f));
    camera.SetRotationEulerDegrees(glm::vec3(-9.0f, 0.0f, 0.0f));

    const auto updateViewport = [&window, &camera, this]() {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window.GetHandle(), &width, &height);
        if (width <= 0 || height <= 0) return;
        if (width == m_FramebufferWidth && height == m_FramebufferHeight) return;
        m_FramebufferWidth = width;
        m_FramebufferHeight = height;
        glViewport(0, 0, width, height);
        camera.SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
    };

    updateViewport();

    Renderer renderer;
    AssetManager assets;
    ShadowMap shadowMap;

    const std::string vertexPath = AssetPath("Shaders/basic.vert").string();
    const std::string fragmentPath = AssetPath("Shaders/basic.frag").string();

    auto shader = assets.LoadShader(vertexPath, fragmentPath);
    shader->Bind();
    Logger::Info(std::string("Shader loaded successfully: ") + vertexPath);

    auto depthShader = assets.LoadShader(
        AssetPath("Shaders/shadow_depth.vert").string().c_str(),
        AssetPath("Shaders/shadow_depth.frag").string().c_str()
    );

    auto skyboxShader = assets.LoadShader(
        AssetPath("Shaders/procedural_skybox.vert").string().c_str(),
        AssetPath("Shaders/procedural_skybox.frag").string().c_str()
    );
    Skybox skybox(skyboxShader);

    const std::string texturePath = AssetPath("Textures/pattern.png").string();
    auto texture = assets.LoadTexture2D(texturePath);
    texture->Bind(0);
    shader->SetInt("u_TextureSampler", 0);
    Logger::Info("Texture loaded and bound: " + std::to_string(texture->GetSize().x) + "x" + std::to_string(texture->GetSize().y));

    Material materialTriangle(shader, texture);
    materialTriangle.SetBaseColor(glm::vec3(1.0f));

    Material materialLeft(shader, texture);
    materialLeft.SetBaseColor(glm::vec3(0.95f, 0.25f, 0.25f));

    Material materialRight(shader, texture);
    materialRight.SetBaseColor(glm::vec3(0.05f, 0.15f, 1.0f));

    const std::vector<Mesh::Vertex> vertices{
        {  0.0f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  0.5f, 1.0f,  1.0f, 0.0f, 0.0f, 1.0f },
        { -0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 0.0f,  1.0f, 0.0f, 0.0f, 1.0f },
        {  0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 0.0f,  1.0f, 0.0f, 0.0f, 1.0f }
    };
    const std::vector<unsigned int> indices{ 0, 1, 2 };

    Mesh mesh(vertices, indices);
    Logger::Info("Mesh created successfully");

    const float cos45 = 0.70710678f;
    const float cosX = 0.81649658f;
    const float sinX = 0.57735027f;
    const float s = 0.3f;
    const float offsetX = 0.55f;
    const float offsetY = 0.1f;

    const float corner[8][3] = {
        { s,  s,  s}, { s,  s, -s}, { s, -s,  s}, { s, -s, -s},
        {-s,  s,  s}, {-s,  s, -s}, {-s, -s,  s}, {-s, -s, -s}
    };

    glm::vec3 projected[8];
    for (int i = 0; i < 8; i++)
    {
        const float* c = corner[i];
        const float xr = c[0] * cos45 + c[2] * cos45;
        const float yr = c[1];
        const float zr = -c[0] * cos45 + c[2] * cos45;

        projected[i] = glm::vec3(
            xr + offsetX,
            yr * cosX - zr * sinX + offsetY,
            yr * sinX + zr * cosX
        );
    }

    struct CubeFace
    {
        int corners[4];
        bool reversed;
    };

    const CubeFace cubeFaces[6] = {
        { { 0, 2, 6, 4 }, false }, // cara +z
        { { 1, 5, 7, 3 }, false }, // cara -z
        { { 1, 0, 2, 3 }, false }, // cara +x
        { { 4, 6, 7, 5 }, false }, // cara -x
        { { 1, 5, 4, 0 }, false }, // cara +y
        { { 3, 2, 6, 7 }, false }  // cara -y
    };

    const glm::vec2 faceUVs[4] = {
        glm::vec2(0.0f, 0.0f),
        glm::vec2(1.0f, 0.0f),
        glm::vec2(1.0f, 1.0f),
        glm::vec2(0.0f, 1.0f)
    };

    const glm::vec3 cubeCenter{offsetX, offsetY, 0.0f};

    std::vector<Mesh::Vertex> cubeVertices;
    cubeVertices.reserve(24);
    std::vector<unsigned int> cubeIndices;
    cubeIndices.reserve(36);

    for (const CubeFace& face : cubeFaces)
    {
        bool reversed = face.reversed;

        const glm::vec3 p0 = projected[face.corners[0]];
        const glm::vec3 p1 = projected[face.corners[1]];
        const glm::vec3 p2 = projected[face.corners[2]];
        const glm::vec3 p3 = projected[face.corners[3]];

        glm::vec3 normal = glm::normalize(glm::cross(p1 - p0, p2 - p0));
        if (glm::dot(normal, p0 - cubeCenter) < 0.0f)
        {
            normal = -normal;
            reversed = !reversed;
        }

        const unsigned int base = static_cast<unsigned int>(cubeVertices.size());
        const glm::vec3 corners[4] = { p0, p1, p2, p3 };

        for (int i = 0; i < 4; i++)
        {
            cubeVertices.push_back(Mesh::Vertex{
                corners[i].x, corners[i].y, corners[i].z,
                normal.x, normal.y, normal.z,
                faceUVs[i].x, faceUVs[i].y,
                1.0f, 0.0f, 0.0f, 1.0f
            });
        }

        if (reversed)
        {
            cubeIndices.push_back(base + 0);
            cubeIndices.push_back(base + 2);
            cubeIndices.push_back(base + 1);
            cubeIndices.push_back(base + 0);
            cubeIndices.push_back(base + 3);
            cubeIndices.push_back(base + 2);
        }
        else
        {
            cubeIndices.push_back(base + 0);
            cubeIndices.push_back(base + 1);
            cubeIndices.push_back(base + 2);
            cubeIndices.push_back(base + 0);
            cubeIndices.push_back(base + 2);
            cubeIndices.push_back(base + 3);
        }
    }

    Mesh cube(cubeVertices, cubeIndices);
    Logger::Info("Cube created successfully");

    const std::vector<Mesh::Vertex> groundVertices{
        { -6.0f, -1.0f, -6.0f,  0.0f, 1.0f, 0.0f,  0.0f, 0.0f,  1.0f, 0.0f, 0.0f, 1.0f },
        {  6.0f, -1.0f, -6.0f,  0.0f, 1.0f, 0.0f,  1.0f, 0.0f,  1.0f, 0.0f, 0.0f, 1.0f },
        {  6.0f, -1.0f,  6.0f,  0.0f, 1.0f, 0.0f,  1.0f, 1.0f,  1.0f, 0.0f, 0.0f, 1.0f },
        { -6.0f, -1.0f,  6.0f,  0.0f, 1.0f, 0.0f,  0.0f, 1.0f,  1.0f, 0.0f, 0.0f, 1.0f }
    };
    const std::vector<unsigned int> groundIndices{ 0, 2, 1, 0, 3, 2 };
    Mesh groundMesh(groundVertices, groundIndices);

    Material groundMaterial(shader, nullptr);
    groundMaterial.SetBaseColor(glm::vec3(0.5f, 0.5f, 0.5f));
    groundMaterial.SetMetallic(0.0f);
    groundMaterial.SetRoughness(0.8f);

    Scene scene;

    auto& cubeLeft = scene.AddGameObject("Cube_Left");
    cubeLeft.GetTransform().SetPosition(glm::vec3(-2.0f, 0.0f, 0.0f));
    cubeLeft.GetTransform().SetRotationEulerDegrees(glm::vec3(0.0f, 45.0f, 0.0f));

    auto& cubeRight = scene.AddGameObject("Cube_Right");
    cubeRight.GetTransform().SetPosition(glm::vec3(2.0f, 0.0f, 0.0f));
    cubeRight.GetTransform().SetScale(glm::vec3(0.7f, 0.7f, 0.7f));

    ModelImporter importer;
    auto importedModel = std::make_shared<const Model>(
        importer.Load(AssetPath("Models/Tests/material_test.obj").string().c_str())
    );
    Logger::Info("Model loaded: " + importedModel->Name + " meshes=" +
                 std::to_string(importedModel->Meshes.size()) +
                 " materials=" + std::to_string(importedModel->Materials.size()));

    std::vector<std::shared_ptr<Material>> importedMaterials;
    importedMaterials.reserve(importedModel->Materials.size());
    for (const ImportedMaterial& info : importedModel->Materials)
    {
        std::shared_ptr<Texture2D> importedTexture = nullptr;
        if (!info.TexturePath.empty())
        {
            importedTexture = assets.LoadTexture2D(info.TexturePath);
        }

        auto importedMaterial = std::make_shared<Material>(shader, importedTexture);
        importedMaterial->SetBaseColor(info.DiffuseColor);
        if (!info.NormalMapPath.empty() && info.HasTangents)
        {
            importedMaterial->SetNormalTexture(assets.LoadTexture2D(info.NormalMapPath, false));
            importedMaterial->SetUseNormalMap(true);
        }
        importedMaterials.push_back(std::move(importedMaterial));
    }

    auto characterModel = std::make_shared<const Model>(
        importer.Load(AssetPath("Models/Yanagi/Yanagi.fbx").string().c_str())
    );
    Logger::Info("Model loaded: " + characterModel->Name + " meshes=" +
                 std::to_string(characterModel->Meshes.size()) +
                 " materials=" + std::to_string(characterModel->Materials.size()));

    std::vector<std::shared_ptr<Material>> characterMaterials;
    characterMaterials.reserve(characterModel->Materials.size());
    for (const ImportedMaterial& info : characterModel->Materials)
    {
        std::shared_ptr<Texture2D> characterTexture = nullptr;
        if (!info.TexturePath.empty())
        {
            characterTexture = assets.LoadTexture2D(info.TexturePath);
        }

        auto characterMaterial = std::make_shared<Material>(shader, characterTexture);
        characterMaterial->SetBaseColor(info.DiffuseColor);
        if (!info.NormalMapPath.empty() && info.HasTangents)
        {
            characterMaterial->SetNormalTexture(assets.LoadTexture2D(info.NormalMapPath, false));
            characterMaterial->SetUseNormalMap(true);
        }
        characterMaterials.push_back(std::move(characterMaterial));
    }

    auto& materialInstLeft = scene.AddGameObject("MaterialInst_Left");
    materialInstLeft.GetTransform().SetPosition(glm::vec3(-2.5f, 0.4f, -3.0f));
    materialInstLeft.GetTransform().SetScale(glm::vec3(0.9f, 0.9f, 0.9f));

    auto& materialInstRight = scene.AddGameObject("MaterialInst_Right");
    materialInstRight.GetTransform().SetPosition(glm::vec3(2.5f, 0.4f, -3.0f));
    materialInstRight.GetTransform().SetScale(glm::vec3(0.9f, 0.9f, 0.9f));

    auto& characterInst = scene.AddGameObject("CharacterInst");
    characterInst.GetTransform().SetPosition(glm::vec3(0.0f, -0.979f, -4.0f));
    characterInst.GetTransform().SetRotationEulerDegrees(glm::vec3(0.0f, 0.0f, 0.0f));
    characterInst.GetTransform().SetScale(glm::vec3(0.01f, 0.01f, 0.01f));

    scene.AddPointLight({ glm::vec3(-2.0f, 2.0f, -3.0f), glm::vec3(0.8f, 0.30f, 0.10f) });
    scene.AddPointLight({ glm::vec3( 2.0f, 1.5f, -4.0f), glm::vec3(0.15f, 0.35f, 0.8f) });
    scene.AddPointLight({ glm::vec3( 0.0f, 1.0f, -1.5f), glm::vec3(0.20f, 0.7f, 0.25f) });
    scene.AddPointLight({ glm::vec3( 0.0f, 3.0f, -6.0f), glm::vec3(0.5f, 0.20f, 0.7f) });

    ModelRenderer materialRendererA(importedModel, importedMaterials);
    ModelRenderer materialRendererB(importedModel, importedMaterials);
    ModelRenderer characterRenderer(characterModel, characterMaterials);

    BoneInspector boneInspector;
    const BoneInspectorResult boneInspection = boneInspector.Inspect(*characterModel);
    Logger::Info("Bone inspector: bones=" + std::to_string(boneInspection.BoneCount) +
        " nodes=" + std::to_string(boneInspection.NodeCount) +
        " invalidNodeIndices=" + std::to_string(boneInspection.InvalidNodeIndexCount) +
        " invalidParentIndices=" + std::to_string(boneInspection.InvalidParentIndexCount));

    DebugLineRenderer boneDebugLines;
    DebugLineRenderer boneSelectionLines;
    bool boneDebugReady = boneDebugLines.Initialize();
    bool boneSelectionReady = boneDebugReady && boneSelectionLines.Initialize();
    bool boneInspectorEnabled = false;
    bool showBoneMarkers = true;
    bool showBoneConnections = true;
    bool showBoneAxes = true;
    bool showSelectedBoneAxes = true;
    bool showSelectedBoneChildConnections = true;
    const float selectedBoneAxisLength = 0.06f;
    std::size_t markerStart = 0;
    std::size_t markerCount = 0;
    std::size_t connectionStart = 0;
    std::size_t connectionCount = 0;
    std::size_t axisStart = 0;
    std::size_t axisCount = 0;
    std::size_t selectionCount = 0;

    if (boneDebugReady)
    {
        const glm::mat4 rootMatrix = scene.GetWorldMatrix(characterInst);
        const glm::vec3 markerColor{1.0f, 0.85f, 0.1f};
        const glm::vec3 connectionColor{0.55f, 0.55f, 0.6f};
        const glm::vec3 axisXColor{1.0f, 0.2f, 0.2f};
        const glm::vec3 axisYColor{0.2f, 1.0f, 0.2f};
        const glm::vec3 axisZColor{0.2f, 0.4f, 1.0f};
        const float markerHalfSize = 0.018f;
        const float axisLength = 0.06f;

        boneDebugLines.Begin();
        markerStart = boneDebugLines.GetVertexCount();
        for (const BoneInspectorBoneInfo& bone : boneInspection.Bones)
        {
            if (!bone.HasValidNodeIndex || !bone.HasFiniteTransform)
                continue;
            const glm::mat4 worldBone = rootMatrix * bone.GlobalTransform;
            const glm::vec3 p = glm::vec3(worldBone[3]);
            boneDebugLines.AddLine(p - glm::vec3(markerHalfSize, 0.0f, 0.0f), p + glm::vec3(markerHalfSize, 0.0f, 0.0f), markerColor);
            boneDebugLines.AddLine(p - glm::vec3(0.0f, markerHalfSize, 0.0f), p + glm::vec3(0.0f, markerHalfSize, 0.0f), markerColor);
            boneDebugLines.AddLine(p - glm::vec3(0.0f, 0.0f, markerHalfSize), p + glm::vec3(0.0f, 0.0f, markerHalfSize), markerColor);
        }
        markerCount = boneDebugLines.GetVertexCount() - markerStart;

        connectionStart = boneDebugLines.GetVertexCount();
        for (const BoneInspectorBoneInfo& bone : boneInspection.Bones)
        {
            if (!bone.HasValidNodeIndex || !bone.HasFiniteTransform || !bone.HasValidParentIndex || bone.ParentBoneIndex < 0)
                continue;
            const std::size_t parentIndex = static_cast<std::size_t>(bone.ParentBoneIndex);
            if (parentIndex >= boneInspection.Bones.size())
                continue;
            const BoneInspectorBoneInfo& parent = boneInspection.Bones[parentIndex];
            if (!parent.HasValidNodeIndex || !parent.HasFiniteTransform)
                continue;
            const glm::vec3 childPos = glm::vec3(rootMatrix * bone.GlobalTransform[3]);
            const glm::vec3 parentPos = glm::vec3(rootMatrix * parent.GlobalTransform[3]);
            boneDebugLines.AddLine(parentPos, childPos, connectionColor);
        }
        connectionCount = boneDebugLines.GetVertexCount() - connectionStart;

        axisStart = boneDebugLines.GetVertexCount();
        for (const BoneInspectorBoneInfo& bone : boneInspection.Bones)
        {
            if (!bone.HasValidNodeIndex || !bone.HasFiniteTransform)
                continue;
            const glm::mat4 worldBone = rootMatrix * bone.GlobalTransform;
            const glm::vec3 p = glm::vec3(worldBone[3]);
            const glm::vec3 x = glm::normalize(glm::vec3(worldBone[0])) * axisLength;
            const glm::vec3 y = glm::normalize(glm::vec3(worldBone[1])) * axisLength;
            const glm::vec3 z = glm::normalize(glm::vec3(worldBone[2])) * axisLength;
            boneDebugLines.AddLine(p, p + x, axisXColor);
            boneDebugLines.AddLine(p, p + y, axisYColor);
            boneDebugLines.AddLine(p, p + z, axisZColor);
        }
        axisCount = boneDebugLines.GetVertexCount() - axisStart;
        boneDebugLines.End();
        Logger::Info("Bone inspector debug lines: markers=" + std::to_string(markerCount / 2) +
            " connections=" + std::to_string(connectionCount / 2) +
            " axes=" + std::to_string(axisCount / 2));
        Logger::Info("Bone inspector controls: F1 enable, F2 markers, F3 connections, F4 axes, F10 prev bone, F11 next bone, F12 bone details, G selected axes, H selected child connections");
    }

    auto boneVecToString = [](const glm::vec3& value) {
        return "(" + std::to_string(value.x) + "," + std::to_string(value.y) + "," + std::to_string(value.z) + ")";
    };
    auto boneQuatToString = [](const glm::quat& value) {
        return "(" + std::to_string(value.w) + "," + std::to_string(value.x) + "," +
               std::to_string(value.y) + "," + std::to_string(value.z) + ")";
    };
    auto boneMatToString = [](const glm::mat4& value) {
        std::string out;
        for (int r = 0; r < 4; ++r)
        {
            out += "[" + std::to_string(value[0][r]) + "," + std::to_string(value[1][r]) + "," +
                   std::to_string(value[2][r]) + "," + std::to_string(value[3][r]) + "]";
            if (r < 3) out += " ";
        }
        return out;
    };

    auto logSelectedBone = [&]() {
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        if (selected == nullptr)
        {
            Logger::Info("Bone selected: none");
            return;
        }
        Logger::Info("Bone selected: index=" + std::to_string(selected->BoneIndex) +
            " name='" + selected->Name + "'");
    };

    auto logSelectedBoneDetails = [&]() {
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        if (selected == nullptr)
        {
            Logger::Info("Bone details: none selected");
            return;
        }
        std::string children;
        for (std::size_t ci = 0; ci < selected->ChildBoneIndices.size(); ++ci)
        {
            children += " " + std::to_string(selected->ChildBoneIndices[ci]) + ":'" +
                        (ci < selected->ChildBoneNames.size() ? selected->ChildBoneNames[ci] : "?") + "'";
        }
        const std::string parentName = selected->HasValidParentIndex && selected->ParentBoneIndex >= 0 &&
            static_cast<std::size_t>(selected->ParentBoneIndex) < boneInspection.Bones.size()
            ? boneInspection.Bones[static_cast<std::size_t>(selected->ParentBoneIndex)].Name
            : "(none)";
        Logger::Info("Bone details: index=" + std::to_string(selected->BoneIndex) +
            " name='" + selected->Name + "'" +
            " nodeIndex=" + std::to_string(selected->NodeIndex) +
            " parentBoneIndex=" + std::to_string(selected->ParentBoneIndex) +
            " parentName='" + parentName + "'" +
            " immediateParentNodeIndex=" + std::to_string(selected->ImmediateParentNodeIndex) +
            " immediateParentBoneIndex=" + std::to_string(selected->ImmediateParentBoneIndex) +
            " children=" + std::to_string(selected->ChildBoneIndices.size()) + ":" + children +
            " globalPosition=" + boneVecToString(selected->GlobalPosition) +
            " globalRotation=" + boneQuatToString(selected->GlobalRotation) +
            " globalScale=" + boneVecToString(selected->GlobalScale));
        Logger::Info("Bone details localTransform=" + boneMatToString(selected->LocalTransform));
        Logger::Info("Bone details globalTransform=" + boneMatToString(selected->GlobalTransform));
    };

    auto rebuildSelectionLines = [&]() {
        selectionCount = 0;
        if (!boneSelectionReady)
            return;
        boneSelectionLines.Begin();
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        if (selected != nullptr)
        {
            const glm::mat4 rootMatrix = scene.GetWorldMatrix(characterInst);
            const glm::vec3 selectedColor{1.0f, 0.2f, 0.1f};
            const glm::vec3 parentColor{0.2f, 0.7f, 1.0f};
            const glm::vec3 childColor{0.2f, 1.0f, 0.4f};
            const float markerHalfSize = 0.035f;
            auto addMarker = [&](const BoneInspectorBoneInfo& bone, const glm::vec3& color, float size) {
                if (!bone.HasValidNodeIndex || !bone.HasFiniteTransform)
                    return;
                const glm::vec3 p = glm::vec3(rootMatrix * bone.GlobalTransform[3]);
                boneSelectionLines.AddLine(p - glm::vec3(size, 0.0f, 0.0f), p + glm::vec3(size, 0.0f, 0.0f), color);
                boneSelectionLines.AddLine(p - glm::vec3(0.0f, size, 0.0f), p + glm::vec3(0.0f, size, 0.0f), color);
                boneSelectionLines.AddLine(p - glm::vec3(0.0f, 0.0f, size), p + glm::vec3(0.0f, 0.0f, size), color);
            };

            addMarker(*selected, selectedColor, markerHalfSize);
            if (selected->HasValidParentIndex && selected->ParentBoneIndex >= 0 &&
                static_cast<std::size_t>(selected->ParentBoneIndex) < boneInspection.Bones.size())
            {
                const BoneInspectorBoneInfo& parent = boneInspection.Bones[static_cast<std::size_t>(selected->ParentBoneIndex)];
                addMarker(parent, parentColor, markerHalfSize * 0.8f);
                if (parent.HasValidNodeIndex && parent.HasFiniteTransform)
                {
                    const glm::vec3 from = glm::vec3(rootMatrix * parent.GlobalTransform[3]);
                    const glm::vec3 to = glm::vec3(rootMatrix * selected->GlobalTransform[3]);
                    boneSelectionLines.AddLine(from, to, parentColor);
                }
            }

            if (showSelectedBoneChildConnections)
            {
                std::vector<BoneInspectorChildConnection> childConnections;
                boneInspector.GetSelectedBoneChildConnections(childConnections);
                for (const BoneInspectorChildConnection& connection : childConnections)
                {
                    if (connection.ChildBoneIndex < boneInspection.Bones.size())
                    {
                        addMarker(boneInspection.Bones[connection.ChildBoneIndex], childColor, markerHalfSize * 0.7f);
                    }
                    const glm::vec3 from = glm::vec3(rootMatrix * glm::vec4(connection.From, 1.0f));
                    const glm::vec3 to = glm::vec3(rootMatrix * glm::vec4(connection.To, 1.0f));
                    boneSelectionLines.AddLine(from, to, childColor);
                }
            }
            else
            {
                for (std::size_t childIndex : selected->ChildBoneIndices)
                {
                    if (childIndex >= boneInspection.Bones.size())
                        continue;
                    const BoneInspectorBoneInfo& child = boneInspection.Bones[childIndex];
                    addMarker(child, childColor, markerHalfSize * 0.7f);
                }
            }

            if (showSelectedBoneAxes)
            {
                BoneInspectorSelectedBoneAxes axes;
                if (boneInspector.GetSelectedBoneAxes(axes, selectedBoneAxisLength))
                {
                    const glm::vec3 origin = glm::vec3(rootMatrix * glm::vec4(axes.Origin, 1.0f));
                    const auto addAxis = [&](const glm::vec3& axisDir, const glm::vec3& color) {
                        const glm::vec3 worldDir = glm::vec3(rootMatrix * glm::vec4(axisDir, 0.0f));
                        const float worldLen = glm::length(worldDir);
                        if (!std::isfinite(worldLen) || worldLen <= 1e-8f)
                            return;
                        const glm::vec3 end = origin + (worldDir / worldLen) * axes.Length;
                        if (!std::isfinite(end.x) || !std::isfinite(end.y) || !std::isfinite(end.z))
                            return;
                        boneSelectionLines.AddLine(origin, end, color);
                    };
                    addAxis(axes.XAxis, glm::vec3(1.0f, 0.0f, 0.0f));
                    addAxis(axes.YAxis, glm::vec3(0.0f, 1.0f, 0.0f));
                    addAxis(axes.ZAxis, glm::vec3(0.0f, 0.0f, 1.0f));
                }
            }
        }
        boneSelectionLines.End();
        selectionCount = boneSelectionLines.GetVertexCount();
    };

    const KomaEngine::Skeleton* anticipationSkeleton = characterModel->SkeletonData.get();
    Pose referencePose;
    std::vector<glm::mat4> originalNodeTransforms;
    AnimationCurve anticipationCurve;
    AnimationArtisticParameters anticipationParameters;
    AnticipationModifier anticipationModifier;
    bool anticipationReady = false;
    bool anticipationEnabled = false;
    bool anticipationStateChanged = true;
    float anticipationTime = 1.0f;
    float anticipationIntensity = 1.0f;

    auto logAnticipationState = [&]() {
        Logger::Info("Anticipation state: enabled=" + std::string(anticipationEnabled ? "yes" : "no") +
            " time=" + std::to_string(anticipationTime) +
            " intensity=" + std::to_string(anticipationIntensity));
    };

    auto rebuildAnticipation = [&]() {
        if (!anticipationReady || anticipationSkeleton == nullptr)
            return;

        std::vector<glm::mat4> nodeTransforms = originalNodeTransforms;
        Pose evaluatedPose;
        if (anticipationEnabled && anticipationIntensity > 0.0f)
        {
            anticipationParameters.SetAnticipation(anticipationIntensity);
            if (!anticipationModifier.Evaluate(
                    *anticipationSkeleton,
                    referencePose,
                    anticipationCurve,
                    anticipationParameters,
                    static_cast<double>(anticipationTime),
                    evaluatedPose))
            {
                Logger::Error("Anticipation: failed to evaluate modified pose");
                return;
            }
            evaluatedPose.ApplyTo(nodeTransforms);
        }
        else
        {
            referencePose.ApplyTo(nodeTransforms);
        }

        const SkinningBuildResult result = BuildSkinningData(*characterModel, nodeTransforms);
        if (!characterRenderer.UpdateSkinningData(result))
            Logger::Error("Anticipation: failed to update skinning palettes");
    };

    if (anticipationSkeleton != nullptr && referencePose.CaptureBindPose(*anticipationSkeleton))
    {
        originalNodeTransforms.resize(characterModel->NodeTable.size(), glm::mat4(1.0f));
        for (std::size_t ni = 0; ni < characterModel->NodeTable.size(); ++ni)
        {
            if (characterModel->NodeTable[ni] != nullptr)
                originalNodeTransforms[ni] = characterModel->NodeTable[ni]->LocalTransform;
        }

        auto findBoneIndex = [&](const char* name) -> std::size_t {
            const auto it = anticipationSkeleton->nameToIndex.find(name);
            return it == anticipationSkeleton->nameToIndex.end() ? KomaEngine::kInvalidModelNodeIndex : it->second;
        };

        const std::size_t upperArm = findBoneIndex("Bip001 L UpperArm");
        const std::size_t forearm = findBoneIndex("Bip001 L Forearm");
        const std::size_t hand = findBoneIndex("Bip001 L Hand");
        if (upperArm != KomaEngine::kInvalidModelNodeIndex &&
            forearm != KomaEngine::kInvalidModelNodeIndex &&
            hand != KomaEngine::kInvalidModelNodeIndex)
        {
            anticipationCurve.SetPoints({{0.0, 0.0f}, {0.5, 0.5f}, {1.0, 1.0f}});
            const glm::quat identity{1.0f, 0.0f, 0.0f, 0.0f};
            AnticipationOffset upperOffset;
            upperOffset.BoneIndex = upperArm;
            upperOffset.TranslationOffset = glm::vec3(0.0f, 0.0f, -0.35f);
            upperOffset.RotationOffset = identity;
            AnticipationOffset forearmOffset;
            forearmOffset.BoneIndex = forearm;
            forearmOffset.TranslationOffset = glm::vec3(0.0f, 0.0f, -0.20f);
            forearmOffset.RotationOffset = identity;
            AnticipationOffset handOffset;
            handOffset.BoneIndex = hand;
            handOffset.TranslationOffset = glm::vec3(0.0f, -0.15f, 0.0f);
            handOffset.RotationOffset = identity;
            anticipationReady = anticipationModifier.SetOffset(upperOffset) &&
                anticipationModifier.SetOffset(forearmOffset) &&
                anticipationModifier.SetOffset(handOffset);
        }
    }

    rebuildAnticipation();
    if (anticipationReady)
        Logger::Info("Anticipation controls: F5 toggle, F6 time 0/0.5/1, F7 intensity 0/1/2, F9 restore");
    else
        Logger::Warning("Anticipation: required arm bones not found; diagnostic disabled");
    logAnticipationState();
    anticipationStateChanged = false;

    Input input(window.GetHandle());
    CameraController cameraController(camera, input, window);

    // Benchmark mode (06-052): configurable, reproducible
    static constexpr bool kBenchmarkMode = false;
    static constexpr uint32_t kBenchmarkObjectCount = 100u;

    std::vector<glm::mat4> benchmarkModels;
    Material benchmarkMaterial(shader, nullptr);
    if (kBenchmarkMode)
    {
        camera.SetPosition(glm::vec3(0.0f, 6.0f, 10.0f));
        camera.SetRotationEulerDegrees(glm::vec3(-20.0f, 0.0f, 0.0f));
        window.SetCursorCaptured(false);
        benchmarkMaterial.SetBaseColor(glm::vec3(0.8f, 0.8f, 0.8f));
        benchmarkMaterial.SetMetallic(0.0f);
        benchmarkMaterial.SetRoughness(0.5f);
        benchmarkMaterial.SetUsePBR(false);
        benchmarkMaterial.SetUseNormalMap(false);
        benchmarkMaterial.SetUnlitTest(false);
        const uint32_t cols = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<float>(kBenchmarkObjectCount))));
        const float spacing = 1.6f;
        benchmarkModels.reserve(kBenchmarkObjectCount);
        for (uint32_t i = 0; i < kBenchmarkObjectCount; ++i)
        {
            const uint32_t ix = i % cols;
            const uint32_t iz = i / cols;
            const float x = (static_cast<float>(ix) - static_cast<float>(cols) * 0.5f) * spacing + spacing * 0.5f;
            const float z = -6.0f - static_cast<float>(iz) * spacing;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.0f, z));
            m = glm::scale(m, glm::vec3(0.6f));
            benchmarkModels.push_back(m);
        }
    }

    auto last = std::chrono::steady_clock::now();
    using clock = std::chrono::steady_clock;

    while (!window.ShouldClose())
    {
        window.PollEvents();

        const auto now = std::chrono::steady_clock::now();
        float deltaTime = std::chrono::duration<float>(now - last).count();
        deltaTime = std::clamp(deltaTime, 0.0f, 0.1f);
        last = now;

        input.Update();
        if (!kBenchmarkMode)
        {
            cameraController.Update(deltaTime);
        }

        updateViewport();

        if (input.IsKeyPressed(Key::Escape))
        {
            window.Close();
        }
        static bool prevF8 = false;
        const bool nowF8 = input.IsKeyDown(Key::F8);
        if (nowF8 && !prevF8)
        {
            ModelRenderer::s_ForceDisableSkinningAB = !ModelRenderer::s_ForceDisableSkinningAB;
            Logger::Info(std::string("Skinning comparison: ") + (ModelRenderer::s_ForceDisableSkinningAB ? "A (disabled)" : "B (GPU)"));
        }
        prevF8 = nowF8;

        static bool prevF1 = false;
        static bool prevF2 = false;
        static bool prevF3 = false;
        static bool prevF4 = false;
        const bool nowF1 = input.IsKeyPressed(Key::F1);
        const bool nowF2 = input.IsKeyPressed(Key::F2);
        const bool nowF3 = input.IsKeyPressed(Key::F3);
        const bool nowF4 = input.IsKeyPressed(Key::F4);
        if (nowF1 && !prevF1 && boneDebugReady)
            boneInspectorEnabled = !boneInspectorEnabled;
        if (nowF2 && !prevF2)
            showBoneMarkers = !showBoneMarkers;
        if (nowF3 && !prevF3)
            showBoneConnections = !showBoneConnections;
        if (nowF4 && !prevF4)
            showBoneAxes = !showBoneAxes;
        prevF1 = nowF1;
        prevF2 = nowF2;
        prevF3 = nowF3;
        prevF4 = nowF4;

        static bool prevF5 = false;
        static bool prevF6 = false;
        static bool prevF7 = false;
        static bool prevF9 = false;
        const bool nowF5 = input.IsKeyPressed(Key::F5);
        const bool nowF6 = input.IsKeyPressed(Key::F6);
        const bool nowF7 = input.IsKeyPressed(Key::F7);
        const bool nowF9 = input.IsKeyPressed(Key::F9);
        if (nowF5 && !prevF5 && anticipationReady)
        {
            anticipationEnabled = !anticipationEnabled;
            anticipationStateChanged = true;
        }
        if (nowF6 && !prevF6)
        {
            if (std::fabs(anticipationTime - 0.0f) < 0.001f) anticipationTime = 0.5f;
            else if (std::fabs(anticipationTime - 0.5f) < 0.001f) anticipationTime = 1.0f;
            else anticipationTime = 0.0f;
            anticipationStateChanged = true;
        }
        if (nowF7 && !prevF7)
        {
            if (std::fabs(anticipationIntensity - 0.0f) < 0.001f) anticipationIntensity = 1.0f;
            else if (std::fabs(anticipationIntensity - 1.0f) < 0.001f) anticipationIntensity = 2.0f;
            else anticipationIntensity = 0.0f;
            anticipationParameters.SetAnticipation(anticipationIntensity);
            anticipationStateChanged = true;
        }
        if (nowF9 && !prevF9)
        {
            anticipationEnabled = false;
            anticipationTime = 1.0f;
            anticipationIntensity = 1.0f;
            anticipationParameters.SetAnticipation(anticipationIntensity);
            anticipationStateChanged = true;
        }
        prevF5 = nowF5;
        prevF6 = nowF6;
        prevF7 = nowF7;
        prevF9 = nowF9;

        static bool prevF10 = false;
        static bool prevF11 = false;
        static bool prevF12 = false;
        static bool prevG = false;
        static bool prevH = false;
        const bool nowF10 = input.IsKeyPressed(Key::F10);
        const bool nowF11 = input.IsKeyPressed(Key::F11);
        const bool nowF12 = input.IsKeyPressed(Key::F12);
        const bool nowG = input.IsKeyPressed(Key::G);
        const bool nowH = input.IsKeyPressed(Key::H);
        if (nowF10 && !prevF10)
        {
            if (boneInspector.CycleSelection(-1))
            {
                logSelectedBone();
                rebuildSelectionLines();
            }
        }
        if (nowF11 && !prevF11)
        {
            if (boneInspector.CycleSelection(1))
            {
                logSelectedBone();
                rebuildSelectionLines();
            }
        }
        if (nowF12 && !prevF12)
            logSelectedBoneDetails();
        if (nowG && !prevG)
        {
            showSelectedBoneAxes = !showSelectedBoneAxes;
            Logger::Info(std::string("Selected bone axes: ") + (showSelectedBoneAxes ? "ON" : "OFF"));
            rebuildSelectionLines();
        }
        if (nowH && !prevH)
        {
            showSelectedBoneChildConnections = !showSelectedBoneChildConnections;
            Logger::Info(std::string("Selected bone child connections: ") + (showSelectedBoneChildConnections ? "ON" : "OFF"));
            rebuildSelectionLines();
        }
        prevF10 = nowF10;
        prevF11 = nowF11;
        prevF12 = nowF12;
        prevG = nowG;
        prevH = nowH;

        if (anticipationStateChanged)
        {
            rebuildAnticipation();
            logAnticipationState();
            anticipationStateChanged = false;
        }

        Update(deltaTime);

        const glm::vec3 lightDirection = glm::normalize(glm::vec3(0.5f, 1.0f, 0.3f));
        const glm::mat4 lightView = glm::lookAt(
            lightDirection * 10.0f,
            glm::vec3(0.0f, 0.0f, -2.0f),
            glm::vec3(0.0f, 1.0f, 0.0f)
        );
        const glm::mat4 lightProjection = glm::ortho(-6.0f, 6.0f, -6.0f, 6.0f, 0.1f, 30.0f);
        shadowMap.SetLightSpaceMatrix(lightProjection * lightView);

        renderer.BeginFrameStats();
        shadowMap.Begin();
        depthShader->Bind();
        depthShader->SetMat4("u_LightViewProjection", shadowMap.GetLightSpaceMatrix());

        if (kBenchmarkMode)
        {
            for (const glm::mat4& bm : benchmarkModels)
            {
                depthShader->SetMat4("u_Model", bm);
                renderer.Draw(cube);
            }
        }
        else
        {
            depthShader->SetMat4("u_Model", glm::mat4(1.0f));
            renderer.Draw(mesh);
            renderer.Draw(groundMesh);
            for (const GameObject* object : { &cubeLeft, &cubeRight })
            {
                depthShader->SetMat4("u_Model", scene.GetWorldMatrix(*object));
                renderer.Draw(cube);
            }
            Shader* skShadowList[] = {
                materialRendererA.GetSkinnedShadowShader(),
                materialRendererB.GetSkinnedShadowShader(),
                characterRenderer.GetSkinnedShadowShader()
            };
            for (Shader* ss : skShadowList)
            {
                if (!ss) continue;
                ss->Bind();
                ss->SetMat4("u_LightViewProjection", shadowMap.GetLightSpaceMatrix());
            }
            materialRendererA.DrawDepth(scene.GetWorldMatrix(materialInstLeft), *depthShader, renderer);
            materialRendererB.DrawDepth(scene.GetWorldMatrix(materialInstRight), *depthShader, renderer);
            characterRenderer.DrawDepth(scene.GetWorldMatrix(characterInst), *depthShader, renderer);
        }
        shadowMap.End();

        shader->Bind();
        shader->SetBool("u_ToneMappingEnabled", true);
        skyboxShader->Bind();
        skyboxShader->SetBool("u_ToneMappingEnabled", true);

        const glm::mat4 viewProjection = camera.GetProjectionMatrix() * camera.GetViewMatrix();

        renderer.SetClearColor(0.08f, 0.10f, 0.15f, 1.0f);
        renderer.Clear();

        shader->Bind();
        shader->SetMat4("u_ViewProjection", viewProjection);
        shader->SetVec3("u_CameraPosition", camera.GetPosition());
        shader->SetVec3("u_LightDirection", lightDirection);
        shader->SetVec3("u_AmbientColor", skybox.GetAmbientColor());
        shader->SetMat4("u_LightSpaceMatrix", shadowMap.GetLightSpaceMatrix());
        shader->SetInt("u_ShadowEnabled", 1);
        shader->SetFloat("u_ShadowBias", shadowMap.GetBias());
        shadowMap.BindTexture(2);
        shader->SetInt("u_ShadowMap", 2);
        const auto& pointLights = scene.GetPointLights();
        const int pointLightCount = std::min<std::size_t>(pointLights.size(), 4);
        shader->SetInt("u_PointLightCount", pointLightCount);
        for (int i = 0; i < pointLightCount; i++)
        {
            const std::string positionName = "u_PointLightPosition[" + std::to_string(i) + "]";
            const std::string colorName = "u_PointLightColor[" + std::to_string(i) + "]";
            shader->SetVec3(positionName.c_str(), pointLights[i].Position);
            shader->SetVec3(colorName.c_str(), pointLights[i].Color);
        }
        // Propagate globals to all skinned shaders (reusable)
        Shader* skinnedShaders[] = {
            materialRendererA.GetSkinnedBasicShader(),
            materialRendererB.GetSkinnedBasicShader(),
            characterRenderer.GetSkinnedBasicShader()
        };
        for (Shader* ssk : skinnedShaders)
        {
            if (!ssk) continue;
            ssk->Bind();
            ssk->SetMat4("u_ViewProjection", viewProjection);
            ssk->SetVec3("u_CameraPosition", camera.GetPosition());
            ssk->SetVec3("u_LightDirection", lightDirection);
            ssk->SetVec3("u_AmbientColor", skybox.GetAmbientColor());
            ssk->SetMat4("u_LightSpaceMatrix", shadowMap.GetLightSpaceMatrix());
            ssk->SetInt("u_ShadowEnabled", 1);
            ssk->SetFloat("u_ShadowBias", shadowMap.GetBias());
            ssk->SetInt("u_ShadowMap", 2);
            ssk->SetBool("u_ToneMappingEnabled", true);
            ssk->SetBool("u_UnlitTest", false);
            ssk->SetInt("u_PointLightCount", pointLightCount);
            for (int i = 0; i < pointLightCount; i++)
            {
                const std::string positionName = "u_PointLightPosition[" + std::to_string(i) + "]";
                const std::string colorName = "u_PointLightColor[" + std::to_string(i) + "]";
                ssk->SetVec3(positionName.c_str(), pointLights[i].Position);
                ssk->SetVec3(colorName.c_str(), pointLights[i].Color);
            }
        }

        if (kBenchmarkMode)
        {
            for (const glm::mat4& bm : benchmarkModels)
            {
                shader->SetMat4("u_Model", bm);
                renderer.Draw(cube, benchmarkMaterial);
            }
        }
        else
        {
            shader->SetMat4("u_Model", glm::mat4(1.0f));
            renderer.Draw(groundMesh, groundMaterial);
            renderer.Draw(mesh, materialTriangle);
            for (const GameObject* object : { &cubeLeft, &cubeRight })
            {
                const Material& material = (object == &cubeLeft) ? materialLeft : materialRight;
                shader->SetMat4("u_Model", scene.GetWorldMatrix(*object));
                renderer.Draw(cube, material);
            }
            materialRendererA.Draw(scene.GetWorldMatrix(materialInstLeft), renderer);
            materialRendererB.Draw(scene.GetWorldMatrix(materialInstRight), renderer);
            characterRenderer.Draw(scene.GetWorldMatrix(characterInst), renderer);
        }

        skybox.Draw(camera, renderer, m_Time);

        if (boneInspectorEnabled && boneDebugReady)
        {
            if (showBoneMarkers)
                boneDebugLines.DrawRange(viewProjection, markerStart, markerCount);
            if (showBoneConnections)
                boneDebugLines.DrawRange(viewProjection, connectionStart, connectionCount);
            if (showBoneAxes)
                boneDebugLines.DrawRange(viewProjection, axisStart, axisCount);
            if (selectionCount > 0)
                boneSelectionLines.DrawRange(viewProjection, 0, selectionCount);
        }

        window.SwapBuffers();

    }
}

void Application::Update(float deltaTime)
{
    m_Time += deltaTime;
}

