#pragma once
#include "Dependencies/glew.h"

namespace prototype
{
    struct PostSettings
    {
        bool enabled = true;
        bool bloom = true;
        bool vignette = true;
        bool edgeBlur = true;
        float exposure = 1.1f;
        float bloomThreshold = 1.0f;
        float bloomKnee = .5f; // Smooth transition around the linear HDR threshold.
        float bloomStrength = .4f;
        float bloomWideStrength = .28f;
        float vignetteStrength = .48f;
        float edgeBlurStrength = .85f;
    };

    // Fixed 1280x800 internal HDR image, matching SceneCanvas's logical viewport.
    // A depth attachment resolves model surfaces; actor-to-actor ordering stays painter based.
    class PostProcessor
    {
    public:
        PostSettings settings;
        bool Initialize();
        void Shutdown();

        bool Ready() const
        {
            return ready;
        }

        bool BeginScene(); // Saves the letterbox viewport; caller clears/draws scene.
        void Composite();  // Restores default framebuffer/viewport for sharp UI.
    private:
        struct Target
        {
            GLuint fbo = 0, texture = 0, depth = 0;
            int width = 0, height = 0;
        };

        Target scene, soft[2], bloom[2], bloomWide[2];
        GLuint vao = 0, filterProgram = 0, compositeProgram = 0;
        GLint viewport[4] = {0, 0, 1280, 800};
        bool ready = false;
        bool Allocate(Target& target, int width, int height, bool withDepth = false);
        void Release(Target& target);
        void Filter(GLuint input, const Target& output, int mode, float dx, float dy);
    };
}
