#pragma once

#include "MeshCache.h"
#include "FrameProfiler.h"
#include <array>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace prototype
{
    struct Vec2
    {
        float x, y;
    };

    struct Color
    {
        float r, g, b, a;
    };

    Color Ink(int r, int g, int b, float alpha = 1.f);
    Color Dim(Color c, float scale);
    // Encode linear light energy as extended sRGB; decoded in the HDR scene shader.
    Color Emissive(Color c, float energy);

    // All geometry and Korean text share a pixel-space shader in a 1280 x 800 view.
    class SceneCanvas
    {
    public:
        bool Initialize();
        void Shutdown();
        void Resize(int width, int height);
        void Begin();
        void Flush(FlushReason reason = FlushReason::Explicit);
        void SetUnifiedBatching(bool enabled);

        bool UnifiedBatching() const
        {
            return unifiedBatching;
        }

        void SetLinearOutput(bool enabled);
        // A screen-space opening in foreground scenery; zoom == 0 disables it.
        void SetPlayerReveal(Vec2 feet, float zoom);
        const std::array<float, 4>& PlayerReveal() const { return playerReveal; }

        bool LinearOutput() const
        {
            return linearOutput;
        }

        void Triangle(Vec2 a, Vec2 b, Vec2 c, Color color);
        void Quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color);
        void Rect(float x, float y, float w, float h, Color color);
        void Line(Vec2 a, Vec2 b, float width, Color color);
        void Oval(Vec2 p, float rx, float ry, Color color);
        void Ring(Vec2 p, float rx, float ry, Color color, float width = 1.f);
        void Text(float x,
                  float y,
                  const std::wstring& text,
                  int size,
                  Color color,
                  int maxWidth = 800,
                  bool bold = false);
        void TextCentered(Vec2 center,
                          const std::wstring& text,
                          int size,
                          Color color,
                          int maxWidth = 800,
                          bool bold = false);
        std::vector<std::wstring> TextPages(const std::wstring& text,
                                           int size,
                                           int maxWidth,
                                           int maxHeight) const;

        bool TextFailed() const
        {
            return textFailed;
        }

    private:
        struct Instance
        {
            Vec2 corners[4];
            Color color;
            float stroke = 0;
            float shape = 0;
        };

        struct Batch
        {
            PrimitiveMesh mesh;
            GLuint texture;
            std::size_t first;
            GLsizei count;
        };

        struct Label
        {
            GLuint texture = 0;
            int width = 0, height = 0;
            int inkLeft = 0, inkTop = 0, inkWidth = 0, inkHeight = 0;
        };

        using LabelKey = std::tuple<std::wstring, int, int, bool>;
        std::map<LabelKey, Label> labels;
        MeshCache meshes;
        std::vector<Instance> instances;
        std::vector<Batch> batches;
        GLuint program = 0, vao = 0, instanceBuffer = 0, white = 0;
        std::size_t instanceCapacity = 0;
        bool textFailed = false;
        bool linearOutput = false;
        bool unifiedBatching = true;
        bool hasPreviousCommand = false;
        PrimitiveMesh previousMesh = PrimitiveMesh::Triangle;
        GLuint previousTexture = 0;
        GLint unifiedLocation = -1;
        GLint linearLocation = -1;
        GLint revealLocation = -1;
        std::array<float, 4> playerReveal{};
        void Queue(PrimitiveMesh mesh, const Instance& instance, GLuint texture);
        void BindInstanceLayout(std::size_t first);
        Label Rasterize(const std::wstring& text, int size, int width, bool bold);
        void QueueText(float x,
                       float y,
                       const std::wstring& text,
                       int size,
                       Color color,
                       int maxWidth,
                       bool bold,
                       bool centered);
    };
}
