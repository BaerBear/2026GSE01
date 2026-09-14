#include "stdafx.h"
#include "ShaderLoader.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
#include <iostream>
#include <string>

namespace prototype
{
    namespace
    {
        bool ReadShader(const char* name, std::string& source)
        {
            wchar_t executable[32768] = {};
            const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
            if (length == 0 || length >= 32768)
            {
                std::cerr << "Cannot resolve shader directory: " << name << '\n';
                return false;
            }
            const std::string fileName(name);
            const std::wstring base(executable, length);
            const auto slash = base.find_last_of(L"\\/");
            if (slash == std::wstring::npos || fileName.find_first_of("\\/:") != std::string::npos)
                return false;
            const std::wstring path = base.substr(0, slash + 1) + L"Shaders\\" +
                                      std::wstring(fileName.begin(), fileName.end());
            std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
            if (!file)
            {
                std::wcerr << L"Cannot open shader: " << path << L'\n';
                return false;
            }
            const std::streamoff bytes = file.tellg();
            if (bytes <= 0 || bytes > 1024 * 1024)
            {
                std::cerr << "Empty or oversized shader: " << name << '\n';
                return false;
            }
            source.resize(static_cast<std::size_t>(bytes));
            file.seekg(0);
            if (!file.read(&source[0], static_cast<std::streamsize>(source.size())))
            {
                std::cerr << "Cannot read shader: " << name << '\n';
                return false;
            }
            if (source.compare(0, 3, "\xEF\xBB\xBF") == 0)
                source.erase(0, 3);
            return true;
        }

        GLuint CompileFile(GLenum type, const char* name)
        {
            std::string source;
            if (!ReadShader(name, source))
                return 0;
            const GLuint shader = glCreateShader(type);
            if (!shader)
                return 0;
            const char* text = source.c_str();
            const GLint length = static_cast<GLint>(source.size());
            glShaderSource(shader, 1, &text, &length);
            glCompileShader(shader);
            GLint ok = 0;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
            if (ok)
                return shader;
            char log[4096] = {};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "Shader compile failed (" << name << "):\n" << log << '\n';
            glDeleteShader(shader);
            return 0;
        }
    }

    GLuint LoadShaderProgram(const char* vertexFile, const char* fragmentFile)
    {
        GLuint vertex = CompileFile(GL_VERTEX_SHADER, vertexFile);
        GLuint fragment = CompileFile(GL_FRAGMENT_SHADER, fragmentFile);
        if (!vertex || !fragment)
        {
            if (vertex)
                glDeleteShader(vertex);
            if (fragment)
                glDeleteShader(fragment);
            return 0;
        }
        GLuint program = glCreateProgram();
        if (program)
        {
            glAttachShader(program, vertex);
            glAttachShader(program, fragment);
            glLinkProgram(program);
        }
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        if (!program)
            return 0;
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (ok)
            return program;
        char log[4096] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "Shader link failed (" << vertexFile << ", " << fragmentFile << "):\n"
                  << log << '\n';
        glDeleteProgram(program);
        return 0;
    }
}
