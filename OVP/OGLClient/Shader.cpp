#include "glad.h"
#include "Shader.h"
#include "ShaderTranslate.hpp"
#include "Shadinclude.hpp"
#include <vector>
#include <sstream>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>

#ifdef __ANDROID__
#include <android/log.h>
#define OGLLOG(...) __android_log_print(ANDROID_LOG_ERROR, "OrbiterOGL", __VA_ARGS__)
static std::string LoadShaderWithFallback(const std::string& file)
{
    std::string primary = std::string("Modules/OGLClient/") + file;
    std::ifstream check(primary);
    if (check.is_open()) {
        check.close();
        return Shadinclude::load(primary);
    }
    std::string fallback = std::string("Shaders/") + file;
    std::ifstream check2(fallback);
    if (check2.is_open()) {
        check2.close();
        return Shadinclude::load(fallback);
    }
    OGLLOG("Shader file not found in Modules/OGLClient/ or Shaders/: %s", file.c_str());
    return std::string();
}
#else
#define OGLLOG(...) fprintf (stderr, __VA_ARGS__)
#endif

Shader::Shader(const std::string& vertexFile, const std::string& fragmentFile)
{
    ShaderID = 0;

#ifdef __ANDROID__
    std::string vsTmp = LoadShaderWithFallback(vertexFile);
    if (vsTmp.empty()) return;
    vsTmp = orbiter_shader::TranslateGLSLToGLES300(vsTmp, false);
#else
    std::string vsTmp = Shadinclude::load(std::string("Modules/OGLClient/") + vertexFile);
#endif
    GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
    const GLchar* source = vsTmp.c_str();

    glShaderSource(vertexShader, 1, &source, 0);
    glCompileShader(vertexShader);

    GLint isCompiled = 0;
    glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &isCompiled);
    if (isCompiled == GL_FALSE)
    {
        GLint maxLength = 0;
        glGetShaderiv(vertexShader, GL_INFO_LOG_LENGTH, &maxLength);

        std::string logMsg;
        if (maxLength > 0) {
            std::vector<GLchar> infoLog(maxLength + 1, 0);
            glGetShaderInfoLog(vertexShader, maxLength, &maxLength, infoLog.data());
            logMsg = infoLog.data();
        }

        glDeleteShader(vertexShader);
        OGLLOG("Vertex shader (%s) compilation failure: %s\n", vertexFile.c_str(), logMsg.c_str());
#ifndef __ANDROID__
        abort();
        exit(-1);
#endif
        return;
    }

#ifdef __ANDROID__
    std::string fsTmp = LoadShaderWithFallback(fragmentFile);
    if (fsTmp.empty()) {
        glDeleteShader(vertexShader);
        return;
    }
    fsTmp = orbiter_shader::TranslateGLSLToGLES300(fsTmp, true);
#else
    std::string fsTmp = Shadinclude::load(std::string("Modules/OGLClient/") + fragmentFile);
#endif
    GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    source = fsTmp.c_str();
    glShaderSource(fragmentShader, 1, &source, 0);
    glCompileShader(fragmentShader);

    glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &isCompiled);
    if (isCompiled == GL_FALSE)
    {
        GLint maxLength = 0;
        glGetShaderiv(fragmentShader, GL_INFO_LOG_LENGTH, &maxLength);

        std::string logMsg;
        if (maxLength > 0) {
            std::vector<GLchar> infoLog(maxLength + 1, 0);
            glGetShaderInfoLog(fragmentShader, maxLength, &maxLength, infoLog.data());
            logMsg = infoLog.data();
        }

        glDeleteShader(fragmentShader);
        glDeleteShader(vertexShader);

        OGLLOG("Fragment shader (%s) compilation failure: %s\n", fragmentFile.c_str(), logMsg.c_str());
#ifndef __ANDROID__
        abort();
        exit(-1);
#endif
        return;
    }

    ShaderID = glCreateProgram();

    glAttachShader(ShaderID, vertexShader);
    glAttachShader(ShaderID, fragmentShader);

    glLinkProgram(ShaderID);

    GLint isLinked = 0;
    glGetProgramiv(ShaderID, GL_LINK_STATUS, (int*)&isLinked);
    if (isLinked == GL_FALSE)
    {
        GLint maxLength = 0;
        glGetProgramiv(ShaderID, GL_INFO_LOG_LENGTH, &maxLength);

        std::string logMsg;
        if (maxLength > 0) {
            std::vector<GLchar> infoLog(maxLength + 1, 0);
            glGetProgramInfoLog(ShaderID, maxLength, &maxLength, infoLog.data());
            logMsg = infoLog.data();
        }

        glDeleteProgram(ShaderID);
        ShaderID = 0;
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        OGLLOG("Shader link failure (%s + %s): %s\n", vertexFile.c_str(), fragmentFile.c_str(), logMsg.c_str());
#ifndef __ANDROID__
        abort();
        exit(-1);
#endif
        return;
    }

    glDetachShader(ShaderID, vertexShader);
    glDetachShader(ShaderID, fragmentShader);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
}

Shader::~Shader()
{
    m_UniformCache.clear();
    if (ShaderID) {
        glDeleteProgram(ShaderID);
        ShaderID = 0;
    }
}

GLint Shader::GetUniformLocationCached(const std::string& name) const
{
    if (!ShaderID) return -1;
    auto it = m_UniformCache.find(name);
    if (it != m_UniformCache.end()) {
        return it->second;
    }
    GLint loc = glGetUniformLocation(ShaderID, name.c_str());
    m_UniformCache.emplace(name, loc);
    return loc;
}

void Shader::SetMat4(const std::string& name, const glm::mat4& value) const
{
    GLint location = GetUniformLocationCached(name);
    if (location == -1) return;
    glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(value));
}

void Shader::SetVec3(const std::string& name, const glm::vec3& value) const
{
    GLint location = GetUniformLocationCached(name);
    if (location == -1) return;
    glUniform3fv(location, 1, glm::value_ptr(value));
}

void Shader::SetVec4(const std::string& name, const glm::vec4& value) const
{
    GLint location = GetUniformLocationCached(name);
    if (location == -1) return;
    glUniform4fv(location, 1, glm::value_ptr(value));
}

void Shader::SetFloat(const std::string& name, float value) const
{
    GLint location = GetUniformLocationCached(name);
    if (location == -1) return;
    glUniform1fv(location, 1, &value);
}

void Shader::SetInt(const std::string& name, int value) const
{
    GLint location = GetUniformLocationCached(name);
    if (location == -1) return;
    glUniform1i(location, value);
}
