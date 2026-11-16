#include "GpuModelRenderer.h"
#include "ShaderLoader.h"
#include "PerformanceLog.h"
#include "FrameProfiler.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <set>

namespace prototype
{
    struct GpuModelRenderer::State
    {
        struct Mesh
        {
            GLuint vao = 0, vertices = 0, indices = 0;
            GLuint baseColor = 0;
            GLsizei count = 0;
            int idle = -1, walk = -1, run = -1, attack = -1;
            std::uint64_t vertexCount = 0;
            SkinGeometry geometry;

            ~Mesh()
            {
                if (vao)
                    glDeleteVertexArrays(1, &vao);
                if (vertices)
                    glDeleteBuffers(1, &vertices);
                if (indices)
                    glDeleteBuffers(1, &indices);
            }
        };

        struct Motion
        {
            Position position;
            double lastTime = -1;
            float time = 0, yaw = 0, speed = 0;
            int clip = -1;
        };

        GLuint program = 0, paletteBuffer = 0, paletteTexture = 0;
        GLint feet = -1, scale = -1, yaw = -1, linear = -1, flash = -1;
        GLint reveal = -1;
        std::map<const ArtAppearance*, std::unique_ptr<Mesh>> meshes;
        std::set<const ArtAppearance*> failed;
        std::map<const ModelImage*, GLuint> textures;
        std::map<ActorId, Motion> motions;
        ModelPose pose;
        std::vector<ModelMatrix> palette;

        GLuint BaseColorTexture(const ModelImage& image)
        {
            const auto cached = textures.find(&image);
            if (cached != textures.end())
                return cached->second;
            GLuint texture = 0;
            glGenTextures(1, &texture);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,
                         0,
                         GL_SRGB8_ALPHA8,
                         GLsizei(image.width),
                         GLsizei(image.height),
                         0,
                         GL_RGBA,
                         GL_UNSIGNED_BYTE,
                         image.rgba.data());
            glGenerateMipmap(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, 0);
            glActiveTexture(GL_TEXTURE0);
            if (!texture || glGetError() != GL_NO_ERROR)
            {
                if (texture)
                    glDeleteTextures(1, &texture);
                return 0;
            }
            textures.emplace(&image, texture);
            return texture;
        }

        Mesh* Get(const ArtAppearance& appearance)
        {
            const auto cached = meshes.find(&appearance);
            if (cached != meshes.end())
                return cached->second.get();
            if (failed.count(&appearance))
                return nullptr;
            auto mesh = std::make_unique<Mesh>();
            std::string error;
            if (!BuildSkinGeometry(appearance, mesh->geometry, error))
            {
                failed.insert(&appearance);
                PerformanceLog::Get().Event("gpu_model_rejected reason=" + error);
                return nullptr;
            }
            const auto vertexBytes = mesh->geometry.vertices.size() * sizeof(SkinVertex);
            const auto indexBytes = mesh->geometry.indices.size() * sizeof(std::uint32_t);
            glGenVertexArrays(1, &mesh->vao);
            glGenBuffers(1, &mesh->vertices);
            glGenBuffers(1, &mesh->indices);
            glBindVertexArray(mesh->vao);
            glBindBuffer(GL_ARRAY_BUFFER, mesh->vertices);
            glBufferData(
                GL_ARRAY_BUFFER, vertexBytes, mesh->geometry.vertices.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->indices);
            glBufferData(
                GL_ELEMENT_ARRAY_BUFFER, indexBytes, mesh->geometry.indices.data(), GL_STATIC_DRAW);
            const GLint counts[] = {3, 4, 3, 4};
            const std::size_t offsets[] = {offsetof(SkinVertex, position),
                                           offsetof(SkinVertex, color),
                                           offsetof(SkinVertex, emission),
                                           offsetof(SkinVertex, weights)};
            for (GLuint i = 0; i < 4; ++i)
            {
                glEnableVertexAttribArray(i);
                glVertexAttribPointer(i,
                                      counts[i],
                                      GL_FLOAT,
                                      GL_FALSE,
                                      sizeof(SkinVertex),
                                      reinterpret_cast<const void*>(offsets[i]));
            }
            glEnableVertexAttribArray(4);
            glVertexAttribIPointer(4,
                                   4,
                                   GL_UNSIGNED_SHORT,
                                   sizeof(SkinVertex),
                                   reinterpret_cast<const void*>(offsetof(SkinVertex, joints)));
            glEnableVertexAttribArray(5);
            glVertexAttribPointer(5,
                                  3,
                                  GL_FLOAT,
                                  GL_FALSE,
                                  sizeof(SkinVertex),
                                  reinterpret_cast<const void*>(offsetof(SkinVertex, textureUv)));
            glBindVertexArray(0);
            if (!mesh->vao || !mesh->vertices || !mesh->indices || glGetError() != GL_NO_ERROR)
            {
                failed.insert(&appearance);
                PerformanceLog::Get().Event("gpu_model_upload_failed");
                return nullptr;
            }
            if (const auto& image = mesh->geometry.baseColorImage)
            {
                mesh->baseColor = BaseColorTexture(*image);
                if (!mesh->baseColor)
                {
                    failed.insert(&appearance);
                    PerformanceLog::Get().Event("gpu_model_base_color_upload_failed");
                    return nullptr;
                }
            }
            mesh->count = GLsizei(mesh->geometry.indices.size());
            if (const auto& driver = mesh->geometry.driver)
            {
                mesh->idle = FindModelClip(*driver, "Idle");
                mesh->walk = FindModelClip(*driver, "Walk");
                mesh->run = FindModelClip(*driver, "Run");
                if (!appearance.attackClip.empty())
                    mesh->attack = FindModelClip(*driver, appearance.attackClip);
            }
            mesh->vertexCount = mesh->geometry.vertices.size();
            FrameProfiler::Get().StaticMeshUpload(vertexBytes + indexBytes);
            PerformanceLog::Get().Event(
                "gpu_model_upload vertices=" + std::to_string(mesh->vertexCount) +
                " indices=" + std::to_string(mesh->count) +
                " bones=" + std::to_string(mesh->geometry.bindings.size()) +
                " bytes=" + std::to_string(vertexBytes + indexBytes));
            // CPU keeps only the common-rig bindings; no deformed vertex buffers per frame.
            std::vector<SkinVertex>().swap(mesh->geometry.vertices);
            std::vector<std::uint32_t>().swap(mesh->geometry.indices);
            auto pointer = mesh.get();
            meshes.emplace(&appearance, std::move(mesh));
            return pointer;
        }
    };

    GpuModelRenderer::GpuModelRenderer() = default;

    GpuModelRenderer::~GpuModelRenderer()
    {
        Shutdown();
    }

    bool GpuModelRenderer::Initialize()
    {
        Shutdown();
        state = std::make_unique<State>();
        state->program = LoadShaderProgram("SkinnedModel.vs", "SkinnedModel.fs");
        GLint capacity = 0;
        glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &capacity);
        if (!state->program || capacity < 4096 * 4)
        {
            Shutdown();
            return false;
        }
        glGenBuffers(1, &state->paletteBuffer);
        glBindBuffer(GL_TEXTURE_BUFFER, state->paletteBuffer);
        glBufferData(GL_TEXTURE_BUFFER, 4096 * sizeof(ModelMatrix), nullptr, GL_STREAM_DRAW);
        glGenTextures(1, &state->paletteTexture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_BUFFER, state->paletteTexture);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, state->paletteBuffer);
        glUseProgram(state->program);
        glUniform1i(glGetUniformLocation(state->program, "bones"), 0);
        glUniform1i(glGetUniformLocation(state->program, "baseColorMap"), 1);
        state->feet = glGetUniformLocation(state->program, "feet");
        state->scale = glGetUniformLocation(state->program, "modelScale");
        state->yaw = glGetUniformLocation(state->program, "yaw");
        state->linear = glGetUniformLocation(state->program, "linearOutput");
        state->flash = glGetUniformLocation(state->program, "damageFlash");
        state->reveal = glGetUniformLocation(state->program, "playerReveal");
        const bool ready =
            state->paletteBuffer && state->paletteTexture && glGetError() == GL_NO_ERROR;
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        glBindBuffer(GL_TEXTURE_BUFFER, 0);
        if (!ready)
        {
            Shutdown();
            return false;
        }
        PerformanceLog::Get().Event(
            "gpu_skinning_ready palette=texture_buffer capacity=4096 combined_draw=1");
        return true;
    }

    bool GpuModelRenderer::Ready() const
    {
        return state && state->program;
    }

    void GpuModelRenderer::ClearCache()
    {
        if (!state)
            return;
        state->meshes.clear();
        for (const auto& entry : state->textures)
            glDeleteTextures(1, &entry.second);
        state->textures.clear();
        state->failed.clear();
        state->motions.clear();
    }

    void GpuModelRenderer::Shutdown()
    {
        if (!state)
            return;
        ClearCache();
        if (state->paletteTexture)
            glDeleteTextures(1, &state->paletteTexture);
        if (state->paletteBuffer)
            glDeleteBuffers(1, &state->paletteBuffer);
        if (state->program)
            glDeleteProgram(state->program);
        state.reset();
    }

    bool GpuModelRenderer::Draw(SceneCanvas& canvas,
                                const ArtAppearance& appearance,
                                ActorId id,
                                Position position,
                                Vec2 feet,
                                float zoom,
                                double seconds,
                                float size,
                                bool flash,
                                const AttackMotion* attack)
    {
        if (!Ready())
            return false;
        // Cache creation changes VAO/buffer bindings, so flush painter-ordered canvas work first.
        canvas.Flush(FlushReason::ModelBoundary);
        auto mesh = state->Get(appearance);
        if (!mesh)
            return false;
        auto& motion = state->motions[id];
        const double elapsed = motion.lastTime >= 0 ? seconds - motion.lastTime : 0;
        float speed = motion.speed;
        if (elapsed > 0 && elapsed <= .25)
        {
            const float dx = float(position.cx - motion.position.cx) * ChunkSize + position.x -
                             motion.position.x;
            const float dy = float(position.cy - motion.position.cy) * ChunkSize + position.y -
                             motion.position.y;
            speed = std::sqrt(dx * dx + dy * dy) / float(elapsed);
            if (speed > .02f && speed < 30)
                motion.yaw = std::atan2(dx, -dy); // glTF +Z front maps to world -Y.
        }
        else if (elapsed < 0 || elapsed > .25)
            speed = 0;
        motion.speed = speed;
        motion.position = position;
        motion.lastTime = seconds;
        std::uint64_t skinBytes = 0;
        if (mesh->geometry.driver)
        {
            const auto& driver = *mesh->geometry.driver;
            if (attack && attack->Active(seconds) && mesh->attack >= 0)
            {
                if (std::abs(attack->aimX) + std::abs(attack->aimY) > .001f)
                    motion.yaw = std::atan2(attack->aimX, -attack->aimY);
                const float end = driver.clips[mesh->attack].duration;
                const float begin = std::clamp(appearance.attackStart, 0.f, end);
                const float elapsedAttack = float(seconds - attack->started);
                float sample = begin + (end - begin) * (elapsedAttack / attack->duration);
                const float windup = attack->timeToImpact;
                const float impact = appearance.attackImpact;
                if (windup > 0 && windup < attack->duration && impact > begin && impact < end)
                {
                    const float recoveryProgress =
                        (elapsedAttack - windup) / (attack->duration - windup);
                    sample = elapsedAttack < windup ? begin + (impact - begin) * (elapsedAttack / windup)
                                                   : impact + (end - impact) * recoveryProgress;
                }
                driver.Sample(mesh->attack, sample, false, state->pose);
            }
            else
            {
                const float runThreshold = appearance.runThreshold > 0
                                               ? appearance.runThreshold
                                               : (PlayerWalkSpeed + PlayerRunSpeed) * .5f;
                const bool running = speed > runThreshold;
                const int clip = speed < .02f ? mesh->idle : running ? mesh->run : mesh->walk;
                if (motion.clip != clip)
                {
                    motion.clip = clip;
                    motion.time = float(id % 11) * .071f;
                }
                const float nominal = running ? appearance.runSpeed : appearance.walkSpeed;
                const float rate =
                    speed < .02f ? 1
                                 : (std::clamp)(speed * 2 / (std::max)(.01f, nominal), .65f, 2.5f);
                if (elapsed > 0 && elapsed <= .25)
                    motion.time += float(elapsed) * rate;
                if (clip >= 0 && driver.clips[clip].duration > 0)
                    motion.time = std::fmod(motion.time, driver.clips[clip].duration);
                driver.Sample(clip, motion.time, true, state->pose);
            }
            BuildSkinPalette(mesh->geometry, state->pose, state->palette);
            skinBytes = state->palette.size() * sizeof(ModelMatrix);
        }
        else
            state->palette.assign(1, ModelIdentity());
        glBindBuffer(GL_TEXTURE_BUFFER, state->paletteBuffer);
        glBufferSubData(GL_TEXTURE_BUFFER,
                        0,
                        state->palette.size() * sizeof(ModelMatrix),
                        state->palette.data());
        glUseProgram(state->program);
        if (mesh->baseColor)
        {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, mesh->baseColor);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_BUFFER, state->paletteTexture);
        glUniform2f(state->feet, feet.x, feet.y);
        glUniform1f(state->scale, zoom * appearance.scale * size);
        glUniform1f(state->yaw, mesh->geometry.driver ? motion.yaw : 0);
        glUniform1i(state->linear, canvas.LinearOutput());
        glUniform1f(state->flash, flash ? .75f : 0);
        glUniform4fv(state->reveal, 1, canvas.PlayerReveal().data());
        // Actor-to-actor ordering stays painter based. Depth resolves only this model's surfaces.
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
        glClearDepth(1);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(mesh->vao);
        glDrawElements(GL_TRIANGLES, mesh->count, GL_UNSIGNED_INT, nullptr);
        FrameProfiler::Get().CountModelDrawCall(
            mesh->geometry.driver != nullptr, mesh->vertexCount, skinBytes);
        glBindVertexArray(0);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        if (state->motions.size() > 4096)
            for (auto it = state->motions.begin(); it != state->motions.end();)
                if (seconds - it->second.lastTime > 30)
                    it = state->motions.erase(it);
                else
                    ++it;
        return true;
    }
}
