#include "stdafx.h"
#include "PostProcessor.h"
#include "FrameProfiler.h"
#include "ShaderLoader.h"
#include "PerformanceLog.h"
#include <iostream>

namespace prototype
{
    namespace
    {

        void FloatUniform(GLuint program, const char* name, float value)
        {
            glUniform1f(glGetUniformLocation(program, name), value);
        }
    }

    bool PostProcessor::Allocate(Target& target, int width, int height, bool withDepth)
    {
        target.width = width;
        target.height = height;
        glGenTextures(1, &target.texture);
        glBindTexture(GL_TEXTURE_2D, target.texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &target.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
        if (withDepth)
        {
            glGenRenderbuffers(1, &target.depth);
            glBindRenderbuffer(GL_RENDERBUFFER, target.depth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
            glFramebufferRenderbuffer(
                GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, target.depth);
            glBindRenderbuffer(GL_RENDERBUFFER, 0);
        }
        glDrawBuffer(GL_COLOR_ATTACHMENT0);
        return target.texture && target.fbo &&
               glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }

    bool PostProcessor::Initialize()
    {
        Shutdown();
        filterProgram = LoadShaderProgram("Fullscreen.vs", "BloomFilter.fs");
        compositeProgram = LoadShaderProgram("Fullscreen.vs", "PostComposite.fs");
        glGenVertexArrays(1, &vao);
        ready = filterProgram && compositeProgram && vao && Allocate(scene, 1280, 800, true) &&
                Allocate(soft[0], 640, 400) && Allocate(soft[1], 640, 400) &&
                Allocate(bloom[0], 640, 400) && Allocate(bloom[1], 640, 400) &&
                Allocate(bloomWide[0], 160, 100) && Allocate(bloomWide[1], 160, 100);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (!ready)
        {
            std::cerr << "HDR post-processing unavailable; using direct scene rendering.\n";
            Shutdown();
        }
        else
            PerformanceLog::Get().Event("bloom_layout tight=640x400 wide=160x100 "
                                        "tight_strength=" +
                                        std::to_string(settings.bloomStrength) + " wide_strength=" +
                                        std::to_string(settings.bloomWideStrength));
        return ready;
    }

    void PostProcessor::Release(Target& target)
    {
        if (target.fbo)
            glDeleteFramebuffers(1, &target.fbo);
        if (target.texture)
            glDeleteTextures(1, &target.texture);
        if (target.depth)
            glDeleteRenderbuffers(1, &target.depth);
        target = Target{};
    }

    void PostProcessor::Shutdown()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        Release(scene);
        for (auto& target : soft)
            Release(target);
        for (auto& target : bloom)
            Release(target);
        for (auto& target : bloomWide)
            Release(target);
        if (vao)
            glDeleteVertexArrays(1, &vao);
        if (filterProgram)
            glDeleteProgram(filterProgram);
        if (compositeProgram)
            glDeleteProgram(compositeProgram);
        vao = filterProgram = compositeProgram = 0;
        ready = false;
    }

    bool PostProcessor::BeginScene()
    {
        if (!ready || !settings.enabled)
            return false;
        glGetIntegerv(GL_VIEWPORT, viewport);
        glBindFramebuffer(GL_FRAMEBUFFER, scene.fbo);
        glViewport(0, 0, 1280, 800);
        return true;
    }

    void PostProcessor::Filter(GLuint input, const Target& output, int mode, float dx, float dy)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, output.fbo);
        glViewport(0, 0, output.width, output.height);
        glUseProgram(filterProgram);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, input);
        glUniform1i(glGetUniformLocation(filterProgram, "source"), 0);
        glUniform1i(glGetUniformLocation(filterProgram, "mode"), mode);
        glUniform2f(glGetUniformLocation(filterProgram, "direction"), dx, dy);
        FloatUniform(filterProgram, "threshold", settings.bloomThreshold);
        FloatUniform(filterProgram, "knee", settings.bloomKnee);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        FrameProfiler::Get().CountPostDrawCall();
    }

    void PostProcessor::Composite()
    {
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_FRAMEBUFFER_SRGB);
        glBindVertexArray(vao);
        if (settings.edgeBlur)
        {
            Filter(scene.texture, soft[0], 1, 2, 0);
            Filter(soft[0].texture, soft[1], 1, 0, 1);
            Filter(soft[1].texture, soft[0], 1, 1, 0);
            Filter(soft[0].texture, soft[1], 1, 0, 1);
        }
        if (settings.bloom)
        {
            Filter(scene.texture, bloom[0], 0, 0, 0);
            for (int i = 0; i < 2; ++i)
            {
                Filter(bloom[0].texture, bloom[1], 1, 1, 0);
                Filter(bloom[1].texture, bloom[0], 1, 0, 1);
            }
            Filter(bloom[0].texture, bloomWide[0], 2, 0, 0);
            for (int i = 0; i < 2; ++i)
            {
                Filter(bloomWide[0].texture, bloomWide[1], 1, 1.5f, 0);
                Filter(bloomWide[1].texture, bloomWide[0], 1, 0, 1.5f);
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glClearColor(.022f, .03f, .04f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(compositeProgram);
        const GLuint textures[] = {scene.texture,
                                   settings.edgeBlur ? soft[1].texture : scene.texture,
                                   settings.bloom ? bloom[0].texture : scene.texture,
                                   settings.bloom ? bloomWide[0].texture : scene.texture};
        const char* samplers[] = {"sceneImage", "softImage", "bloomImage", "bloomWideImage"};
        for (int i = 0; i < 4; ++i)
        {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, textures[i]);
            glUniform1i(glGetUniformLocation(compositeProgram, samplers[i]), i);
        }
        FloatUniform(compositeProgram, "exposure", settings.exposure);
        FloatUniform(
            compositeProgram, "bloomStrength", settings.bloom ? settings.bloomStrength : 0);
        FloatUniform(
            compositeProgram, "bloomWideStrength", settings.bloom ? settings.bloomWideStrength : 0);
        FloatUniform(compositeProgram,
                     "vignetteStrength",
                     settings.vignette ? settings.vignetteStrength : 0);
        FloatUniform(compositeProgram,
                     "edgeBlurStrength",
                     settings.edgeBlur ? settings.edgeBlurStrength : 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        FrameProfiler::Get().CountPostDrawCall();
        for (int i = 3; i >= 0; --i)
        {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        glBindVertexArray(0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}
