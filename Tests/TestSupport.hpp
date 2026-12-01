#pragma once

#include "Animation/BoneInspector.hpp"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cmath>
#include <cstddef>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

class TestGlContext
{
public:
    TestGlContext()
    {
        if (glfwInit() == GLFW_FALSE)
            throw std::runtime_error("glfwInit failed");
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        m_Window = glfwCreateWindow(16, 16, "KomaEngineTests", nullptr, nullptr);
        if (m_Window == nullptr)
        {
            glfwTerminate();
            throw std::runtime_error("hidden test window creation failed");
        }
        glfwMakeContextCurrent(m_Window);
        if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0)
            throw std::runtime_error("GLAD initialization failed");
    }

    ~TestGlContext()
    {
        if (m_Window != nullptr)
            glfwDestroyWindow(m_Window);
        glfwTerminate();
    }

private:
    GLFWwindow* m_Window = nullptr;
};

class TestChecks
{
public:
    int Checks = 0;
    int Failures = 0;

    bool Check(bool condition, const std::string& message)
    {
        ++Checks;
        if (!condition)
        {
            ++Failures;
            std::cerr << "FAIL: " << message << "\n";
        }
        return condition;
    }

    void Section(const std::string& name) const
    {
        std::cout << "--- " << name << " ---\n";
    }
};

inline bool NearlyEqual(const glm::mat4& a, const glm::mat4& b, float eps = 1e-4f)
{
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::fabs(a[c][r] - b[c][r]) > eps)
                return false;
    return true;
}

inline bool IsFinite(const glm::mat4& value)
{
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!std::isfinite(value[c][r]))
                return false;
    return true;
}

inline std::string MatrixToString(const glm::mat4& value)
{
    std::string result;
    for (int r = 0; r < 4; ++r)
    {
        result += "[";
        for (int c = 0; c < 4; ++c)
        {
            if (c > 0) result += ", ";
            result += std::to_string(value[c][r]);
        }
        result += "]";
        if (r < 3) result += " ";
    }
    return result;
}

inline void BuildNodeTable(Model& model)
{
    model.NodeTable.clear();
    std::function<void(const ModelNode&)> visit = [&](const ModelNode& node) {
        model.NodeTable.push_back(std::make_shared<ModelNode>(node));
        for (const ModelNode& child : node.Children)
            visit(child);
    };
    visit(model.RootNode);
}

inline std::unordered_map<std::size_t, glm::mat4> ReferenceGlobals(const Model& model)
{
    std::unordered_map<std::size_t, glm::mat4> globals;
    std::size_t current = 0;
    std::function<void(const ModelNode&, const glm::mat4&)> visit =
        [&](const ModelNode& node, const glm::mat4& parentGlobal) {
            const glm::mat4 global = parentGlobal * node.LocalTransform;
            globals[current++] = global;
            for (const ModelNode& child : node.Children)
                visit(child, global);
        };
    visit(model.RootNode, glm::mat4(1.0f));
    return globals;
}

inline Model LoadYanagi(const std::string& path = "Assets/Models/Yanagi/Yanagi.fbx")
{
    ModelImporter importer;
    return importer.Load(path);
}
