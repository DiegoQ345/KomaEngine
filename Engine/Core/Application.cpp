#include "Application.hpp"

#include "Animation/AnimationArtisticParameters.hpp"
#include "Animation/AnimationCurve.hpp"
#include "Animation/AnticipationModifier.hpp"
// TEMP 08-173B secondary motion visual demo
#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Animation/PositionBasedRetargeter.hpp"
#include "Animation/SemanticPoseApplier.hpp"
#include "Animation/SecondaryMotionSolver.hpp"
#include "Rig/SecondaryMotionGroup.hpp"
#include "Rig/SkeletonProfile.hpp"
#include <GLFW/glfw3.h>
#include "Animation/BoneInspector.hpp"
#include "Animation/SkinWeightDiagnostics.hpp"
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
#include "Renderer/OpenGL/MotionClipDebugDraw.hpp"
#include "MotionIO/BvhImport.hpp"
#include "MotionIO/GlbMotionAdapter.hpp"
#include "MotionIO/MotionEdit.hpp"
#include "Animation/MotionValidation.hpp"
#include <filesystem>
#include <cstdlib>
#include <fstream>
#include "Renderer/OpenGL/ModelRenderer.hpp"
#include "Renderer/OpenGL/Renderer.hpp"
#include "Renderer/OpenGL/ShadowMap.hpp"
#include "Renderer/OpenGL/SkinningMatrices.hpp"
#include "Renderer/OpenGL/Skybox.hpp"
#include "Renderer/OpenGL/SkinWeightDebug.hpp"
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
#include <unordered_map>
#include <array>
#include <cstdint>

namespace
{
    // 5x7 bitmap font, ASCII 32..126, each char 7 rows, 5 bits per row (bit 4 = leftmost).
    static constexpr uint8_t kFont5x7[95][7] = {
        {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // space
        {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, // !
        {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, // "
        {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, // #
        {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, // $
        {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, // %
        {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, // &
        {0x0C,0x04,0x08,0x00,0x00,0x00,0x00}, // '
        {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, // (
        {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, // )
        {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, // *
        {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, // +
        {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}, // ,
        {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // -
        {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, // .
        {0x00,0x01,0x02,0x04,0x08,0x10,0x00}, // /
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, // 2
        {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, // 3
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 5
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // 6
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // 9
        {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, // :
        {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, // ;
        {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, // <
        {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, // =
        {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, // >
        {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, // ?
        {0x0E,0x11,0x01,0x0D,0x15,0x15,0x0E}, // @
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, // D
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // F
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // G
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // H
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // I
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // J
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // K
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // M
        {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, // N
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // O
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // P
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // Q
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // V
        {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, // W
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // X
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // Y
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // Z
        {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, // [
        {0x00,0x10,0x08,0x04,0x02,0x01,0x00}, // backslash
        {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, // ]
        {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, // ^
        {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, // _
        {0x08,0x04,0x02,0x00,0x00,0x00,0x00}, // `
        {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, // a
        {0x10,0x10,0x16,0x19,0x11,0x11,0x1E}, // b
        {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, // c
        {0x01,0x01,0x0D,0x13,0x11,0x11,0x0F}, // d
        {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, // e
        {0x06,0x09,0x08,0x1C,0x08,0x08,0x08}, // f
        {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}, // g
        {0x10,0x10,0x16,0x19,0x11,0x11,0x11}, // h
        {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, // i
        {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}, // j
        {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, // k
        {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, // l
        {0x00,0x00,0x1A,0x15,0x15,0x11,0x11}, // m
        {0x00,0x00,0x16,0x19,0x11,0x11,0x11}, // n
        {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, // o
        {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}, // p
        {0x00,0x00,0x0D,0x13,0x0F,0x01,0x01}, // q
        {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, // r
        {0x00,0x00,0x0E,0x10,0x0E,0x01,0x1E}, // s
        {0x08,0x08,0x1C,0x08,0x08,0x09,0x06}, // t
        {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, // u
        {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}, // v
        {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, // w
        {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, // x
        {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, // y
        {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, // z
        {0x02,0x04,0x04,0x08,0x04,0x04,0x02}, // {
        {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, // |
        {0x08,0x04,0x04,0x02,0x04,0x04,0x08}, // }
        {0x00,0x08,0x15,0x02,0x00,0x00,0x00}, // ~
    };

    void AddDebugChar(DebugLineRenderer& r, float x, float y, float scale, const glm::vec3& color, char c)
    {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 32 || uc > 126) uc = '?';
        const uint8_t* glyph = kFont5x7[uc - 32];
        for (int row = 0; row < 7; ++row)
        {
            uint8_t bits = glyph[row];
            for (int col = 0; col < 5; ++col)
            {
                if (bits & (1u << (4 - col)))
                {
                    float px = x + col * scale;
                    float py = y + row * scale;
                    // draw a small filled pixel as two diagonal lines forming an X? No - better draw a small box as 4 lines.
                    // For simplicity at small scale, draw one horizontal line segment per pixel.
                    r.AddLine(glm::vec3(px, py + scale * 0.5f, 0.0f), glm::vec3(px + scale, py + scale * 0.5f, 0.0f), color);
                }
            }
        }
    }

    void AddDebugText(DebugLineRenderer& r, float x, float y, float scale, const glm::vec3& color, const std::string& text)
    {
        float cx = x;
        for (char c : text)
        {
            if (c == '\n') { cx = x; y += scale * 8.0f; continue; }
            AddDebugChar(r, cx, y, scale, color, c);
            cx += scale * 6.0f;
        }
    }

    void AddFilledRect(DebugLineRenderer& r, float x, float y, float w, float h, const glm::vec3& color)
    {
        // Fill with horizontal lines
        for (float yy = y; yy < y + h; yy += 1.0f)
        {
            r.AddLine(glm::vec3(x, yy, 0.0f), glm::vec3(x + w, yy, 0.0f), color);
        }
    }

    void AddRectBorder(DebugLineRenderer& r, float x, float y, float w, float h, const glm::vec3& color)
    {
        r.AddLine(glm::vec3(x, y, 0), glm::vec3(x + w, y, 0), color);
        r.AddLine(glm::vec3(x + w, y, 0), glm::vec3(x + w, y + h, 0), color);
        r.AddLine(glm::vec3(x + w, y + h, 0), glm::vec3(x, y + h, 0), color);
        r.AddLine(glm::vec3(x, y + h, 0), glm::vec3(x, y, 0), color);
    }
}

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
    DebugLineRenderer skinWeightLegendLines;
    bool boneDebugReady = boneDebugLines.Initialize();
    bool boneSelectionReady = boneDebugReady && boneSelectionLines.Initialize();
    bool skinWeightLegendReady = skinWeightLegendLines.Initialize();
    bool boneInspectorEnabled = false;
    bool showBoneMarkers = true;
    bool showBoneConnections = true;
    bool showBoneAxes = true;
    bool showSelectedBoneAxes = true;
    bool showSelectedBoneChildConnections = true;
    const float selectedBoneAxisLength = 0.06f;
    bool skinWeightDebugEnabled = false;
    std::vector<std::size_t> affectedSkinnedMeshes;
    std::size_t selectedAffectedMeshCursor = 0;
    std::size_t markerStart = 0;
    std::size_t markerCount = 0;
    std::size_t connectionStart = 0;
    std::size_t connectionCount = 0;
    std::size_t axisStart = 0;
    std::size_t axisCount = 0;
    std::size_t selectionCount = 0;

    using SkinDiagNavCase = KomaEngine::SkinWeightDiagnosticNavCase;
    std::vector<SkinDiagNavCase> skinDiagCases;
    std::size_t skinDiagCaseCursor = 0;
    {
        KomaEngine::SkinWeightDiagnostics diag(1e-3f);
        auto diagReport = diag.Analyze(*characterModel);
        skinDiagCases = KomaEngine::BuildSkinWeightDiagnosticNavCases(diagReport);
        Logger::Info("Skin weight diagnostics: cases=" + std::to_string(skinDiagCases.size()) +
            " (>4=" + std::to_string(diagReport.TotalVerticesMoreThan4) +
            ", sumOut=" + std::to_string(diagReport.VerticesWithSumOutOfTolerance.size()) +
            ", invalid=" + std::to_string(diagReport.VerticesWithInvalidData.size()) +
            ", bonesNoReal=" + std::to_string(diagReport.BonesWithoutRealInfluences.size()) +
            ", bindingsNoReal=" + std::to_string(diagReport.BonesWithBindingsButNoRealInfluences.size()) +
            ", suspicious=" + std::to_string(diagReport.SuspiciousCandidates.size()) + ")");
    }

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
        Logger::Info("Bone inspector controls: F1 enable, F2 markers, F3 connections, F4 axes, F10 prev bone, F11 next bone, F12 bone details, G selected axes, H selected child connections, J skin weight debug, K prev affected mesh, L next affected mesh, N next diag case, M prev diag case");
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

    auto getSelectedDebugMeshIndex = [&]() -> std::size_t {
        if (affectedSkinnedMeshes.empty())
            return KomaEngine::kInvalidModelNodeIndex;
        if (selectedAffectedMeshCursor >= affectedSkinnedMeshes.size())
            selectedAffectedMeshCursor = 0;
        return affectedSkinnedMeshes[selectedAffectedMeshCursor];
    };

    auto refreshAffectedSkinnedMeshes = [&]() {
        const std::size_t previousMesh = getSelectedDebugMeshIndex();
        affectedSkinnedMeshes.clear();
        selectedAffectedMeshCursor = 0;
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        if (selected == nullptr || !characterModel)
            return;
        for (std::size_t mi = 0; mi < characterModel->Meshes.size(); ++mi)
        {
            const ModelMesh& mm = characterModel->Meshes[mi];
            if (mm.SkinWeights.empty() || mm.BoneBindings.empty())
                continue;
            const auto q = boneInspector.GetSkinInfluencesForBone(mi, selected->BoneIndex);
            if (q.IsValidQuery() && q.HasResults())
                affectedSkinnedMeshes.push_back(mi);
        }
        if (previousMesh != KomaEngine::kInvalidModelNodeIndex)
        {
            for (std::size_t i = 0; i < affectedSkinnedMeshes.size(); ++i)
            {
                if (affectedSkinnedMeshes[i] == previousMesh)
                {
                    selectedAffectedMeshCursor = i;
                    break;
                }
            }
        }
    };

    auto getSkinWeightDebugStatus = [&]() -> std::string {
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        if (selected == nullptr)
            return "NO_BONE_SELECTED";
        if (affectedSkinnedMeshes.empty())
            return "NO AFFECTED MESHES";
        const std::size_t meshIndex = getSelectedDebugMeshIndex();
        if (meshIndex == KomaEngine::kInvalidModelNodeIndex)
            return "NO AFFECTED MESHES";
        const auto q = boneInspector.GetSkinInfluencesForBone(meshIndex, selected->BoneIndex);
        if (!q.IsValidQuery() || !q.HasResults())
        {
            // distinguish palette vs no influence
            if (meshIndex < characterModel->Meshes.size())
            {
                bool inPalette = false;
                for (const auto& b : characterModel->Meshes[meshIndex].BoneBindings)
                    if (b.skeletonBoneIndex == selected->BoneIndex) { inPalette = true; break; }
                if (!inPalette)
                    return "BONE NOT IN GPU PALETTE";
            }
            return "NO INFLUENCE IN THIS MESH";
        }
        return "INFLUENCE FOUND";
    };

    auto logSkinWeightDebugState = [&]() {
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        const std::string boneName = selected ? selected->Name : "(none)";
        const std::size_t boneIndex = selected ? selected->BoneIndex : KomaEngine::kInvalidModelNodeIndex;
        const std::size_t meshIndex = getSelectedDebugMeshIndex();
        const std::string status = getSkinWeightDebugStatus();
        std::size_t affectedVerts = 0;
        if (selected && meshIndex != KomaEngine::kInvalidModelNodeIndex)
        {
            const auto q = boneInspector.GetSkinInfluencesForBone(meshIndex, selected->BoneIndex);
            if (q.IsValidQuery()) affectedVerts = q.Influences.size();
        }
        Logger::Info(
            std::string("SkinWeightDebug: ") + (skinWeightDebugEnabled ? "ON" : "OFF") +
            " status=" + status +
            " meshIndex=" + (meshIndex == KomaEngine::kInvalidModelNodeIndex ? std::string("none") : std::to_string(meshIndex)) +
            " affectedMesh=" + (affectedSkinnedMeshes.empty() ? std::string("0/0") : (std::to_string(selectedAffectedMeshCursor + 1) + "/" + std::to_string(affectedSkinnedMeshes.size()))) +
            " boneIndex=" + std::to_string(boneIndex) +
            " bone='" + boneName + "'" +
            " affectedVertices=" + std::to_string(affectedVerts));
    };

    auto applySkinWeightDebug = [&]() {
        const BoneInspectorBoneInfo* selected = boneInspector.GetSelectedBone();
        if (!skinWeightDebugEnabled || selected == nullptr || affectedSkinnedMeshes.empty())
        {
            characterRenderer.SetSkinWeightDebug(false, 0, 0);
            return;
        }
        const std::size_t meshIndex = getSelectedDebugMeshIndex();
        if (meshIndex == KomaEngine::kInvalidModelNodeIndex)
        {
            characterRenderer.SetSkinWeightDebug(false, 0, 0);
            return;
        }
        characterRenderer.SetSkinWeightDebug(true, meshIndex, selected->BoneIndex);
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

    // ================= TEMP 08-173B: Yanagi Secondary Motion visual demo =================
    // Activated only by env var. Remove after human visual validation.
    const bool secondaryMotionDemoActive = []() {
        const char* v = std::getenv("KOMA_YANAGI_SECONDARY_MOTION_DEMO");
        return v && std::string(v) == "1";
    }();
    struct SecondaryMotionDemo {
        bool active = false;
        bool secondaryEnabled = true;
        bool primaryPlaying = true;
        float phase = 0.0f; // seconds
        float speed = 1.2f;
        std::vector<std::string> nodeNames;
        std::vector<std::size_t> nodeParents;
        std::vector<glm::mat4> bindLocals;
        KomaEngine::Rig::SkeletonProfile motionProfile{"YanagiSecondaryMotionDemo"};
        std::vector<KomaEngine::Rig::SecondaryMotionGroup> groups;
        KomaEngine::Animation::SecondaryMotionSettings settings;
        KomaEngine::Animation::SecondaryMotionSolver solver{KomaEngine::Animation::SecondaryMotionSettings{}};
        KomaEngine::Animation::SecondaryMotionState state;
        std::shared_ptr<const Model> model;
        ModelRenderer* renderer = nullptr;
        std::vector<std::size_t> hairIndices;
        int mode = 3; // 1 neutral,2 primary no sec,3 primary+sec,4 stopped settle,5 replay,6 disabled compare
    } smDemo;
    auto smSetWindowStatus = [&](const char* extra){
        if (!secondaryMotionDemoActive) return;
        std::string title = std::string("KomaEngine - 08-173B SecondaryMotionDemo | ")
            + (smDemo.secondaryEnabled ? "SECONDARY MOTION: ON" : "SECONDARY MOTION: OFF")
            + " | " + (smDemo.primaryPlaying ? "PRIMARY MOTION: PLAYING" : "PRIMARY MOTION: STOPPED")
            + " | mode=" + std::to_string(smDemo.mode)
            + (extra && *extra ? std::string(" | ") + extra : "");
        glfwSetWindowTitle(window.GetHandle(), title.c_str());
    };
    auto smApplyFrame = [&](float dt){
        if (!smDemo.active || !smDemo.model || !smDemo.renderer) return;
        // primary pose (deterministic head+spine yaw). Motion moves parents, not secondary bones.
        float headYaw = 0.0f; float spineYaw = 0.0f;
        if (smDemo.primaryPlaying && smDemo.mode != 1) {
            // smooth back-and-forth motion
            float s = std::sin(smDemo.phase * 1.6f);
            headYaw = 35.0f * s;
            spineYaw = 12.0f * s;
        }
        KomaEngine::Animation::SemanticPose pose;
        using KomaEngine::Rig::SemanticRoleKey; using KomaEngine::Rig::SemanticRole; using KomaEngine::Rig::Laterality;
        if (std::abs(spineYaw) > 0.0001f) pose.SetRotation(SemanticRoleKey(SemanticRole("Spine"), Laterality::Center, std::nullopt), glm::normalize(glm::angleAxis(glm::radians(spineYaw), glm::vec3(0,1,0))));
        if (std::abs(headYaw) > 0.0001f) pose.SetRotation(SemanticRoleKey(SemanticRole("Head"), Laterality::Center, std::nullopt), glm::normalize(glm::angleAxis(glm::radians(headYaw), glm::vec3(0,1,0))));

        // reference pose for applier (bind)
        KomaEngine::ReferencePose refPose;
        auto refOpt = KomaEngine::ReferencePose::CaptureBindPose(*smDemo.model);
        if (!refOpt || !refOpt->IsValid()) return;
        refPose = *refOpt;
        auto applyRes = KomaEngine::Animation::ApplySemanticPoseToRig(smDemo.motionProfile, refPose, *smDemo.model, pose);
        if (!applyRes.Ok) return;
        std::vector<glm::mat4> primaryLocals = applyRes.Pose.LocalTransforms;

        std::vector<glm::mat4> finalLocals = primaryLocals;
        if (smDemo.secondaryEnabled && smDemo.mode != 2 && smDemo.mode != 6) {
            // keep solver active (even when primary stopped, mode 4) so settling is observable
            auto res = smDemo.solver.Update(smDemo.groups, primaryLocals, smDemo.nodeNames, smDemo.nodeParents, dt, smDemo.state);
            if (res.Ok) finalLocals = std::move(res.NodeLocalTransforms);
        } else {
            // OFF / compare mode: ensure no residual (reset dynamics to primary)
            // We still call reset-like behavior by syncing state through a disabled update
            auto groupsOff = smDemo.groups;
            for (auto& g : groupsOff) g.Enabled = false;
            auto res = smDemo.solver.Update(groupsOff, primaryLocals, smDemo.nodeNames, smDemo.nodeParents, dt, smDemo.state);
            if (res.Ok) finalLocals = std::move(res.NodeLocalTransforms); // equals primary
        }

        const SkinningBuildResult skin = BuildSkinningData(*smDemo.model, finalLocals);
        smDemo.renderer->UpdateSkinningData(skin);
    };

    if (secondaryMotionDemoActive)
    {
        smDemo.active = true;
        smDemo.model = characterModel;
        smDemo.renderer = &characterRenderer;
        // Build node arrays
        smDemo.nodeNames.clear(); smDemo.nodeParents.clear(); smDemo.bindLocals.clear();
        std::size_t dfsIndex = 0; bool hierOk = true;
        std::function<void(const ModelNode&, std::size_t)> walk = [&](const ModelNode& node, std::size_t parent){
            if (!hierOk || dfsIndex >= characterModel->NodeTable.size()) { hierOk=false; return; }
            const auto& tn = characterModel->NodeTable[dfsIndex];
            if (!tn || tn->Name != node.Name) { hierOk=false; return; }
            smDemo.nodeNames.push_back(node.Name); smDemo.nodeParents.push_back(parent); smDemo.bindLocals.push_back(node.LocalTransform);
            std::size_t cur = dfsIndex++;
            for (auto& cnode : node.Children) { walk(cnode, cur); if(!hierOk) return; }
        };
        walk(characterModel->RootNode, static_cast<std::size_t>(-1));
        hierOk = hierOk && (smDemo.nodeNames.size() == characterModel->NodeTable.size());

        auto findByName = [&](const std::string& name)->std::size_t{ for(std::size_t i=0;i<smDemo.nodeNames.size();++i) if(smDemo.nodeNames[i]==name) return i; return (std::size_t)-1; };
        auto makeChain = [&](const std::string& chainId, const std::vector<std::string>& boneNames)->KomaEngine::Rig::SecondaryMotionChain {
            KomaEngine::Rig::SecondaryMotionChain chain; chain.Id = chainId;
            for (auto& hn : boneNames) {
                std::size_t idx = findByName(hn);
                if (idx == (std::size_t)-1) { Logger::Warning("[08-173B] hair bone not found: " + hn); continue; }
                std::vector<std::string> segs; std::size_t cur=idx; while(cur < smDemo.nodeNames.size()){ segs.push_back(smDemo.nodeNames[cur]); cur = smDemo.nodeParents[cur]; if(segs.size()>smDemo.nodeNames.size()+2) break; }
                std::reverse(segs.begin(), segs.end()); chain.Bones.push_back(KomaEngine::Rig::BoneRef(segs));
            }
            return chain;
        };
        auto makeGroup = [&](const std::string& id, const std::vector<KomaEngine::Rig::SecondaryMotionChain>& chains)->KomaEngine::Rig::SecondaryMotionGroup {
            KomaEngine::Rig::SecondaryMotionGroup g; g.Id=id; g.Type=KomaEngine::Rig::SecondaryMotionGroupType::Hair; g.Enabled=true;
            g.Stiffness=0.25f; g.Damping=0.18f; g.GravityX=0.0f; g.GravityY=-9.8f; g.GravityZ=0.0f; g.Limits.MaxAngleDegrees=35.0f;
            g.Chains = chains; return g;
        };

        // 08-173G: corrected coverage (no bone overlap between chains/groups). Evidence: 08-173F CSVs.
        // HairB main is a continuous chain through HairB_04 -> HairB_String_01..06 (covers HairB + HairB_String main).
        // HairB_StringA/B and HairbandA/B branch off but use distinct bones only.
        // HairG branches off HairF_02 (distinct bones). HairF uses full 01..05 (replaces 01..03).
        smDemo.groups.clear();
        smDemo.hairIndices.clear();
        smDemo.groups.push_back(makeGroup("yanagi.hair.B_main", { makeChain("hair.B.main", {"Ctr_HairB_01","Ctr_HairB_02","Ctr_HairB_03","Ctr_HairB_04","Ctr_HairB_String_01","Ctr_HairB_String_02","Ctr_HairB_String_03","Ctr_HairB_String_04","Ctr_HairB_String_05","Ctr_HairB_String_06"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.B_strings", { makeChain("hair.B.stringA", {"Ctr_HairB_StringA_01","Ctr_HairB_StringA_02"}), makeChain("hair.B.stringB", {"Ctr_HairB_StringB_01","Ctr_HairB_StringB_02"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.bands", { makeChain("hair.bandA", {"Ctr_HairbandA_01","Ctr_HairbandA_02"}), makeChain("hair.bandB", {"Ctr_HairbandB_01","Ctr_HairbandB_02"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.C", { makeChain("hair.C", {"Ctr_HairC_01","Ctr_HairC_02","Ctr_HairC_03"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.D", { makeChain("hair.D", {"Ctr_HairD_01","Ctr_HairD_02","Ctr_HairD_03"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.E", { makeChain("hair.E", {"Ctr_HairE_01","Ctr_HairE_02","Ctr_HairE_03"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.F_full", { makeChain("hair.F.full", {"Ctr_HairF_01","Ctr_HairF_02","Ctr_HairF_03","Ctr_HairF_04","Ctr_HairF_05"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.G", { makeChain("hair.G", {"Ctr_HairG_01","Ctr_HairG_02","Ctr_HairG_03"}) }));
        smDemo.groups.push_back(makeGroup("yanagi.hair.A", { makeChain("hair.A", {"Ctr_HairA"}) }));

        // Keep hairIndices for reference (F chain) used by debug/log context
        for (auto& hn : std::vector<std::string>{"Ctr_HairF_01","Ctr_HairF_02","Ctr_HairF_03","Ctr_HairF_04","Ctr_HairF_05"}) {
            smDemo.hairIndices.push_back(findByName(hn));
        }

        std::size_t totalBones = 0; for (auto& g : smDemo.groups) for (auto& ch : g.Chains) totalBones += ch.Bones.size();
        Logger::Info("[08-173B/G] SecondaryMotion groups=" + std::to_string(smDemo.groups.size()) + " chainsTotalBones=" + std::to_string(totalBones) + " (corrected coverage, no overlaps)");

        smDemo.settings.FixedTimeStepSeconds = 1.0f/60.0f; smDemo.settings.MaxSubStepsPerUpdate = 8; smDemo.settings.GravityInfluence = 0.25f; smDemo.settings.AutoResetAngleThresholdRadians = 0.0f;
        smDemo.solver = KomaEngine::Animation::SecondaryMotionSolver(smDemo.settings);

        // Primary motion profile (semantic roles only)
        auto AddRole = [&](const char* role, KomaEngine::Rig::Laterality lat, const std::string& path) {
            smDemo.motionProfile.AddBoneRef(KomaEngine::Rig::BoneRef::FromPathString(path));
            smDemo.motionProfile.AddSemanticAssociation(KomaEngine::Rig::SemanticRole(role), lat, std::nullopt, KomaEngine::Rig::BoneRef::FromPathString(path));
        };
        const std::string P = "RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis";
        const std::string S = P + "/Bip001 Spine";
        const std::string S1 = S + "/Bip001 Spine1";
        const std::string S2 = S1 + "/Bip001 Spine2";
        AddRole("Spine", KomaEngine::Rig::Laterality::Center, S1);
        AddRole("Head",  KomaEngine::Rig::Laterality::Center, S2 + "/Bip001 Neck/Bip001 Head");
        AddRole("RootPelvis", KomaEngine::Rig::Laterality::Center, P);

        smDemo.solver.ResetAll(smDemo.groups, smDemo.bindLocals, smDemo.nodeNames, smDemo.nodeParents, smDemo.state);
        smDemo.secondaryEnabled = true;
        smDemo.primaryPlaying = true;
        smDemo.mode = 3;
        smDemo.phase = 0.0f;

        // Disable anticipation ownership of skinning when demo is active
        anticipationReady = false;
        anticipationEnabled = false;

        if (!hierOk) {
            Logger::Warning("[08-173B] hierarchy mismatch; demo disabled");
            smDemo.active = false;
        } else {
            Logger::Info("[08-173B] Secondary Motion demo ACTIVE (KOMA_YANAGI_SECONDARY_MOTION_DEMO=1)");
            Logger::Info("[08-173B] Controls: 1 neutral, 2 primary no secondary, 3 primary+secondary, 4 stop primary (settle), 5 reset+replay, 6 secondary OFF compare, R reset, ESC quit");
            smSetWindowStatus("ready");
            smApplyFrame(0.0f);
        }
    }
    // ================= END TEMP 08-173B =================

    // ================= 08-177 Anatomical Variant Runtime Demo =================
    // Activation: KOMA_ANATOMICAL_VARIANT_DEMO=1 (default OFF; no behavior change otherwise)
    // Loads the pre-computed anatomical reconstruction variants (A/B/C) of the Yanagi motion and
    // applies them through the standard retargeting pipeline:
    //   BuildSemanticPoseFromPositions -> SemanticPose -> ApplySemanticPoseToRig -> BuildSkinningData
    // H4 fix (08-177N): the PARENT GLOBAL rotation used for child roles comes from the ANIMATED
    // parent (computed this frame), never from the bind pose.
    const bool anatomicalVariantDemo177Active = []() {
        const char* v = std::getenv("KOMA_ANATOMICAL_VARIANT_DEMO");
        return v && std::string(v) == "1";
    }();

    // Swap L/R semantic mappings experimental mode:
    //   Semantic Left  -> physical right bone (R_*)
    //   Semantic Right -> physical left bone  (L_*)
    // Intended to compensate the Yanagi FBX bind-pose L/R name inversion (bone names L_*/R_*
    // are placed on opposite physical sides; see 08-177_Left_Right_Retargeting_Audit).
    const bool avd177SwapLR = []() {
        const char* v = std::getenv("KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR");
        return v && std::string(v) == "1";
    }();

    struct AnatomicalVariantDemo177
    {
        enum : std::size_t { NumRoles = 8, NumJoints = 12 }; // NumJoints: L/R Arm/Leg anchor/mid/end

        bool active = false;
        bool paused = false;
        float timeSec = 0.0f;
        float speed = 1.0f;
        int variantIndex = 0; // 0=A, 1=B, 2=C
        double logAccum = 0.0;

        struct VariantData
        {
            std::vector<glm::vec3> joints[NumJoints];
            int frameCount = 0;
        };
        VariantData variants[3];

        std::shared_ptr<const Model> model;
        ModelRenderer* renderer = nullptr;
        KomaEngine::ReferencePose refPose;
        KomaEngine::Rig::SkeletonProfile profile{"YanagiAnatomicalVariant177"};

        std::vector<std::string> nodePaths;
        std::vector<std::size_t> nodeParents;
        std::vector<glm::mat4>   bindLocals;
        std::vector<glm::mat4>   bindGlobals;

        std::array<bool, NumRoles> hasPrevDelta{};
        std::array<glm::quat, NumRoles> prevDelta{};
    } avd177;

    struct AnatomicalVariantSlot
    {
        KomaEngine::Rig::SemanticRoleKey key;
        std::size_t node = static_cast<std::size_t>(-1);
        std::size_t child = static_cast<std::size_t>(-1);
        std::size_t secondary = static_cast<std::size_t>(-1);
        std::size_t obsJoint = 0;
        std::size_t obsChildJoint = 0;
        std::size_t obsSecondaryJoint = static_cast<std::size_t>(-1);
        int pass = 0; // 0 = shoulders/hips (parents not animated), 1 = elbows/knees (animated parents)
    };
    std::vector<AnatomicalVariantSlot> avd177Slots;

    const std::string avd177PelvisPath = "RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis";
    const std::string avd177Spine2Path = avd177PelvisPath + "/Bip001 Spine/Bip001 Spine1/Bip001 Spine2";
    const std::string avd177LClavPath = avd177Spine2Path + "/Bip001 L Clavicle";
    const std::string avd177RClavPath = avd177Spine2Path + "/Bip001 R Clavicle";
    const std::string avd177LUpperArmPath = avd177LClavPath + "/Bip001 L UpperArm";
    const std::string avd177LForearmPath = avd177LUpperArmPath + "/Bip001 L Forearm";
    const std::string avd177LHandPath = avd177LForearmPath + "/Bip001 L Hand";
    const std::string avd177RUpperArmPath = avd177RClavPath + "/Bip001 R UpperArm";
    const std::string avd177RForearmPath = avd177RUpperArmPath + "/Bip001 R Forearm";
    const std::string avd177RHandPath = avd177RForearmPath + "/Bip001 R Hand";
    const std::string avd177LThighPath = avd177PelvisPath + "/Bip001 L Thigh";
    const std::string avd177LCalfPath = avd177LThighPath + "/Bip001 L Calf";
    const std::string avd177LFootPath = avd177LCalfPath + "/Bip001 L Foot";
    const std::string avd177RThighPath = avd177PelvisPath + "/Bip001 R Thigh";
    const std::string avd177RCalfPath = avd177RThighPath + "/Bip001 R Calf";
    const std::string avd177RFootPath = avd177RCalfPath + "/Bip001 R Foot";

    auto avd177FindNode = [&](const std::string& path) -> std::size_t {
        for (std::size_t i = 0; i < avd177.nodePaths.size(); ++i)
            if (avd177.nodePaths[i] == path) return i;
        return static_cast<std::size_t>(-1);
    };

    auto avd177RotationOf = [&](const glm::mat4& m, glm::quat& outRot) -> bool {
        glm::vec3 t, s;
        if (!KomaEngine::ReferencePose::DecomposeLocalTransformTRS(m, t, outRot, s)) return false;
        outRot = glm::normalize(outRot);
        return true;
    };

    // Sample a joint position at time t (seconds) with linear interpolation between frames.
    auto avd177SampleJoint = [&](std::size_t variant, std::size_t jointIndex, float t, glm::vec3& out) -> bool {
        if (variant >= 3 || jointIndex >= AnatomicalVariantDemo177::NumJoints) return false;
        const auto& vd = avd177.variants[variant];
        if (vd.frameCount <= 1 || vd.joints[jointIndex].size() != static_cast<std::size_t>(vd.frameCount)) return false;
        const float duration = 6.439773106439773f; // NPZ metadata (194 frames @ ~30 fps)
        float f = (t / duration) * static_cast<float>(vd.frameCount - 1);
        if (!(f >= 0.0f)) f = 0.0f;
        const float maxF = static_cast<float>(vd.frameCount - 1);
        if (f > maxF) f = maxF;
        const std::size_t i0 = static_cast<std::size_t>(std::floor(f));
        const std::size_t i1 = (i0 + 1 < static_cast<std::size_t>(vd.frameCount)) ? (i0 + 1) : i0;
        const float a = f - static_cast<float>(i0);
        const glm::vec3& a_ = vd.joints[jointIndex][i0];
        const glm::vec3& b_ = vd.joints[jointIndex][i1];
        out.x = a_.x + (b_.x - a_.x) * a;
        out.y = a_.y + (b_.y - a_.y) * a;
        out.z = a_.z + (b_.z - a_.z) * a;
        return true;
    };

    auto avd177Init = [&]() -> bool {
        avd177.active = false;
        avd177.model = characterModel;
        avd177.renderer = &characterRenderer;
        if (!avd177.model || !avd177.renderer) {
            Logger::Error("[08-177] model/renderer unavailable");
            return false;
        }

        // Resolve data files by walking up from CWD (binary may run from build/ or repo root).
        auto resolvePath = [](const char* rel) -> std::string {
            std::error_code ec;
            std::filesystem::path cur = std::filesystem::current_path(ec);
            if (ec) return rel;
            for (int i = 0; i < 10; ++i) {
                std::filesystem::path cand = cur / rel;
                if (std::filesystem::exists(cand, ec)) return cand.string();
                std::filesystem::path parent = cur.parent_path();
                if (parent == cur) break;
                cur = parent;
            }
            return rel;
        };
        auto loadVariant = [&](std::size_t variant, const char* rel) -> bool {
            const std::string p = resolvePath(rel);
            std::ifstream f(p, std::ios::binary);
            if (!f) { Logger::Error("[08-177] variant binary not found: " + p); return false; }
            std::int32_t fc = 0;
            f.read(reinterpret_cast<char*>(&fc), sizeof(fc));
            if (!f || fc <= 0 || fc > 4096) { Logger::Error("[08-177] invalid frameCount in " + p); return false; }
            auto& vd = avd177.variants[variant];
            vd.frameCount = fc;
            for (std::size_t j = 0; j < AnatomicalVariantDemo177::NumJoints; ++j) {
                vd.joints[j].resize(static_cast<std::size_t>(fc));
                f.read(reinterpret_cast<char*>(vd.joints[j].data()),
                       static_cast<std::streamsize>(fc) * 3 * static_cast<std::streamsize>(sizeof(float)));
                if (!f) { Logger::Error("[08-177] truncated joint array " + std::to_string(j) + " in " + p); return false; }
            }
            for (std::size_t j = 0; j < AnatomicalVariantDemo177::NumJoints; ++j)
                for (const auto& v : vd.joints[j])
                    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) {
                        Logger::Error("[08-177] non-finite joint coordinate in " + p);
                        return false;
                    }
            Logger::Info("[08-177] loaded " + p + " (frames=" + std::to_string(fc) + ")");
            return true;
        };
        bool ok = loadVariant(0, "Docs/Diagnostics/08-177_Anatomical_Reconstruction/variant_a.bin");
        ok = loadVariant(1, "Docs/Diagnostics/08-177_Anatomical_Reconstruction/variant_b.bin") && ok;
        ok = loadVariant(2, "Docs/Diagnostics/08-177_Anatomical_Reconstruction/variant_c.bin") && ok;
        if (!ok) return false;
        if (avd177.variants[0].frameCount != avd177.variants[1].frameCount ||
            avd177.variants[1].frameCount != avd177.variants[2].frameCount) {
            Logger::Error("[08-177] variant frame counts differ");
            return false;
        }

        // Effective bone destinations per semantic laterality.
        // Normal mode:  Semantic Left  -> L_* bone, Semantic Right -> R_* bone.
        // Swapped mode: Semantic Left  -> R_* bone (physical left side), Semantic Right -> L_* bone (physical right side).
        // This compensates the Yanagi FBX bind-pose L/R name inversion.
        // Observed BIN joints stay tied to the semantic side (Left -> L_Arm/L_Leg data), only the
        // destination bone changes; obsJoint indices are therefore unchanged.
        const std::string effLUpperArm = avd177SwapLR ? avd177RUpperArmPath : avd177LUpperArmPath;
        const std::string effRUpperArm = avd177SwapLR ? avd177LUpperArmPath : avd177RUpperArmPath;
        const std::string effLForearm  = avd177SwapLR ? avd177RForearmPath : avd177LForearmPath;
        const std::string effRForearm  = avd177SwapLR ? avd177LForearmPath : avd177RForearmPath;
        const std::string effLHand     = avd177SwapLR ? avd177RHandPath : avd177LHandPath;
        const std::string effRHand     = avd177SwapLR ? avd177LHandPath : avd177RHandPath;
        const std::string effLThigh    = avd177SwapLR ? avd177RThighPath : avd177LThighPath;
        const std::string effLCalf     = avd177SwapLR ? avd177RCalfPath : avd177LCalfPath;
        const std::string effLFoot     = avd177SwapLR ? avd177RFootPath : avd177LFootPath;
        const std::string effRThigh    = avd177SwapLR ? avd177LThighPath : avd177RThighPath;
        const std::string effRCalf     = avd177SwapLR ? avd177LCalfPath : avd177RCalfPath;
        const std::string effRFoot     = avd177SwapLR ? avd177LFootPath : avd177RFootPath;

        // Semantic profile for the 8 driven roles (Yanagi hierarchy).
        auto addBone = [&](const std::string& p) {
            avd177.profile.AddBoneRef(KomaEngine::Rig::BoneRef::FromPathString(p));
        };
        addBone(avd177LUpperArmPath); addBone(avd177LForearmPath); addBone(avd177LHandPath);
        addBone(avd177RUpperArmPath); addBone(avd177RForearmPath); addBone(avd177RHandPath);
        addBone(avd177LThighPath);    addBone(avd177LCalfPath);    addBone(avd177LFootPath);
        addBone(avd177RThighPath);    addBone(avd177RCalfPath);    addBone(avd177RFootPath);
        auto addAssoc = [&](const char* role, KomaEngine::Rig::Laterality lat, const std::string& p) {
            avd177.profile.AddSemanticAssociation(KomaEngine::Rig::SemanticRole(role), lat,
                                                  KomaEngine::Rig::BoneRef::FromPathString(p));
        };
        addAssoc("Shoulder", KomaEngine::Rig::Laterality::Left,  effLUpperArm);
        addAssoc("Shoulder", KomaEngine::Rig::Laterality::Right, effRUpperArm);
        addAssoc("Elbow",    KomaEngine::Rig::Laterality::Left,  effLForearm);
        addAssoc("Elbow",    KomaEngine::Rig::Laterality::Right, effRForearm);
        addAssoc("Hip",      KomaEngine::Rig::Laterality::Left,  effLThigh);
        addAssoc("Hip",      KomaEngine::Rig::Laterality::Right, effRThigh);
        addAssoc("Knee",     KomaEngine::Rig::Laterality::Left,  effLCalf);
        addAssoc("Knee",     KomaEngine::Rig::Laterality::Right, effRCalf);

        auto refOpt = KomaEngine::ReferencePose::CaptureBindPose(*avd177.model);
        if (!refOpt || !refOpt->IsValid()) {
            Logger::Error("[08-177] ReferencePose::CaptureBindPose failed");
            return false;
        }
        avd177.refPose = *refOpt;

        // Flatten hierarchy (DFS, same order as Model::NodeTable).
        avd177.nodePaths.clear(); avd177.nodeParents.clear(); avd177.bindLocals.clear(); avd177.bindGlobals.clear();
        auto walk = [&](auto&& self, const ModelNode& node, std::size_t parent, const std::string& prefix) -> void {
            const std::string path = prefix.empty() ? node.Name : prefix + "/" + node.Name;
            const std::size_t idx = avd177.nodePaths.size();
            avd177.nodePaths.push_back(path);
            avd177.nodeParents.push_back(parent);
            avd177.bindLocals.push_back(node.LocalTransform);
            avd177.bindGlobals.push_back(parent == static_cast<std::size_t>(-1)
                ? node.LocalTransform
                : avd177.bindGlobals[parent] * node.LocalTransform);
            for (const auto& child : node.Children) self(self, child, idx, path);
        };
        walk(walk, avd177.model->RootNode, static_cast<std::size_t>(-1), std::string());
        if (avd177.bindGlobals.size() != avd177.model->NodeTable.size()) {
            Logger::Error("[08-177] node hierarchy size mismatch vs NodeTable");
            return false;
        }

        // Role slot table. Joint indices: 0..5 arm chains (L then R: anchor/mid/end), 6..11 leg chains.
        avd177Slots.clear();
        auto addSlot = [&](const char* role, KomaEngine::Rig::Laterality lat,
                           const std::string& nodePath, const std::string& childPath, const std::string& secondaryPath,
                           std::size_t obsJoint, std::size_t obsChildJoint, std::size_t obsSecondaryJoint, int pass) {
            AnatomicalVariantSlot slot;
            slot.key = KomaEngine::Rig::SemanticRoleKey(KomaEngine::Rig::SemanticRole(role), lat, std::nullopt);
            slot.node = avd177FindNode(nodePath);
            slot.child = avd177FindNode(childPath);
            slot.secondary = secondaryPath.empty() ? static_cast<std::size_t>(-1) : avd177FindNode(secondaryPath);
            slot.obsJoint = obsJoint;
            slot.obsChildJoint = obsChildJoint;
            slot.obsSecondaryJoint = obsSecondaryJoint;
            slot.pass = pass;
            avd177Slots.push_back(slot);
        };
        const std::size_t npos = static_cast<std::size_t>(-1);
        addSlot("Shoulder", KomaEngine::Rig::Laterality::Left,  effLUpperArm, effLForearm, effLHand, 0, 1, 2,  0);
        addSlot("Shoulder", KomaEngine::Rig::Laterality::Right, effRUpperArm, effRForearm, effRHand, 3, 4, 5,  0);
        addSlot("Hip",      KomaEngine::Rig::Laterality::Left,  effLThigh,    effLCalf,    effLFoot, 6, 7, 8,  0);
        addSlot("Hip",      KomaEngine::Rig::Laterality::Right, effRThigh,    effRCalf,    effRFoot, 9, 10, 11, 0);
        addSlot("Elbow",    KomaEngine::Rig::Laterality::Left,  effLForearm,  effLHand,    "",               1, 2, npos, 1);
        addSlot("Elbow",    KomaEngine::Rig::Laterality::Right, effRForearm,  effRHand,    "",               4, 5, npos, 1);
        addSlot("Knee",     KomaEngine::Rig::Laterality::Left,  effLCalf,     effLFoot,    "",               7, 8, npos, 1);
        addSlot("Knee",     KomaEngine::Rig::Laterality::Right, effRCalf,     effRFoot,    "",              10, 11, npos, 1);
        for (std::size_t i = 0; i < avd177Slots.size(); ++i) {
            const auto& s = avd177Slots[i];
            if (s.node == npos || s.child == npos) {
                Logger::Error("[08-177] failed to resolve node path for role index " + std::to_string(i));
                return false;
            }
            if (s.secondary == npos && s.obsSecondaryJoint != npos) {
                // Secondary is optional (twist estimation only); log and continue without it.
                Logger::Warning("[08-177] secondary node not resolved for role index " + std::to_string(i) + " (twist will be preserved)");
            }
        }

        avd177.hasPrevDelta.fill(false);
        avd177.prevDelta.fill(glm::quat(1, 0, 0, 0));
        avd177.timeSec = 0.0f;
        avd177.variantIndex = 0;
        avd177.paused = false;
        avd177.logAccum = 0.0;
        avd177.active = true;
        Logger::Info("[08-177] Anatomical variant demo ACTIVE (KOMA_ANATOMICAL_VARIANT_DEMO=1)");
        Logger::Info("[08-177] Controls: 1=Variant A, 2=Variant B, 3=Variant C, SPACE=pause/resume, R=reset");
        Logger::Info(std::string("[08-177] L/R mapping: ") + (avd177SwapLR ? "SWAPPED (Left->R_*, Right->L_*)" : "NORMAL (Left->L_*, Right->R_*)"));
        return true;
    };
    auto avd177ApplyFrame = [&](float dt) {
        if (!avd177.active || !avd177.model || !avd177.renderer || avd177Slots.empty()) return;

        const float duration = 6.439773106439773f; // nominal clip duration (s)
        if (!avd177.paused) {
            avd177.timeSec += dt * avd177.speed;
            while (avd177.timeSec >= duration) avd177.timeSec -= duration;
            if (avd177.timeSec < 0.0f) avd177.timeSec = 0.0f;
        }
        const float t = avd177.timeSec;
        const std::size_t V = static_cast<std::size_t>(avd177.variantIndex);

        std::vector<glm::mat4> animatedGlobals = avd177.bindGlobals;
        std::array<glm::quat, AnatomicalVariantDemo177::NumRoles> smoothedDelta{};
        std::array<char, AnatomicalVariantDemo177::NumRoles> slotOk{};

        auto smoothDelta = [&](std::size_t slot, const glm::quat& in) -> glm::quat {
            glm::quat d = glm::normalize(in);
            if (avd177.hasPrevDelta[slot]) {
                glm::quat p = glm::normalize(avd177.prevDelta[slot]);
                if (glm::dot(p, d) < 0.0f) d = -d; // sign continuity
                d = glm::normalize(glm::slerp(p, d, 0.5f)); // conservative SLERP (r1, alpha = 0.5)
            }
            return d;
        };

        auto makeInput = [&](const AnatomicalVariantSlot& slot) {
            KomaEngine::Animation::PositionRetargetRoleInput in;
            in.Role = slot.key;

            glm::vec3 obs{}, obsChild{}, obsSec{};
            in.HasObservedPosition = avd177SampleJoint(V, slot.obsJoint, t, obs);
            in.ObservedPosition = obs;
            in.HasObservedChildPosition = avd177SampleJoint(V, slot.obsChildJoint, t, obsChild);
            in.ObservedChildPosition = obsChild;
            if (slot.obsSecondaryJoint != std::size_t(-1)) {
                in.HasObservedSecondaryPosition = avd177SampleJoint(V, slot.obsSecondaryJoint, t, obsSec);
                in.ObservedSecondaryPosition = obsSec;
            }

            in.HasReferencePosition = true;
            in.ReferencePosition = glm::vec3(avd177.bindGlobals[slot.node][3]);
            in.HasReferenceChildPosition = true;
            in.ReferenceChildPosition = glm::vec3(avd177.bindGlobals[slot.child][3]);
            if (slot.secondary != std::size_t(-1)) {
                in.HasReferenceSecondaryPosition = true;
                in.ReferenceSecondaryPosition = glm::vec3(avd177.bindGlobals[slot.secondary][3]);
            }

            glm::quat rr{1, 0, 0, 0}, rl{1, 0, 0, 0};
            if (avd177RotationOf(avd177.bindGlobals[slot.node], rr)) { in.HasTargetReferenceGlobalRotation = true; in.TargetReferenceGlobalRotation = rr; }
            if (avd177RotationOf(avd177.bindLocals[slot.node], rl))   { in.HasTargetReferenceLocalRotation = true;  in.TargetReferenceLocalRotation = rl;  }

            // Parent GLOBAL rotation: bind parent for pass 0, ANIMATED parent for pass 1 (H4 fix).
            const std::size_t pIdx = avd177.nodeParents[slot.node];
            glm::quat pq{1, 0, 0, 0};
            if (pIdx != std::size_t(-1) && pIdx < animatedGlobals.size()) {
                avd177RotationOf(animatedGlobals[pIdx], pq);
            }
            in.ParentPoseGlobalRotation = pq;
            in.HasParentPoseGlobalRotation = true;
            return in;
        };

        auto runPass = [&](int pass) {
            std::vector<KomaEngine::Animation::PositionRetargetRoleInput> inputs;
            std::vector<std::size_t> indices;
            for (std::size_t i = 0; i < avd177Slots.size(); ++i) {
                if (avd177Slots[i].pass != pass) continue;
                inputs.push_back(makeInput(avd177Slots[i]));
                indices.push_back(i);
            }
            auto result = KomaEngine::Animation::BuildSemanticPoseFromPositions(inputs);
            std::size_t nonOk = 0;
            for (const auto& d : result.Diagnostics)
                if (d.Status != KomaEngine::Animation::PositionRetargetStatus::Ok) ++nonOk;
            for (std::size_t k = 0; k < indices.size(); ++k) {
                const std::size_t i = indices[k];
                const auto& out = result.Roles[k];
                if (!out.HasLocalDelta) continue;
                const glm::quat d = smoothDelta(i, out.LocalDelta);
                smoothedDelta[i] = d;
                slotOk[i] = 1;
                // Propagate the animated ancestor so pass-1 children read the animated parent global (H4).
                if (pass == 0) {
                    const std::size_t nodeIdx = avd177Slots[i].node;
                    const std::size_t pIdx = avd177.nodeParents[nodeIdx];
                    const glm::mat4 parentG = (pIdx == std::size_t(-1)) ? glm::mat4(1.0f) : animatedGlobals[pIdx];
                    glm::vec3 t3{0.0f}, s3{1.0f}; glm::quat r3{1, 0, 0, 0};
                    if (KomaEngine::ReferencePose::DecomposeLocalTransformTRS(avd177.bindLocals[nodeIdx], t3, r3, s3)) {
                        const glm::mat4 local = glm::translate(glm::mat4(1.0f), t3)
                            * glm::mat4_cast(glm::normalize(r3 * d))
                            * glm::scale(glm::mat4(1.0f), s3);
                        animatedGlobals[nodeIdx] = parentG * local;
                    }
                }
            }
            return nonOk;
        };

        const std::size_t nonOk0 = runPass(0);
        const std::size_t nonOk1 = runPass(1);

        // Commit smoothed deltas into history.
        for (std::size_t i = 0; i < avd177Slots.size(); ++i) {
            if (slotOk[i]) {
                avd177.prevDelta[i] = smoothedDelta[i];
                avd177.hasPrevDelta[i] = true;
            }
        }

        // Final pose: reference-relative local deltas; applier reuses the bind ReferencePose.
        KomaEngine::Animation::SemanticPose pose;
        std::size_t requested = 0;
        for (std::size_t i = 0; i < avd177Slots.size(); ++i) {
            if (!slotOk[i]) continue;
            pose.SetRotation(avd177Slots[i].key, smoothedDelta[i]);
            ++requested;
        }

        auto applyRes = KomaEngine::Animation::ApplySemanticPoseToRig(
            avd177.profile, avd177.refPose, *avd177.model, pose);
        if (!applyRes.Ok) {
            Logger::Warning("[08-177] ApplySemanticPoseToRig failed");
            return;
        }
        const SkinningBuildResult skin = BuildSkinningData(*avd177.model, applyRes.Pose.LocalTransforms);
        if (!avd177.renderer->UpdateSkinningData(skin)) {
            Logger::Warning("[08-177] UpdateSkinningData failed");
        }

        avd177.logAccum += static_cast<double>(dt);
        if (avd177.logAccum >= 2.0) {
            avd177.logAccum = 0.0;
            const char* vn = avd177.variantIndex == 0 ? "A" : (avd177.variantIndex == 1 ? "B" : "C");
            Logger::Info(std::string("[08-177] variant=") + vn +
                         " t=" + std::to_string(t) +
                         " applied=" + std::to_string(applyRes.AppliedRotationCount) + "/" + std::to_string(avd177Slots.size()) +
                         " diagNonOk=" + std::to_string(nonOk0 + nonOk1));
        }
    };

    if (anatomicalVariantDemo177Active && !avd177.active) {
        avd177Init();
    }

    Input input(window.GetHandle());
    CameraController cameraController(camera, input, window);

    // --- 08-148 Motion inspection (minimal, env-driven) ---
    bool motionInspectActive = false;
    std::shared_ptr<KomaEngine::Animation::MotionClip> motionInspectSource;
    KomaEngine::Animation::MotionClip motionInspectEdited;
    KomaEngine::MotionIO::MotionEditLayer motionInspectLayer;
    DebugLineRenderer motionInspectLines;
    bool motionInspectLinesReady = motionInspectLines.Initialize();
    std::size_t motionInspectFrame = 0;
    bool motionInspectPlay = false;
    double motionInspectAccum = 0.0;
    std::size_t motionInspectTrimStart = 0;
    std::size_t motionInspectTrimEnd = 0;
    std::string motionInspectSourcePath;
    std::string motionInspectSourceHashBefore;
    bool motionInspectHasEdits = false;
    auto motionInspectReloadEdited = [&]() {
        if (!motionInspectSource) return;
        motionInspectLayer.Source = motionInspectSource;
        auto ar = KomaEngine::MotionIO::ApplyMotionEditLayer(motionInspectLayer, {});
        if (ar.Ok()) {
            motionInspectEdited = ar.Value.Clip;
            motionInspectHasEdits = true;
            if (motionInspectFrame >= motionInspectEdited.Frames.size()) motionInspectFrame = motionInspectEdited.Frames.empty() ? 0 : motionInspectEdited.Frames.size()-1;
            Logger::Info("08-148: edit applied, frames=" + std::to_string(motionInspectEdited.Frames.size()));
        } else {
            Logger::Error("08-148: edit apply failed: " + ar.Error.Message);
        }
    };
    if (const char* inspectPath = std::getenv("KOMA_MOTION_INSPECT_FILE")) {
        motionInspectSourcePath = inspectPath;
        motionInspectSourceHashBefore = KomaEngine::MotionIO::ComputeSha256File(motionInspectSourcePath);
        Logger::Info("08-148: source hash before=" + motionInspectSourceHashBefore);
        std::filesystem::path pth(motionInspectSourcePath);
        std::string ext = pth.extension().string();
        for (auto& ch: ext) ch = (char)std::tolower((unsigned char)ch);
        if (ext == ".bvh") {
            KomaEngine::MotionIO::BvhImportOptions opt;
            opt.ImportRootMotion = true;
            auto br = KomaEngine::MotionIO::ImportBvhFile(motionInspectSourcePath, opt);
            if (br.Ok()) {
                motionInspectSource = std::make_shared<KomaEngine::Animation::MotionClip>(br.Value.Clip);
                motionInspectEdited = *motionInspectSource;
                motionInspectLayer.Source = motionInspectSource;
                motionInspectLayer.SourcePath = motionInspectSourcePath;
                motionInspectLayer.SourceSha256 = motionInspectSourceHashBefore;
                motionInspectTrimEnd = motionInspectSource->Frames.empty() ? 0 : motionInspectSource->Frames.size()-1;
                motionInspectActive = true;
                Logger::Info("08-148: loaded BVH clip frames=" + std::to_string(motionInspectSource->Frames.size()));
            } else {
                Logger::Error("08-148: BVH import failed: " + br.Error.Message);
            }
        } else {
            Logger::Warning("08-148: unsupported inspect file extension for minimal App path: " + ext);
        }
    }
    // --- end 08-148 init ---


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

        // TEMP 08-173B demo keys (direct GLFW, env-gated)
        if (smDemo.active)
        {
            auto kdown = [&](int k){ return glfwGetKey(window.GetHandle(), k) == GLFW_PRESS; };
            static bool p1=false,p2=false,p3=false,p4=false,p5=false,p6=false,pR=false;
            bool n1=kdown(GLFW_KEY_1), n2=kdown(GLFW_KEY_2), n3=kdown(GLFW_KEY_3), n4=kdown(GLFW_KEY_4), n5=kdown(GLFW_KEY_5), n6=kdown(GLFW_KEY_6), nR=kdown(GLFW_KEY_R);
            bool changed = false;
            if (n1 && !p1) { smDemo.mode = 1; smDemo.primaryPlaying = false; smDemo.phase = 0.0f; smDemo.secondaryEnabled = true; smDemo.solver.ResetAll(smDemo.groups, smDemo.bindLocals, smDemo.nodeNames, smDemo.nodeParents, smDemo.state); changed = true; Logger::Info("[08-173B] Mode 1: neutral"); }
            if (n2 && !p2) { smDemo.mode = 2; smDemo.primaryPlaying = true; smDemo.secondaryEnabled = false; smDemo.solver.ResetAll(smDemo.groups, smDemo.bindLocals, smDemo.nodeNames, smDemo.nodeParents, smDemo.state); changed = true; Logger::Info("[08-173B] Mode 2: primary motion, SECONDARY OFF"); }
            if (n3 && !p3) { smDemo.mode = 3; smDemo.primaryPlaying = true; smDemo.secondaryEnabled = true; smDemo.solver.ResetAll(smDemo.groups, smDemo.bindLocals, smDemo.nodeNames, smDemo.nodeParents, smDemo.state); changed = true; Logger::Info("[08-173B] Mode 3: primary motion, SECONDARY ON"); }
            if (n4 && !p4) { smDemo.mode = 4; smDemo.primaryPlaying = false; smDemo.secondaryEnabled = true; /* keep state for settling */ changed = true; Logger::Info("[08-173B] Mode 4: primary stopped, observe settling (secondary ON)"); }
            if (n5 && !p5) { smDemo.mode = 5; smDemo.primaryPlaying = true; smDemo.secondaryEnabled = true; smDemo.phase = 0.0f; smDemo.solver.ResetAll(smDemo.groups, smDemo.bindLocals, smDemo.nodeNames, smDemo.nodeParents, smDemo.state); changed = true; Logger::Info("[08-173B] Mode 5: reset state + replay"); }
            if (n6 && !p6) { smDemo.mode = 6; smDemo.primaryPlaying = true; smDemo.secondaryEnabled = false; changed = true; Logger::Info("[08-173B] Mode 6: SECONDARY OFF compare (same primary)"); }
            if (nR && !pR) { smDemo.phase = 0.0f; smDemo.primaryPlaying = true; smDemo.secondaryEnabled = true; smDemo.mode = 3; smDemo.solver.ResetAll(smDemo.groups, smDemo.bindLocals, smDemo.nodeNames, smDemo.nodeParents, smDemo.state); changed = true; Logger::Info("[08-173B] Reset demo"); }
            p1=n1;p2=n2;p3=n3;p4=n4;p5=n5;p6=n6;pR=nR;
            if (changed) smSetWindowStatus("key");
        }
        // 08-177 anatomical variant demo keys
        if (anatomicalVariantDemo177Active && avd177.active) {
            static bool kVariant1 = false, kVariant2 = false, kVariant3 = false, kSpace = false, kReset = false;
            const bool v1 = glfwGetKey(window.GetHandle(), GLFW_KEY_1) == GLFW_PRESS;
            const bool v2 = glfwGetKey(window.GetHandle(), GLFW_KEY_2) == GLFW_PRESS;
            const bool v3 = glfwGetKey(window.GetHandle(), GLFW_KEY_3) == GLFW_PRESS;
            const bool vSpace = glfwGetKey(window.GetHandle(), GLFW_KEY_SPACE) == GLFW_PRESS;
            const bool vReset = glfwGetKey(window.GetHandle(), GLFW_KEY_R) == GLFW_PRESS;
            auto onSwitch = [&](int idx) {
                avd177.variantIndex = idx;
                avd177.timeSec = 0.0f;
                avd177.hasPrevDelta.fill(false);
                avd177.logAccum = 0.0;
                Logger::Info(std::string("[08-177] Variant ") + (idx == 0 ? "A (Reference)" : (idx == 1 ? "B (Anatomical)" : "C (Stabilized)")));
            };
            if (v1 && !kVariant1) onSwitch(0);
            if (v2 && !kVariant2) onSwitch(1);
            if (v3 && !kVariant3) onSwitch(2);
            if (vSpace && !kSpace) {
                avd177.paused = !avd177.paused;
                Logger::Info(std::string("[08-177] ") + (avd177.paused ? "PAUSED" : "PLAYING"));
            }
            if (vReset && !kReset) {
                avd177.timeSec = 0.0f;
                avd177.hasPrevDelta.fill(false);
                Logger::Info("[08-177] reset to frame 0");
            }
            kVariant1 = v1; kVariant2 = v2; kVariant3 = v3; kSpace = vSpace; kReset = vReset;
        }

        prevF5 = nowF5;        prevF6 = nowF6;
        prevF7 = nowF7;
        prevF9 = nowF9;

        static bool prevF10 = false;
        static bool prevF11 = false;
        static bool prevF12 = false;
        static bool prevG = false;
        static bool prevH = false;
        static bool prevJ = false;
        static bool prevK = false;
        static bool prevLKey = false;
        static bool prevN = false;
        static bool prevM = false;
        const bool nowF10 = input.IsKeyPressed(Key::F10);
        const bool nowF11 = input.IsKeyPressed(Key::F11);
        const bool nowF12 = input.IsKeyPressed(Key::F12);
        const bool nowG = input.IsKeyPressed(Key::G);
        const bool nowH = input.IsKeyPressed(Key::H);
        const bool nowJ = input.IsKeyPressed(Key::J);
        const bool nowK = input.IsKeyPressed(Key::K);
        const bool nowLKey = input.IsKeyPressed(Key::L);
        const bool nowN = input.IsKeyPressed(Key::N);
        const bool nowM = input.IsKeyPressed(Key::M);
        if (nowF10 && !prevF10)
        {
            if (boneInspector.CycleSelection(-1))
            {
                logSelectedBone();
                rebuildSelectionLines();
                refreshAffectedSkinnedMeshes();
                applySkinWeightDebug();
                if (skinWeightDebugEnabled) logSkinWeightDebugState();
            }
        }
        if (nowF11 && !prevF11)
        {
            if (boneInspector.CycleSelection(1))
            {
                logSelectedBone();
                rebuildSelectionLines();
                refreshAffectedSkinnedMeshes();
                applySkinWeightDebug();
                if (skinWeightDebugEnabled) logSkinWeightDebugState();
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
        if (nowJ && !prevJ)
        {
            skinWeightDebugEnabled = !skinWeightDebugEnabled;
            refreshAffectedSkinnedMeshes();
            applySkinWeightDebug();
            logSkinWeightDebugState();
        }
        if (nowK && !prevK)
        {
            if (!affectedSkinnedMeshes.empty())
            {
                if (selectedAffectedMeshCursor == 0)
                    selectedAffectedMeshCursor = affectedSkinnedMeshes.size() - 1;
                else
                    --selectedAffectedMeshCursor;
            }
            applySkinWeightDebug();
            if (skinWeightDebugEnabled) logSkinWeightDebugState();
        }
        if (nowLKey && !prevLKey)
        {
            if (!affectedSkinnedMeshes.empty())
                selectedAffectedMeshCursor = (selectedAffectedMeshCursor + 1) % affectedSkinnedMeshes.size();
            applySkinWeightDebug();
            if (skinWeightDebugEnabled) logSkinWeightDebugState();
        }
        auto applySkinDiagCase = [&](int dir) {
            if (skinDiagCases.empty()) {
                Logger::Info("SkinWeightDiagNav: no navigable diagnostic results (no >4 influences, no sum out of tolerance, no invalid data, no bones without real influences, no suspicious candidates)");
                return;
            }
            if (dir > 0) skinDiagCaseCursor = (skinDiagCaseCursor + 1) % skinDiagCases.size();
            else skinDiagCaseCursor = (skinDiagCaseCursor == 0) ? (skinDiagCases.size() - 1) : (skinDiagCaseCursor - 1);
            const SkinDiagNavCase& c = skinDiagCases[skinDiagCaseCursor];
            if (c.BoneIndex != KomaEngine::kInvalidModelNodeIndex)
                boneInspector.SelectBone(c.BoneIndex);
            skinWeightDebugEnabled = true;
            refreshAffectedSkinnedMeshes();
            // try to select the case mesh if it is in affected meshes; otherwise keep first affected
            if (c.HasVertex)
            {
                for (size_t i = 0; i < affectedSkinnedMeshes.size(); ++i)
                {
                    if (affectedSkinnedMeshes[i] == c.MeshIndex) { selectedAffectedMeshCursor = i; break; }
                }
            }
            applySkinWeightDebug();
            rebuildSelectionLines();
            std::string msg = "SkinWeightDiagNav: [" + std::to_string(skinDiagCaseCursor + 1) + "/" + std::to_string(skinDiagCases.size()) + "] type=" + c.Type;
            msg += " boneIndex=" + std::to_string(c.BoneIndex);
            if (!c.BoneName.empty()) msg += " bone='" + c.BoneName + "'";
            if (c.HasVertex) msg += " mesh=" + std::to_string(c.MeshIndex) + " vertex=" + std::to_string(c.VertexIndex);
            else msg += " NO_REAL_SKIN_INFLUENCES vertex=none mesh=none";
            if (c.HasBindings) msg += " bindingsPresent=yes meshesWithBindings=" + std::to_string(c.MeshesWithBindings) + " (binding!=real influence)";
            else if (!c.HasVertex) msg += " bindingsPresent=no";
            msg += " detail=" + c.Detail;
            Logger::Info(msg);
            logSkinWeightDebugState();
        };
        if (nowN && !prevN) applySkinDiagCase(1);
        if (nowM && !prevM) applySkinDiagCase(-1);
        prevF10 = nowF10;
        prevF11 = nowF11;
        prevF12 = nowF12;
        prevG = nowG;
        prevH = nowH;
        prevJ = nowJ;
        prevK = nowK;
        prevLKey = nowLKey;
        prevN = nowN;
        prevM = nowM;

        // 08-148 motion inspection controls (minimal)
        static bool prevI=false, prevP=false, prevR=false, prevT=false, prevY=false, prevU=false, prevLeft=false, prevRight=false;
        const bool nowI=input.IsKeyPressed(Key::I), nowP=input.IsKeyPressed(Key::P), nowR=input.IsKeyPressed(Key::R);
        const bool nowT=input.IsKeyPressed(Key::T), nowY=input.IsKeyPressed(Key::Y), nowU=input.IsKeyPressed(Key::U);
        const bool nowLeft=input.IsKeyPressed(Key::Left), nowRight=input.IsKeyPressed(Key::Right);
        if (nowI && !prevI) { motionInspectActive = !motionInspectActive; Logger::Info(std::string("08-148 inspect active=") + (motionInspectActive?"yes":"no")); }
        if (motionInspectActive && motionInspectSource) {
            if (nowP && !prevP) { motionInspectPlay = !motionInspectPlay; Logger::Info(std::string("08-148 play=")+(motionInspectPlay?"yes":"no")); }
            if (nowLeft && !prevLeft && motionInspectFrame>0) { --motionInspectFrame; motionInspectPlay=false; }
            if (nowRight && !prevRight && motionInspectFrame+1 < motionInspectEdited.Frames.size()) { ++motionInspectFrame; motionInspectPlay=false; }
            if (nowT && !prevT) { motionInspectTrimStart = motionInspectFrame; Logger::Info("08-148 trim start="+std::to_string(motionInspectTrimStart)); }
            if (nowY && !prevY) {
                motionInspectTrimEnd = motionInspectFrame;
                motionInspectLayer.Trim.Enabled = true;
                motionInspectLayer.Trim.StartFrame = std::min(motionInspectTrimStart, motionInspectTrimEnd);
                motionInspectLayer.Trim.EndFrameInclusive = std::max(motionInspectTrimStart, motionInspectTrimEnd);
                Logger::Info("08-148 trim end="+std::to_string(motionInspectTrimEnd));
                motionInspectReloadEdited();
            }
            if (nowU && !prevU) {
                motionInspectLayer.GlobalTransform.HasTranslation = true;
                motionInspectLayer.GlobalTransform.TranslationOffset += glm::vec3(0.1f, 0.0f, 0.0f);
                Logger::Info("08-148 offset.x += 0.1");
                motionInspectReloadEdited();
            }
            if (nowR && !prevR) {
                motionInspectLayer = {};
                motionInspectLayer.Source = motionInspectSource;
                motionInspectLayer.SourcePath = motionInspectSourcePath;
                motionInspectLayer.SourceSha256 = motionInspectSourceHashBefore;
                motionInspectEdited = *motionInspectSource;
                motionInspectFrame = 0; motionInspectPlay=false; motionInspectHasEdits=false;
                Logger::Info("08-148 edit layer reset");
            }
            if (motionInspectPlay && !motionInspectEdited.Frames.empty()) {
                motionInspectAccum += deltaTime;
                double frameDur = 1.0/30.0;
                if (motionInspectEdited.Frames.size() >= 2) frameDur = std::max(1e-4, motionInspectEdited.Frames[1].TimestampSeconds - motionInspectEdited.Frames[0].TimestampSeconds);
                while (motionInspectAccum >= frameDur) { motionInspectAccum -= frameDur; motionInspectFrame = (motionInspectFrame + 1) % motionInspectEdited.Frames.size(); }
            }
        }
        prevI=nowI; prevP=nowP; prevR=nowR; prevT=nowT; prevY=nowY; prevU=nowU; prevLeft=nowLeft; prevRight=nowRight;


        if (anticipationStateChanged)
        {
            rebuildAnticipation();
            logAnticipationState();
            anticipationStateChanged = false;
        }

        // TEMP 08-173B per-frame update
        if (smDemo.active)
        {
            if (smDemo.primaryPlaying) smDemo.phase += deltaTime;
            smApplyFrame(deltaTime);
            // update title periodically (every ~0.25s) to avoid spamming
            static float smTitleAccum = 0.0f;
            smTitleAccum += deltaTime;
            if (smTitleAccum > 0.25f) { smTitleAccum = 0.0f; smSetWindowStatus(nullptr); }
        }

        // 08-177 anatomical variant demo (per-frame)
        if (anatomicalVariantDemo177Active && avd177.active) {
            avd177ApplyFrame(deltaTime);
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

        if (skinWeightDebugEnabled && skinWeightLegendReady)
        {
            const BoneInspectorBoneInfo* selectedBone = boneInspector.GetSelectedBone();
            const std::size_t debugMeshIndex = getSelectedDebugMeshIndex();
            std::string status = getSkinWeightDebugStatus();
            if (status == "NO_BONE_SELECTED") status = "NO AFFECTED MESHES";
            std::size_t affectedVertices = 0;
            if (selectedBone != nullptr && debugMeshIndex != KomaEngine::kInvalidModelNodeIndex)
            {
                const auto q = boneInspector.GetSkinInfluencesForBone(debugMeshIndex, selectedBone->BoneIndex);
                if (q.IsValidQuery()) affectedVertices = q.Influences.size();
            }

            skinWeightLegendLines.Begin();
            const float panelX = 10.0f;
            const float panelY = 10.0f;
            const float panelW = 430.0f;
            const float panelH = 360.0f;
            AddFilledRect(skinWeightLegendLines, panelX, panelY, panelW, panelH, glm::vec3(0.05f, 0.05f, 0.06f));
            AddRectBorder(skinWeightLegendLines, panelX, panelY, panelW, panelH, glm::vec3(0.8f, 0.8f, 0.8f));

            float tx = panelX + 10.0f;
            float ty = panelY + 10.0f;
            const float s = 2.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, s, glm::vec3(1.0f, 1.0f, 1.0f), "SKIN WEIGHT VISUALIZATION");
            ty += 24.0f;

            // Gradient bar
            const float barX = tx;
            const float barY = ty;
            const float barW = 260.0f;
            const float barH = 18.0f;
            for (int i = 0; i < static_cast<int>(barW); ++i)
            {
                float t = static_cast<float>(i) / (barW - 1.0f);
                glm::vec3 c = KomaEngine::SkinWeightToHeatmapColor(t);
                skinWeightLegendLines.AddLine(glm::vec3(barX + i, barY, 0.0f), glm::vec3(barX + i, barY + barH, 0.0f), c);
            }
            AddRectBorder(skinWeightLegendLines, barX, barY, barW, barH, glm::vec3(1.0f, 1.0f, 1.0f));
            ty += 22.0f;
            AddDebugText(skinWeightLegendLines, barX, ty, 1.5f, glm::vec3(0.2f,0.4f,1.0f), "0.00");
            AddDebugText(skinWeightLegendLines, barX + barW * 0.25f - 12.0f, ty, 1.5f, glm::vec3(0.0f,1.0f,1.0f), "0.25");
            AddDebugText(skinWeightLegendLines, barX + barW * 0.5f - 12.0f, ty, 1.5f, glm::vec3(0.0f,1.0f,0.0f), "0.50");
            AddDebugText(skinWeightLegendLines, barX + barW * 0.75f - 12.0f, ty, 1.5f, glm::vec3(1.0f,1.0f,0.0f), "0.75");
            AddDebugText(skinWeightLegendLines, barX + barW - 30.0f, ty, 1.5f, glm::vec3(1.0f,0.2f,0.2f), "1.00");
            ty += 18.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.8f,0.8f,0.8f), "Azul=0 Cian=0.25 Verde=0.5 Amarillo=0.75 Rojo=1");
            ty += 18.0f;

            const std::string boneName = selectedBone ? selectedBone->Name : "(none)";
            const std::string boneIdx = selectedBone ? std::to_string(selectedBone->BoneIndex) : "none";
            const std::string meshStr = (debugMeshIndex == KomaEngine::kInvalidModelNodeIndex) ? "none" : std::to_string(debugMeshIndex);
            AddDebugText(skinWeightLegendLines, tx, ty, 1.8f, glm::vec3(1.0f,1.0f,1.0f), "Hueso: " + boneName + " [" + boneIdx + "]"); ty += 16.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.8f, glm::vec3(1.0f,1.0f,1.0f), "Malla: " + meshStr + "  Afectadas: " + std::to_string(affectedSkinnedMeshes.size())); ty += 16.0f;
            const SkinDiagNavCase* currentDiagCase = (!skinDiagCases.empty()) ? &skinDiagCases[skinDiagCaseCursor % skinDiagCases.size()] : nullptr;
            std::string displayStatus = status;
            if (currentDiagCase != nullptr && !currentDiagCase->HasVertex)
                displayStatus = "NO REAL SKIN INFLUENCES";
            AddDebugText(skinWeightLegendLines, tx, ty, 1.8f, glm::vec3(1.0f,1.0f,0.4f), "Estado: " + displayStatus); ty += 16.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.8f, glm::vec3(1.0f,1.0f,1.0f), "Vertices con influencia: " + std::to_string(affectedVertices)); ty += 16.0f;
            std::string diagCaseStr = "DiagCase: none";
            if (currentDiagCase != nullptr)
            {
                diagCaseStr = "DiagCase [" + std::to_string((skinDiagCaseCursor % skinDiagCases.size()) + 1) + "/" + std::to_string(skinDiagCases.size()) + "] " + currentDiagCase->Type;
            }
            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(1.0f,0.7f,0.4f), diagCaseStr); ty += 14.0f;
            if (currentDiagCase != nullptr && !currentDiagCase->HasVertex)
            {
                AddDebugText(skinWeightLegendLines, tx, ty, 1.4f, glm::vec3(1.0f,0.5f,0.5f), "NO REAL SKIN INFLUENCES - no heatmap falso"); ty += 12.0f;
                if (currentDiagCase->HasBindings)
                    AddDebugText(skinWeightLegendLines, tx, ty, 1.3f, glm::vec3(1.0f,0.8f,0.6f), "Binding presente no implica influencia real"); 
                else
                    AddDebugText(skinWeightLegendLines, tx, ty, 1.3f, glm::vec3(1.0f,0.8f,0.6f), "Sin bindings ni influencias reales");
                ty += 14.0f;
            }

            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.75f,0.75f,0.75f), "El color representa el peso del hueso seleccionado."); ty += 13.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.75f,0.75f,0.75f), "Azul significa ausencia de influencia."); ty += 18.0f;

            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.6f,0.9f,1.0f), "J: activar/desactivar mapa"); ty += 13.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.6f,0.9f,1.0f), "K/L: malla afectada anterior/siguiente"); ty += 13.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.6f,0.9f,1.0f), "F10/F11: hueso anterior/siguiente"); ty += 13.0f;
            AddDebugText(skinWeightLegendLines, tx, ty, 1.5f, glm::vec3(0.6f,0.9f,1.0f), "G: ejes  H: conexiones  N/M: casos diag");

            skinWeightLegendLines.End();
            const glm::mat4 ortho = glm::ortho(0.0f, static_cast<float>(m_FramebufferWidth), static_cast<float>(m_FramebufferHeight), 0.0f, -1.0f, 1.0f);
            skinWeightLegendLines.DrawRange(ortho, 0, skinWeightLegendLines.GetVertexCount());
        }

        // 08-148 motion clip debug draw (source-skeleton visualization, no retargeting)
        if (motionInspectActive && motionInspectLinesReady && !motionInspectEdited.Frames.empty()) {
            glm::mat4 motionWorld(1.0f);
            // Place inspected clip visibly in scene
            motionWorld = glm::translate(motionWorld, glm::vec3(2.0f, 0.0f, -2.0f));
            KomaEngine::MotionClipDebugDrawOptions dopts;
            dopts.JointMarkerSize = 0.02f;
            KomaEngine::BuildMotionClipDebugLines(motionInspectLines, motionInspectEdited, motionInspectFrame, motionWorld, dopts);
            motionInspectLines.DrawRange(viewProjection, 0, motionInspectLines.GetVertexCount());
        }


        window.SwapBuffers();

    }
}

void Application::Update(float deltaTime)
{
    m_Time += deltaTime;
}

