#include "stdafx.h"
#include "SceneCanvas.h"
#include "FrameProfiler.h"
#include "PerformanceLog.h"
#include "BatchPolicy.h"
#include "ShaderLoader.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>

#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "gdi32.lib")

namespace prototype
{
    Color Ink(int r, int g, int b, float alpha)
    {
        return {r / 255.f, g / 255.f, b / 255.f, alpha};
    }

    Color Dim(Color c, float s)
    {
        return {c.r * s, c.g * s, c.b * s, c.a};
    }

    Color Emissive(Color c, float energy)
    {
        auto boost = [energy](float value)
        {
            float linear =
                value <= .04045f ? value / 12.92f : std::pow((value + .055f) / 1.055f, 2.4f);
            linear *= (std::max)(0.f, energy);
            return linear <= .0031308f ? linear * 12.92f
                                       : 1.055f * std::pow(linear, 1.f / 2.4f) - .055f;
        };
        return {boost(c.r), boost(c.g), boost(c.b), c.a};
    }

    bool SceneCanvas::Initialize()
    {
        Shutdown();
        program = LoadShaderProgram("SceneCanvas.vs", "SceneCanvas.fs");
        if (!program || !meshes.Initialize())
        {
            Shutdown();
            return false;
        }
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &instanceBuffer);
        if (!vao || !instanceBuffer)
        {
            Shutdown();
            return false;
        }
        glBindVertexArray(vao);
        meshes.BindVertexLayout();
        for (GLuint attribute = 1; attribute <= 7; ++attribute)
        {
            glEnableVertexAttribArray(attribute);
            glVertexAttribDivisor(attribute, 1);
        }
        BindInstanceLayout(0);
        glBindVertexArray(0);
        glGenTextures(1, &white);
        glBindTexture(GL_TEXTURE_2D, white);
        unsigned char pixel[] = {255, 255, 255, 255};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "image"), 0);
        linearLocation = glGetUniformLocation(program, "linearOutput");
        unifiedLocation = glGetUniformLocation(program, "unifiedGeometry");
        revealLocation = glGetUniformLocation(program, "playerReveal");
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        instances.reserve(16000);
        batches.reserve(2048);
        return white != 0;
    }

    void SceneCanvas::Shutdown()
    {
        for (const auto& item : labels)
            glDeleteTextures(1, &item.second.texture);
        labels.clear();
        instances.clear();
        batches.clear();
        if (white)
            glDeleteTextures(1, &white);
        if (instanceBuffer)
            glDeleteBuffers(1, &instanceBuffer);
        if (vao)
            glDeleteVertexArrays(1, &vao);
        if (program)
            glDeleteProgram(program);
        meshes.Shutdown();
        white = instanceBuffer = vao = program = 0;
        instanceCapacity = 0;
        linearLocation = -1;
        unifiedLocation = -1;
        revealLocation = -1;
        playerReveal = {};
        hasPreviousCommand = false;
        linearOutput = false;
        textFailed = false;
    }

    void SceneCanvas::Resize(int w, int h)
    {
        PerformanceLog::Get().Event("viewport width=" + std::to_string(w) +
                                    " height=" + std::to_string(h));
        w = (std::max)(1, w);
        h = (std::max)(1, h);
        float s = (std::min)(w / 1280.f, h / 800.f);
        int width = (std::max)(1, int(1280 * s)), height = (std::max)(1, int(800 * s));
        glViewport((w - width) / 2, (h - height) / 2, width, height);
    }

    void SceneCanvas::Begin()
    {
        hasPreviousCommand = false;
        playerReveal = {};
        glDisable(GL_FRAMEBUFFER_SRGB); // Explicit transfer functions, including sharp SDR UI.
        if (linearOutput)
            glClearColor(.001703f, .002322f, .003096f, 1.f);
        else
            glClearColor(.022f, .03f, .04f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        instances.clear();
        batches.clear();
    }

    void SceneCanvas::SetPlayerReveal(Vec2 feet, float zoom)
    {
        const std::array<float, 4> next =
            zoom > 0 ? std::array<float, 4>{feet.x, feet.y - 28 * zoom, 24 * zoom, 42 * zoom}
                     : std::array<float, 4>{};
        if (playerReveal == next)
            return;
        // Submit queued primitives with their original reveal state before changing it.
        Flush(FlushReason::Explicit);
        playerReveal = next;
    }

    void SceneCanvas::SetLinearOutput(bool enabled)
    {
        if (linearOutput == enabled)
            return;
        Flush(FlushReason::OutputMode);
        linearOutput = enabled;
    }

    void SceneCanvas::SetUnifiedBatching(bool enabled)
    {
        if (unifiedBatching == enabled)
            return;
        Flush(FlushReason::StrategyChange);
        unifiedBatching = enabled;
        PerformanceLog::Get().Event(enabled ? "batching unified" : "batching legacy");
    }

    void SceneCanvas::BindInstanceLayout(std::size_t first)
    {
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
        const std::size_t base = first * sizeof(Instance);
        for (GLuint i = 0; i < 4; ++i)
        {
            const std::size_t offset = base + offsetof(Instance, corners) + i * sizeof(Vec2);
            glVertexAttribPointer(i + 1, 2, GL_FLOAT, GL_FALSE, sizeof(Instance),
                                  reinterpret_cast<void*>(offset));
        }
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<void*>(base + offsetof(Instance, color)));
        glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<void*>(base + offsetof(Instance, stroke)));
        glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<void*>(base + offsetof(Instance, shape)));
    }

    void SceneCanvas::Queue(PrimitiveMesh mesh, const Instance& instance, GLuint texture)
    {
        const bool legacyBatch =
            !hasPreviousCommand || previousMesh != mesh || previousTexture != texture;
        const bool textureBreak = !batches.empty() && batches.back().texture != texture;
        const bool meshBreak =
            !unifiedBatching && !batches.empty() && !textureBreak && batches.back().mesh != mesh;
        FrameProfiler::Get().QueuePrimitive(static_cast<unsigned>(mesh), texture != white,
                                            legacyBatch, textureBreak, meshBreak);
        previousMesh = mesh;
        previousTexture = texture;
        hasPreviousCommand = true;
        // A shared quad + per-instance shape preserves painter ordering without mesh barriers.
        if (!batches.empty() && CanMergeDraws(unifiedBatching, batches.back().mesh,
                                              batches.back().texture, mesh, texture))
        {
            ++batches.back().count;
        }
        else
        {
            batches.push_back({mesh, texture, instances.size(), 1});
        }
        instances.push_back(instance);
        instances.back().shape = float(mesh);
    }

    void SceneCanvas::Flush(FlushReason reason)
    {
        if (instances.empty())
            return;
        glUseProgram(program);
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(linearLocation, linearOutput ? 1 : 0);
        glUniform1i(unifiedLocation, unifiedBatching ? 1 : 0);
        glUniform4fv(revealLocation, 1, playerReveal.data());
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
        std::uint64_t growthBytes = 0;
        if (instances.size() > instanceCapacity)
        {
            instanceCapacity =
                (std::max)(instances.size(), (std::max)(std::size_t(1024), instanceCapacity * 2));
            glBufferData(GL_ARRAY_BUFFER, instanceCapacity * sizeof(Instance), nullptr,
                         GL_STREAM_DRAW);
            growthBytes = instanceCapacity * sizeof(Instance);
            PerformanceLog::Get().Event("instance_buffer_grow bytes=" +
                                        std::to_string(growthBytes));
        }
        // Geometry stays in MeshCache. Only per-draw transforms/colors are streamed.
        glBufferSubData(GL_ARRAY_BUFFER, 0, instances.size() * sizeof(Instance), instances.data());
        FrameProfiler::Get().Flush(reason, instances.size() * sizeof(Instance), growthBytes);
        for (const auto& batch : batches)
        {
            BindInstanceLayout(batch.first);
            glBindTexture(GL_TEXTURE_2D, batch.texture);
            const auto submittedMesh = unifiedBatching ? PrimitiveMesh::Quad : batch.mesh;
            const MeshRange& mesh = meshes.Get(submittedMesh);
            glDrawArraysInstanced(GL_TRIANGLES, mesh.first, mesh.count, batch.count);
            if (batch.texture == white)
                FrameProfiler::Get().CountMeshDrawCall(static_cast<unsigned>(submittedMesh),
                                                       batch.count);
            else
                FrameProfiler::Get().CountTextDrawCall(batch.count);
        }
        glBindVertexArray(0);
        instances.clear();
        batches.clear();
        hasPreviousCommand = false;
    }

    void SceneCanvas::Triangle(Vec2 a, Vec2 b, Vec2 c, Color color)
    {
        Instance instance;
        instance.corners[0] = a;
        instance.corners[1] = b;
        instance.corners[2] = c;
        instance.corners[3] = c;
        instance.color = color;
        Queue(PrimitiveMesh::Triangle, instance, white);
    }

    void SceneCanvas::Quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color)
    {
        Instance instance;
        instance.corners[0] = a;
        instance.corners[1] = b;
        instance.corners[2] = c;
        instance.corners[3] = d;
        instance.color = color;
        Queue(PrimitiveMesh::Quad, instance, white);
    }

    void SceneCanvas::Rect(float x, float y, float w, float h, Color color)
    {
        Quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, color);
    }

    void SceneCanvas::Line(Vec2 a, Vec2 b, float width, Color color)
    {
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const float length = std::sqrt(dx * dx + dy * dy);
        if (length < .001f || width <= 0)
            return;
        const Vec2 n = {-dy / length * width * .5f, dx / length * width * .5f};
        Quad({a.x + n.x, a.y + n.y}, {b.x + n.x, b.y + n.y}, {b.x - n.x, b.y - n.y},
             {a.x - n.x, a.y - n.y}, color);
    }

    void SceneCanvas::Oval(Vec2 p, float rx, float ry, Color color)
    {
        if (rx <= 0 || ry <= 0)
            return;
        Instance instance;
        instance.corners[0] = {p.x - rx, p.y - ry};
        instance.corners[1] = {p.x + rx, p.y - ry};
        instance.corners[2] = {p.x + rx, p.y + ry};
        instance.corners[3] = {p.x - rx, p.y + ry};
        instance.color = color;
        Queue(PrimitiveMesh::Disc, instance, white);
    }

    void SceneCanvas::Ring(Vec2 p, float rx, float ry, Color color, float width)
    {
        if (rx <= 0 || ry <= 0 || width <= 0)
            return;
        Instance instance;
        instance.corners[0] = {p.x - rx, p.y - ry};
        instance.corners[1] = {p.x + rx, p.y - ry};
        instance.corners[2] = {p.x + rx, p.y + ry};
        instance.corners[3] = {p.x - rx, p.y + ry};
        instance.color = color;
        instance.stroke = (std::min)(width, 2 * (std::min)(rx, ry));
        Queue(PrimitiveMesh::Ring, instance, white);
    }

    SceneCanvas::Label SceneCanvas::Rasterize(const std::wstring& text, int size, int maxWidth,
                                              bool bold)
    {
        Label label;
        HDC dc = CreateCompatibleDC(nullptr);
        if (!dc)
            return label;
        HFONT font = CreateFontW(-size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");
        if (!font)
        {
            DeleteDC(dc);
            return label;
        }
        HGDIOBJ previousFont = SelectObject(dc, font);
        RECT rect = {0, 0, maxWidth, 0};
        UINT flags = DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, flags | DT_CALCRECT);
        label.width = (std::max)(1, static_cast<int>(rect.right + 2));
        label.height = (std::max)(1, static_cast<int>(rect.bottom + 2));
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = label.width;
        info.bmiHeader.biHeight = -label.height; // Top-down DIB, matching the screen UVs.
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap && bits)
        {
            HGDIOBJ previousBitmap = SelectObject(dc, bitmap);
            const std::size_t count = std::size_t(label.width) * label.height * 4;
            auto bytes = static_cast<unsigned char*>(bits);
            std::fill(bytes, bytes + count, 0);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, 0x00ffffff);
            rect = {0, 0, label.width, label.height};
            DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, flags);
            GdiFlush();
            std::vector<unsigned char> pixels(count, 255);
            int left = label.width, top = label.height, right = -1, bottom = -1;
            for (std::size_t i = 0; i < count; i += 4)
            {
                pixels[i + 3] = (std::max)(bytes[i], (std::max)(bytes[i + 1], bytes[i + 2]));
                if (pixels[i + 3] > 16)
                {
                    const int x = int(i / 4 % label.width), y = int(i / 4 / label.width);
                    left = (std::min)(left, x);
                    top = (std::min)(top, y);
                    right = (std::max)(right, x);
                    bottom = (std::max)(bottom, y);
                }
            }
            label.inkLeft = right >= left ? left : 0;
            label.inkTop = bottom >= top ? top : 0;
            label.inkWidth = right >= left ? right - left + 1 : label.width;
            label.inkHeight = bottom >= top ? bottom - top + 1 : label.height;
            glGenTextures(1, &label.texture);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, label.texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, label.width, label.height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, pixels.data());
            FrameProfiler::Get().TextUpload(count);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            SelectObject(dc, previousBitmap);
        }
        if (bitmap)
            DeleteObject(bitmap);
        SelectObject(dc, previousFont);
        DeleteObject(font);
        DeleteDC(dc);
        return label;
    }

    std::vector<std::wstring> SceneCanvas::TextPages(const std::wstring& text,
                                                   int size,
                                                   int maxWidth,
                                                   int maxHeight) const
    {
        std::vector<std::wstring> pages;
        HDC dc = CreateCompatibleDC(nullptr);
        if (!dc)
            return pages;
        HFONT font = CreateFontW(-size,
                                 0,
                                 0,
                                 0,
                                 FW_NORMAL,
                                 FALSE,
                                 FALSE,
                                 FALSE,
                                 DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS,
                                 ANTIALIASED_QUALITY,
                                 DEFAULT_PITCH,
                                 L"Malgun Gothic");
        if (!font)
        {
            DeleteDC(dc);
            return pages;
        }
        const auto previous = SelectObject(dc, font);
        std::size_t start = 0;
        while (start < text.size())
        {
            std::size_t low = 0, high = text.size() - start;
            while (low < high)
            {
                const auto length = low + (high - low + 1) / 2;
                RECT bounds = {0, 0, maxWidth, 0};
                DrawTextW(dc,
                          text.c_str() + start,
                          int(length),
                          &bounds,
                          DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_CALCRECT);
                if (bounds.bottom + 2 <= maxHeight)
                    low = length;
                else
                    high = length - 1;
            }
            std::size_t length = (std::max)(std::size_t(1), low);
            if (start + length < text.size())
            {
                const auto boundary = text.find_last_of(L" \n", start + length - 1);
                if (boundary != std::wstring::npos && boundary >= start + length * 3 / 4)
                    length = boundary - start + 1;
            }
            pages.push_back(text.substr(start, length));
            start += length;
        }
        SelectObject(dc, previous);
        DeleteObject(font);
        DeleteDC(dc);
        return pages;
    }

    void SceneCanvas::Text(float x, float y, const std::wstring& text, int size, Color color,
                           int maxWidth, bool bold)
    {
        QueueText(x, y, text, size, color, maxWidth, bold, false);
    }

    void SceneCanvas::TextCentered(Vec2 center, const std::wstring& text, int size, Color color,
                                   int maxWidth, bool bold)
    {
        QueueText(center.x, center.y, text, size, color, maxWidth, bold, true);
    }

    void SceneCanvas::QueueText(float x, float y, const std::wstring& text, int size, Color color,
                                int maxWidth, bool bold, bool centered)
    {
        if (text.empty())
            return;
        LabelKey key(text, size, maxWidth, bold);
        auto found = labels.find(key);
        FrameProfiler::Get().CountTextRequest(found != labels.end());
        if (found == labels.end())
        {
            Flush(labels.size() >= 192 ? FlushReason::TextEviction : FlushReason::TextMiss);
            // Bounds GPU text memory even when HUD values and dialogue keep changing.
            if (labels.size() >= 192)
            {
                FrameProfiler::Get().TextEvicted(labels.size());
                for (const auto& entry : labels)
                    glDeleteTextures(1, &entry.second.texture);
                labels.clear();
            }
            Label label = Rasterize(text, size, maxWidth, bold);
            if (!label.texture)
            {
                textFailed = true;
                return;
            }
            found = labels.emplace(key, label).first;
        }
        const Label& label = found->second;
        if (centered)
        {
            x -= label.inkLeft + label.inkWidth * .5f;
            y -= label.inkTop + label.inkHeight * .5f;
        }
        float w = float(label.width), h = float(label.height);
        Instance instance;
        instance.corners[0] = {x, y};
        instance.corners[1] = {x + w, y};
        instance.corners[2] = {x + w, y + h};
        instance.corners[3] = {x, y + h};
        instance.color = color;
        Queue(PrimitiveMesh::Quad, instance, label.texture);
    }
}
