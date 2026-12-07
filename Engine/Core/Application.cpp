#include "Application.hpp"

#include "Animation/AnimationArtisticParameters.hpp"
#include "Animation/AnimationCurve.hpp"
#include "Animation/AnticipationModifier.hpp"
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
#include "Animation/LegIK.hpp"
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

    // --- 08-158 LegIK visual validation demo (procedural, no raycasts) ---
    const bool legIkDemoEnabledEnv = (std::getenv("KOMA_LEG_IK_DEMO") != nullptr);
    bool legIkDemoActive = legIkDemoEnabledEnv;
    bool legIkDemoPlay = true;
    bool legIkDemoShow = true;
    float legIkDemoTime = 0.0f;
    float legIkDemoLogAccum = 0.0f;
    DebugLineRenderer legIkDemoLines;
    bool legIkDemoLinesReady = legIkDemoLines.Initialize();
    if (legIkDemoActive) {
        Logger::Info("08-158 LegIK demo: ACTIVE (KOMA_LEG_IK_DEMO=1). Controls: Space play/pause, Down reset");
        Logger::Info("08-158 LegIK demo: plane y=0, step height=0.15m at x>=1.0 (visible). Procedural walk.");
    }
    // --- end 08-158 init ---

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

        // 08-158 LegIK demo controls (Space pause/play, Down reset) when demo env active
        static bool prevSpace=false, prevDown=false;
        const bool nowSpace=input.IsKeyPressed(Key::Space);
        const bool nowDown=input.IsKeyPressed(Key::Down);
        if (legIkDemoActive && nowSpace && !prevSpace) { legIkDemoPlay = !legIkDemoPlay; Logger::Info(std::string("08-158 LegIK demo play=") + (legIkDemoPlay?"yes":"no")); }
        if (legIkDemoActive && nowDown && !prevDown) { legIkDemoTime = 0.0f; Logger::Info("08-158 LegIK demo reset"); }
        prevSpace=nowSpace; prevDown=nowDown;
        if (legIkDemoActive && legIkDemoPlay) legIkDemoTime += deltaTime;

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

        // 08-158 LegIK visual validation demo
        if (legIkDemoActive && legIkDemoLinesReady) {
            legIkDemoLines.Begin();
            auto addMarker = [&](const glm::vec3& p, float s, const glm::vec3& c) {
                legIkDemoLines.AddLine(p + glm::vec3(-s,0,0), p + glm::vec3(s,0,0), c);
                legIkDemoLines.AddLine(p + glm::vec3(0,-s,0), p + glm::vec3(0,s,0), c);
                legIkDemoLines.AddLine(p + glm::vec3(0,0,-s), p + glm::vec3(0,0,s), c);
            };
            auto addBox = [&](glm::vec3 minP, glm::vec3 maxP, const glm::vec3& c) {
                glm::vec3 a(minP.x,minP.y,minP.z), b(maxP.x,minP.y,minP.z), d(minP.x,minP.y,maxP.z), e(maxP.x,minP.y,maxP.z);
                glm::vec3 a2(minP.x,maxP.y,minP.z), b2(maxP.x,maxP.y,minP.z), d2(minP.x,maxP.y,maxP.z), e2(maxP.x,maxP.y,maxP.z);
                legIkDemoLines.AddLine(a,b,c); legIkDemoLines.AddLine(b,e,c); legIkDemoLines.AddLine(e,d,c); legIkDemoLines.AddLine(d,a,c);
                legIkDemoLines.AddLine(a2,b2,c); legIkDemoLines.AddLine(b2,e2,c); legIkDemoLines.AddLine(e2,d2,c); legIkDemoLines.AddLine(d2,a2,c);
                legIkDemoLines.AddLine(a,a2,c); legIkDemoLines.AddLine(b,b2,c); legIkDemoLines.AddLine(d,d2,c); legIkDemoLines.AddLine(e,e2,c);
            };

            const glm::vec3 base(0.0f, 0.0f, -2.0f);
            const float stepHeight = 0.15f;
            const float stepX0 = 1.2f, stepX1 = 2.2f;
            const float stepZ0 = -0.6f, stepZ1 = 0.6f;
            // Ground plane lines
            glm::vec3 gcol(0.4f,0.4f,0.4f);
            for (int i=-1;i<=4;i++) {
                float x = i*0.8f;
                legIkDemoLines.AddLine(base + glm::vec3(x,0,-1.0f), base + glm::vec3(x,0,1.0f), gcol);
            }
            for (int i=-2;i<=2;i++) {
                float z = i*0.5f;
                legIkDemoLines.AddLine(base + glm::vec3(-0.8f,0,z), base + glm::vec3(3.2f,0,z), gcol);
            }
            // Step
            addBox(base + glm::vec3(stepX0,0,stepZ0), base + glm::vec3(stepX1,stepHeight,stepZ1), glm::vec3(0.9f,0.7f,0.2f));

            // Procedural walk
            const float speed = 0.35f;
            const float cycle = 1.2f; // seconds
            const float stride = 0.35f;
            const float swingClearance = 0.08f; // configurable extra lift over highest traversed surface
            // Demo-configurable pelvis motion (disable for reference comparison)
            const bool pelvisMotionEnabled = true;
            const float pelvisBobAmp = 0.015f;   // vertical bob amplitude (m)
            const float pelvisSwayAmp = 0.01f;   // lateral sway amplitude (m)
            // Foot representation (constant dimensions, demo-only)
            const float footLength = 0.20f;
            const float footWidth  = 0.09f;
            const float footHeight = 0.04f;
            const glm::vec3 ankleToPlantOffset(0.0f, -footHeight * 0.5f, 0.0f); // plant below ankle
            const float footSwingPitchRad = 0.18f; // small visual-only pitch during swing (rad)

            float t = legIkDemoTime;
            float walkX = std::fmod(t * speed, 2.6f); // loop over area
            float phase = std::fmod(t, cycle) / cycle; // 0..1
            float phaseL = phase;
            float phaseR = std::fmod(phase + 0.5f, 1.0f);

            auto isSupport = [&](float ph)->bool { return ph >= 0.5f; };
            auto groundAt = [&](const glm::vec3& p)->float {
                float lx = p.x - base.x;
                float lz = p.z - base.z;
                if (lx >= stepX0 && lx <= stepX1 && lz >= stepZ0 && lz <= stepZ1) return base.y + stepHeight;
                return base.y;
            };
            auto smoothStep01 = [](float x)->float { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
            auto swingHump = [&](float u)->float {
                // Smooth plateau: 0 at ends, 1 in middle. Zero vertical velocity at ends/ramp edges.
                const float ramp = 0.18f;
                if (u <= 0.0f || u >= 1.0f) return 0.0f;
                if (u < ramp) return smoothStep01(u / ramp);
                if (u > 1.0f - ramp) return smoothStep01((1.0f - u) / ramp);
                return 1.0f;
            };

            // Pelvis base + smooth procedural motion (applied once to both hips).
            const float pelvisBob = pelvisMotionEnabled ? (pelvisBobAmp * std::sin(2.0f * 3.14159265f * phase)) : 0.0f;
            const float pelvisSway = pelvisMotionEnabled ? (pelvisSwayAmp * std::sin(2.0f * 3.14159265f * phase)) : 0.0f;
            const glm::vec3 hipCenterBase = base + glm::vec3(-0.4f + walkX, 0.95f, 0.0f);
            glm::vec3 hipCenter = hipCenterBase + glm::vec3(0.0f, pelvisBob, pelvisSway);
            glm::vec3 hipL = hipCenter + glm::vec3(0,0,-0.12f);
            glm::vec3 hipR = hipCenter + glm::vec3(0,0, 0.12f);

            struct FootEval {
                glm::vec3 anklePos{0.0f};
                glm::vec3 ankleTarget{0.0f};
                glm::vec3 plantPos{0.0f};
                glm::vec3 plantTarget{0.0f};
                bool support = false;
                float groundUnderPlant = 0.0f;
                float targetSurface = 0.0f;
                float phase = 0.0f;
                float u = 0.0f;
            };

            auto evalFoot = [&](const glm::vec3& hipPos, float ph)->FootEval {
                FootEval e;
                e.phase = ph;
                e.support = isSupport(ph);
                const float swingDur = cycle * 0.5f;
                float localX = 0.0f;
                if (e.support) {
                    float us = (ph - 0.5f) / 0.5f;
                    localX = stride * (0.5f - us);
                    e.u = us;
                } else {
                    e.u = ph / 0.5f;
                    localX = stride * (-0.5f + e.u);
                }

                // Plant is the contact reference; ankle is derived from plant + offset.
                glm::vec3 plantBase = hipPos + glm::vec3(localX, -0.95f, 0.05f);
                e.groundUnderPlant = groundAt(plantBase);
                e.targetSurface = e.groundUnderPlant;

                if (e.support) {
                    plantBase.y = e.groundUnderPlant;
                    e.plantPos = plantBase;
                    e.plantTarget = plantBase;
                    e.anklePos = plantBase - ankleToPlantOffset;
                    e.ankleTarget = e.anklePos;
                    e.groundUnderPlant = groundAt(plantBase);
                    e.targetSurface = e.groundUnderPlant;
                } else {
                    const float uNow = e.u;
                    const glm::vec3 hipStart = hipPos + glm::vec3(speed * (0.0f - uNow) * swingDur, 0.0f, 0.0f);
                    const glm::vec3 hipEnd   = hipPos + glm::vec3(speed * (1.0f - uNow) * swingDur, 0.0f, 0.0f);
                    const glm::vec3 startP = hipStart + glm::vec3(stride * (-0.5f), -0.95f, 0.05f);
                    const glm::vec3 endP   = hipEnd   + glm::vec3(stride * ( 0.5f), -0.95f, 0.05f);
                    const float gStart = groundAt(startP);
                    const float gEnd   = groundAt(endP);
                    e.targetSurface = gEnd;

                    float gMax = std::max(gStart, gEnd);
                    const int samples = 24;
                    for (int si = 0; si <= samples; ++si) {
                        const float s = static_cast<float>(si) / static_cast<float>(samples);
                        const glm::vec3 hipS = hipPos + glm::vec3(speed * (s - uNow) * swingDur, 0.0f, 0.0f);
                        const glm::vec3 p = hipS + glm::vec3(stride * (-0.5f + s), -0.95f, 0.05f);
                        gMax = std::max(gMax, groundAt(p));
                    }

                    const float baseY = gStart + (gEnd - gStart) * uNow;
                    float lift = std::max(0.0f, (gMax + swingClearance) - baseY);
                    auto liftForSample = [&](float s) {
                        const glm::vec3 hipS = hipPos + glm::vec3(speed * (s - uNow) * swingDur, 0.0f, 0.0f);
                        const glm::vec3 p = hipS + glm::vec3(stride * (-0.5f + s), -0.95f, 0.05f);
                        const float g = groundAt(p);
                        const float baseS = gStart + (gEnd - gStart) * s;
                        const float h = swingHump(s);
                        const float need = (g + swingClearance) - baseS;
                        if (h > 1e-3f) lift = std::max(lift, need / h);
                    };
                    for (int si = 1; si < samples; ++si) {
                        const float s = static_cast<float>(si) / static_cast<float>(samples);
                        liftForSample(s);
                    }
                    liftForSample(uNow);

                    const float hNow = swingHump(uNow);
                    float plantY = baseY + hNow * lift;
                    const float gNow = groundAt(glm::vec3(plantBase.x, plantY, plantBase.z));
                    if (plantY < gNow) plantY = gNow;
                    plantBase.y = plantY;
                    e.plantPos = plantBase;
                    e.plantTarget = plantBase;
                    e.anklePos = plantBase - ankleToPlantOffset;
                    e.ankleTarget = e.anklePos;
                    e.groundUnderPlant = gNow;
                }
                return e;
            };

            FootEval evL = evalFoot(hipL, phaseL);
            FootEval evR = evalFoot(hipR, phaseR);

            bool supportL = evL.support;
            bool supportR = evR.support;
            glm::vec3 footTargetL = evL.ankleTarget;
            glm::vec3 footTargetR = evR.ankleTarget;

            // Reference segment lengths from a canonical neutral pose (constant-size reference).
            const glm::vec3 refHip(0.0f, 0.95f, -0.12f);
            const glm::vec3 refAnkle(0.0f, -ankleToPlantOffset.y, -0.07f); // neutral ankle above plant
            const glm::vec3 refKnee = (refHip + refAnkle) * 0.5f + glm::vec3(0,0,0.15f);
            const float refUpperLen = glm::length(refKnee - refHip);
            const float refLowerLen = glm::length(refAnkle - refKnee);

            // Build knee guess and length-normalized input positions so IK preserves constant segment lengths.
            auto makeLegInput = [&](const glm::vec3& hipPos, const glm::vec3& ankleTarget,
                                    KomaEngine::Rig::Laterality lat, bool supported,
                                    const FootEval& ev) -> KomaEngine::Animation::LegIKInput {
                glm::vec3 kneeGuess = (hipPos + ankleTarget) * 0.5f + glm::vec3(0,0,0.15f);
                glm::vec3 upperDir = kneeGuess - hipPos;
                float ul = glm::length(upperDir);
                upperDir = (ul > 1e-6f) ? (upperDir / ul) : glm::vec3(0,-1,0);
                glm::vec3 midPos = hipPos + upperDir * refUpperLen;
                glm::vec3 lowerDir = ankleTarget - midPos;
                float ll = glm::length(lowerDir);
                lowerDir = (ll > 1e-6f) ? (lowerDir / ll) : glm::vec3(0,-1,0);
                glm::vec3 endPos = midPos + lowerDir * refLowerLen; // length-normalized carrier

                KomaEngine::Animation::LegIKInput in;
                in.HipRole = KomaEngine::Rig::SemanticRoleKey(KomaEngine::Rig::SemanticRole("Hip"), lat, std::nullopt);
                in.KneeRole = KomaEngine::Rig::SemanticRoleKey(KomaEngine::Rig::SemanticRole("Knee"), lat, std::nullopt);
                in.AnkleRole = KomaEngine::Rig::SemanticRoleKey(KomaEngine::Rig::SemanticRole("Ankle"), lat, std::nullopt);
                in.HipPos = hipPos;
                in.KneePos = midPos;
                in.AnklePos = endPos;
                in.PoleVector = glm::vec3(0,0,1);
                in.HasPoleVector = true;
                in.Contact.Supported = supported;
                in.Contact.GroundHeight = supported ? ev.targetSurface : ev.groundUnderPlant;
                in.Contact.GroundPoint = glm::vec3(ev.plantTarget.x, (supported ? ev.targetSurface : ev.groundUnderPlant), ev.plantTarget.z);
                in.Contact.AnkleToPlantOffset = ankleToPlantOffset;
                return in;
            };

            auto inL = makeLegInput(hipL, footTargetL, KomaEngine::Rig::Laterality::Left, supportL, evL);
            auto inR = makeLegInput(hipR, footTargetR, KomaEngine::Rig::Laterality::Right, supportR, evR);

            KomaEngine::Animation::LegIKConfig cfg;
            cfg.ContactHeightTolerance = 0.02f;
            auto res = KomaEngine::Animation::SolveTwoLegGroundIK(inL, inR, cfg);

            // Swing: LegIK intentionally does not apply contact constraint, and current LegIK
            // returns without solving IK. Resolve swing with TwoBoneIKSolver (no LegIK contract change).
            auto solveSwingLeg = [&](const FootEval& ev, const glm::vec3& hipPos, const glm::vec3& ankleTarget,
                                     KomaEngine::Animation::LegIKResult& legRes) {
                if (ev.support) return;
                glm::vec3 kneeGuess = (hipPos + ankleTarget) * 0.5f + glm::vec3(0,0,0.15f);
                glm::vec3 upperDir = kneeGuess - hipPos;
                float ul = glm::length(upperDir);
                upperDir = (ul > 1e-6f) ? (upperDir / ul) : glm::vec3(0,-1,0);
                glm::vec3 midPos = hipPos + upperDir * refUpperLen;
                glm::vec3 lowerDir = ankleTarget - midPos;
                float ll = glm::length(lowerDir);
                lowerDir = (ll > 1e-6f) ? (lowerDir / ll) : glm::vec3(0,-1,0);
                glm::vec3 endPos = midPos + lowerDir * refLowerLen;

                KomaEngine::Animation::TwoBoneIKInput tin;
                tin.RootPos = hipPos + glm::vec3(0.0f, res.PelvisDeltaY, 0.0f);
                tin.MidPos = midPos + glm::vec3(0.0f, res.PelvisDeltaY, 0.0f);
                tin.EndPos = endPos + glm::vec3(0.0f, res.PelvisDeltaY, 0.0f);
                tin.TargetPos = ankleTarget + glm::vec3(0.0f, res.PelvisDeltaY, 0.0f);
                tin.PoleVector = glm::vec3(0,0,1);
                tin.HasPoleVector = true;
                auto tr = KomaEngine::Animation::SolveTwoBoneIK(tin);
                legRes.SolvedHipPos = tr.SolvedRootPos;
                legRes.SolvedKneePos = tr.SolvedMidPos;
                legRes.SolvedAnklePos = tr.SolvedEndPos;
                legRes.TargetAnklePos = tin.TargetPos;
                legRes.Solved = tr.Valid;
                legRes.Reachable = tr.Reachable;
                legRes.ContactError = 0.0f;
                legRes.Message = std::string("Swing IK: ") + tr.Message;
            };
            solveSwingLeg(evL, hipL, footTargetL, res.Left);
            solveSwingLeg(evR, hipR, footTargetR, res.Right);

            auto drawFoot = [&](const glm::vec3& anklePos, const glm::vec3& plantPos, float pitchRad, const glm::vec3& color) {
                const float halfL = footLength * 0.5f;
                const float halfW = footWidth * 0.5f;
                const float h = footHeight;
                const float c = std::cos(pitchRad);
                const float s = std::sin(pitchRad);
                auto rotPitch = [&](const glm::vec3& v)->glm::vec3 {
                    return glm::vec3(c * v.x + s * v.y, -s * v.x + c * v.y, v.z);
                };
                glm::vec3 center = plantPos + glm::vec3(0.0f, h * 0.5f, 0.0f);
                glm::vec3 lbn = rotPitch(glm::vec3(-halfL, -h*0.5f, -halfW));
                glm::vec3 rbn = rotPitch(glm::vec3( halfL, -h*0.5f, -halfW));
                glm::vec3 ltn = rotPitch(glm::vec3(-halfL,  h*0.5f, -halfW));
                glm::vec3 rtn = rotPitch(glm::vec3( halfL,  h*0.5f, -halfW));
                glm::vec3 lbf = rotPitch(glm::vec3(-halfL, -h*0.5f,  halfW));
                glm::vec3 rbf = rotPitch(glm::vec3( halfL, -h*0.5f,  halfW));
                glm::vec3 ltf = rotPitch(glm::vec3(-halfL,  h*0.5f,  halfW));
                glm::vec3 rtf = rotPitch(glm::vec3( halfL,  h*0.5f,  halfW));
                glm::vec3 p000=center+lbn, p100=center+rbn, p010=center+ltn, p110=center+rtn;
                glm::vec3 p001=center+lbf, p101=center+rbf, p011=center+ltf, p111=center+rtf;
                legIkDemoLines.AddLine(p000,p100,color); legIkDemoLines.AddLine(p100,p110,color); legIkDemoLines.AddLine(p110,p010,color); legIkDemoLines.AddLine(p010,p000,color);
                legIkDemoLines.AddLine(p001,p101,color); legIkDemoLines.AddLine(p101,p111,color); legIkDemoLines.AddLine(p111,p011,color); legIkDemoLines.AddLine(p011,p001,color);
                legIkDemoLines.AddLine(p000,p001,color); legIkDemoLines.AddLine(p100,p101,color); legIkDemoLines.AddLine(p110,p111,color); legIkDemoLines.AddLine(p010,p011,color);
                // Toe direction marker (forward +X)
                glm::vec3 toe = center + rotPitch(glm::vec3(halfL, 0.0f, 0.0f));
                legIkDemoLines.AddLine(center, toe, glm::vec3(1.0f, 1.0f, 1.0f));
                // Ankle marker distinguishable from foot body
                addMarker(anklePos, 0.025f, glm::vec3(0.2f,0.9f,1.0f));
            };

            auto drawLeg = [&](const KomaEngine::Animation::LegIKResult& lr, bool support, float groundY, float phaseU) {
                glm::vec3 col = support ? glm::vec3(0.1f,1.0f,0.2f) : glm::vec3(1.0f,0.9f,0.1f);
                if (support && lr.ContactError > 0.02f) col = glm::vec3(1.0f,0.1f,0.1f);
                if (!lr.Solved) col = glm::vec3(1.0f,0.0f,1.0f);
                legIkDemoLines.AddLine(lr.SolvedHipPos, lr.SolvedKneePos, col);
                legIkDemoLines.AddLine(lr.SolvedKneePos, lr.SolvedAnklePos, col);
                addMarker(lr.SolvedHipPos, 0.03f, glm::vec3(0.2f,0.6f,1.0f));
                addMarker(lr.SolvedKneePos, 0.03f, glm::vec3(0.2f,0.6f,1.0f));
                // target
                addMarker(lr.TargetAnklePos, 0.02f, glm::vec3(0.0f,1.0f,1.0f));
                // ground contact point
                glm::vec3 gpt(lr.TargetAnklePos.x, groundY, lr.TargetAnklePos.z);
                addMarker(gpt, 0.02f, glm::vec3(1.0f,0.5f,0.0f));
                legIkDemoLines.AddLine(gpt, lr.SolvedAnklePos, glm::vec3(1.0f,0.5f,0.0f));
                // Foot geometry (constant size). Pitch is small visual cue during swing only.
                const float pitch = support ? 0.0f : (footSwingPitchRad * std::sin(phaseU * 3.14159265f));
                const glm::vec3 plant = lr.SolvedAnklePos + ankleToPlantOffset;
                drawFoot(lr.SolvedAnklePos, plant, pitch, col);
            };
            drawLeg(res.Left, supportL, supportL ? evL.targetSurface : evL.groundUnderPlant, evL.u);
            drawLeg(res.Right, supportR, supportR ? evR.targetSurface : evR.groundUnderPlant, evR.u);
            // pelvis line
            legIkDemoLines.AddLine(res.Left.SolvedHipPos, res.Right.SolvedHipPos, glm::vec3(0.8f,0.8f,1.0f));
            glm::vec3 pelvisCenter = (res.Left.SolvedHipPos + res.Right.SolvedHipPos) * 0.5f;
            addMarker(pelvisCenter, 0.035f, glm::vec3(1.0f,1.0f,1.0f));

            legIkDemoLines.End();
            legIkDemoLines.DrawRange(viewProjection, 0, legIkDemoLines.GetVertexCount());

            // Diagnostics (per-foot): phase, positions, lengths, reference, errors, penetration/height.
            struct FootDiag {
                float plantarY = 0.0f;
                float groundUnderPlantar = 0.0f;
                float penetrationDepth = 0.0f;
                float clearance = 0.0f;
                float upperLen = 0.0f;
                float lowerLen = 0.0f;
                float upperErr = 0.0f;
                float lowerErr = 0.0f;
            };
            auto calcFootDiag = [&](const KomaEngine::Animation::LegIKResult& lr)->FootDiag {
                FootDiag d;
                const glm::vec3 plant = lr.SolvedAnklePos + ankleToPlantOffset;
                d.plantarY = plant.y;
                d.groundUnderPlantar = groundAt(plant);
                d.penetrationDepth = std::max(0.0f, d.groundUnderPlantar - d.plantarY);
                d.clearance = d.plantarY - d.groundUnderPlantar;
                d.upperLen = glm::length(lr.SolvedKneePos - lr.SolvedHipPos);
                d.lowerLen = glm::length(lr.SolvedAnklePos - lr.SolvedKneePos);
                d.upperErr = std::abs(d.upperLen - refUpperLen);
                d.lowerErr = std::abs(d.lowerLen - refLowerLen);
                return d;
            };

            FootDiag dL = calcFootDiag(res.Left);
            FootDiag dR = calcFootDiag(res.Right);

            static float maxSwingPenL = 0.0f, maxSwingPenR = 0.0f;
            static float maxStancePenL = 0.0f, maxStancePenR = 0.0f;
            static float maxSwingHeightL = 0.0f, maxSwingHeightR = 0.0f;
            static float maxUpperErrL = 0.0f, maxUpperErrR = 0.0f;
            static float maxLowerErrL = 0.0f, maxLowerErrR = 0.0f;
            static float lastDiagTime = 0.0f;
            if (legIkDemoTime < lastDiagTime) {
                maxSwingPenL = maxSwingPenR = maxStancePenL = maxStancePenR = 0.0f;
                maxSwingHeightL = maxSwingHeightR = 0.0f;
                maxUpperErrL = maxUpperErrR = maxLowerErrL = maxLowerErrR = 0.0f;
            }
            lastDiagTime = legIkDemoTime;

            if (supportL) maxStancePenL = std::max(maxStancePenL, dL.penetrationDepth); else { maxSwingPenL = std::max(maxSwingPenL, dL.penetrationDepth); maxSwingHeightL = std::max(maxSwingHeightL, dL.plantarY); }
            if (supportR) maxStancePenR = std::max(maxStancePenR, dR.penetrationDepth); else { maxSwingPenR = std::max(maxSwingPenR, dR.penetrationDepth); maxSwingHeightR = std::max(maxSwingHeightR, dR.plantarY); }
            maxUpperErrL = std::max(maxUpperErrL, dL.upperErr); maxUpperErrR = std::max(maxUpperErrR, dR.upperErr);
            maxLowerErrL = std::max(maxLowerErrL, dL.lowerErr); maxLowerErrR = std::max(maxLowerErrR, dR.lowerErr);

            legIkDemoLogAccum += deltaTime;
            if (legIkDemoLogAccum >= 1.0f) {
                legIkDemoLogAccum = 0.0f;
                auto fmt = [&](const char* name, const FootEval& ev, const FootDiag& d, const KomaEngine::Animation::LegIKResult& lr) {
                    return std::string(name) +
                        " phase=" + (ev.support ? "Stance" : "Swing") +
                        " ph=" + std::to_string(ev.phase) +
                        " hipY=" + std::to_string(lr.SolvedHipPos.y) +
                        " kneeY=" + std::to_string(lr.SolvedKneePos.y) +
                        " ankleY=" + std::to_string(lr.SolvedAnklePos.y) +
                        " plantY=" + std::to_string(d.plantarY) +
                        " ground=" + std::to_string(d.groundUnderPlantar) +
                        " targetSurf=" + std::to_string(ev.targetSurface) +
                        " clr=" + std::to_string(d.clearance) +
                        " pen=" + std::to_string(d.penetrationDepth) +
                        " upperLen=" + std::to_string(d.upperLen) +
                        " lowerLen=" + std::to_string(d.lowerLen) +
                        " refU=" + std::to_string(refUpperLen) +
                        " refL=" + std::to_string(refLowerLen) +
                        " errU=" + std::to_string(d.upperErr) +
                        " errL=" + std::to_string(d.lowerErr) +
                        " contact=" + (ev.support ? "1" : "0") +
                        " solved=" + (lr.Solved ? "1" : "0") +
                        " reachable=" + (lr.Reachable ? "1" : "0") +
                        " contactErr=" + std::to_string(lr.ContactError);
                };
                Logger::Info("08-158 LegIK t=" + std::to_string(legIkDemoTime) +
                    " pelvisDY=" + std::to_string(res.PelvisDeltaY) +
                    " pelvisBob=" + std::to_string(pelvisBob) +
                    " pelvisSway=" + std::to_string(pelvisSway) +
                    " maxSwingPenL=" + std::to_string(maxSwingPenL) +
                    " maxSwingPenR=" + std::to_string(maxSwingPenR) +
                    " maxStancePenL=" + std::to_string(maxStancePenL) +
                    " maxStancePenR=" + std::to_string(maxStancePenR) +
                    " maxSwingH_L=" + std::to_string(maxSwingHeightL) +
                    " maxSwingH_R=" + std::to_string(maxSwingHeightR) +
                    " maxErrU_L=" + std::to_string(maxUpperErrL) +
                    " maxErrU_R=" + std::to_string(maxUpperErrR) +
                    " maxErrL_L=" + std::to_string(maxLowerErrL) +
                    " maxErrL_R=" + std::to_string(maxLowerErrR));
                Logger::Info("08-158 LegIK " + fmt("L", evL, dL, res.Left));
                Logger::Info("08-158 LegIK " + fmt("R", evR, dR, res.Right));
            }
        }

        window.SwapBuffers();

    }
}

void Application::Update(float deltaTime)
{
    m_Time += deltaTime;
}

