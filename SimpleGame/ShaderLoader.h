#pragma once

#include "Dependencies/glew.h"

namespace prototype
{
    // Names resolve only under <executable directory>/Shaders, independent of the working directory.
    // Returns an owned linked program, or zero with a filename and diagnostics on stderr.
    GLuint LoadShaderProgram(const char* vertexFile, const char* fragmentFile);
}
