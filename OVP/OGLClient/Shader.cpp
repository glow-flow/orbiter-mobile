#include "glad.h"
#include "Shader.h"
#include "Shadinclude.hpp"
#include <vector>
#include <sstream>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>

#ifdef __ANDROID__
#include <android/log.h>
#define OGLLOG(...) __android_log_print(ANDROID_LOG_ERROR, "OrbiterOGL", __VA_ARGS__)
static std::string TranslateGLSLToGLES300(std::string src)
{
    const std::string v330core = "#version 330 core";
    const std::string v330 = "#version 330";
    const std::string glesHeader = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
    size_t pos = src.find(v330core);
    if (pos != std::string::npos) {
        src.replace(pos, v330core.size(), glesHeader);
    } else if ((pos = src.find(v330)) != std::string::npos) {
        src.replace(pos, v330.size(), glesHeader);
    }
    return src;
}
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
    GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);

#ifdef __ANDROID__
    std::string tmp = LoadShaderWithFallback(vertexFile);
    tmp = TranslateGLSLToGLES300(tmp);
#else
    std::string tmp = Shadinclude::load(std::string("Modules/OGLClient/") + vertexFile);
#endif
    const GLchar* source = tmp.c_str();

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

    GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
#ifdef __ANDROID__
    tmp = LoadShaderWithFallback(fragmentFile);
    tmp = TranslateGLSLToGLES300(tmp);
#else
    tmp = Shadinclude::load(std::string("Modules/OGLClient/") + fragmentFile);
#endif
    source = tmp.c_str();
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
    if (ShaderID) {
        glDeleteProgram(ShaderID);
    }
}

void Shader::SetMat4(const std::string& name, const glm::mat4& value) const
{
    if (!ShaderID) return;
    GLint location = glGetUniformLocation(ShaderID, name.c_str());
    if (location == -1) return;
    glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(value));
}

void Shader::SetVec3(const std::string& name, const glm::vec3& value) const
{
    if (!ShaderID) return;
    GLint location = glGetUniformLocation(ShaderID, name.c_str());
    if (location == -1) return;
    glUniform3fv(location, 1, glm::value_ptr(value));
}

void Shader::SetVec4(const std::string& name, const glm::vec4& value) const
{
    if (!ShaderID) return;
    GLint location = glGetUniformLocation(ShaderID, name.c_str());
    if (location == -1) return;
    glUniform4fv(location, 1, glm::value_ptr(value));
}

void Shader::SetFloat(const std::string& name, float value) const
{
    if (!ShaderID) return;
    GLint location = glGetUniformLocation(ShaderID, name.c_str());
    if (location == -1) return;
    glUniform1fv(location, 1, &value);
}

void Shader::SetInt(const std::string& name, int value)
{
    if (!ShaderID) return;
    GLint location = glGetUniformLocation(ShaderID, name.c_str());
    if (location == -1) return;
    glUniform1i(location, value);
}
