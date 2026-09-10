#include "stdafx.h"
#include "PostProcessor.h"
#include <iostream>

namespace prototype {
namespace {
const char* Fullscreen = R"GLSL(#version 330 core
out vec2 uv;
void main() {
    vec2 p=vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    uv=p;
    gl_Position=vec4(p*2.0-1.0,0.0,1.0);
}
)GLSL";
const char* FilterShader = R"GLSL(#version 330 core
in vec2 uv;
out vec4 pixel;
uniform sampler2D source;
uniform int mode;
uniform vec2 direction;
uniform float threshold;
uniform float knee;
void main() {
    vec2 texel=1.0/vec2(textureSize(source,0));
    if(mode==0) {
        // Threshold each full-res sample BEFORE downsampling, preserving tiny embers.
        vec3 sum=vec3(0.0);
        for(int y=0;y<2;++y) for(int x=0;x<2;++x) {
            vec3 c=texture(source,uv+(vec2(x,y)-0.5)*texel).rgb;
            float peak=max(c.r,max(c.g,c.b));
            // Soft knee avoids a hard on/off boundary as flames and embers fade.
            float k=max(knee,0.0001);
            float soft=clamp(peak-threshold+k,0.0,2.0*k);
            soft=soft*soft/(4.0*k);
            float contribution=max(peak-threshold,soft)/max(peak,0.0001);
            sum+=c*contribution;
        }
        pixel=vec4(sum*0.25,1.0);
    } else {
        vec2 stepUV=direction*texel;
        vec3 c=texture(source,uv).rgb*0.2270270270;
        c+=texture(source,uv+stepUV*1.3846153846).rgb*0.3162162162;
        c+=texture(source,uv-stepUV*1.3846153846).rgb*0.3162162162;
        c+=texture(source,uv+stepUV*3.2307692308).rgb*0.0702702703;
        c+=texture(source,uv-stepUV*3.2307692308).rgb*0.0702702703;
        pixel=vec4(c,1.0);
    }
}
)GLSL";
const char* CompositeShader = R"GLSL(#version 330 core
in vec2 uv;
out vec4 pixel;
uniform sampler2D sceneImage;
uniform sampler2D softImage;
uniform sampler2D bloomImage;
uniform float exposure;
uniform float bloomStrength;
uniform float vignetteStrength;
uniform float edgeBlurStrength;
vec3 encodeSRGB(vec3 c) {
    return mix(12.92*c,1.055*pow(max(c,vec3(0.0)),vec3(1.0/2.4))-0.055,
               step(vec3(0.0031308),c));
}
void main() {
    // Normalized ellipse: a clear center with gradual softness toward every edge.
    float radius=length((uv-0.5)*2.0);
    float edge=smoothstep(0.42,1.18,radius);
    vec3 color=mix(texture(sceneImage,uv).rgb,texture(softImage,uv).rgb,
                   edge*clamp(edgeBlurStrength,0.0,1.0));
    color+=texture(bloomImage,uv).rgb*max(bloomStrength,0.0);
    float shade=1.0-clamp(vignetteStrength,0.0,0.95)*smoothstep(0.30,1.35,radius);
    color*=shade;
    // Linear HDR -> exposure + exponential tone map -> SDR sRGB encoding.
    color=vec3(1.0)-exp(-max(color,vec3(0.0))*max(exposure,0.01));
    pixel=vec4(encodeSRGB(color),1.0);
}
)GLSL";
GLuint Shader(GLenum type,const char* source) {
    GLuint shader=glCreateShader(type);
    if(!shader) return 0;
    glShaderSource(shader,1,&source,nullptr); glCompileShader(shader);
    GLint ok=0; glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(ok) return shader;
    char log[2048]={}; glGetShaderInfoLog(shader,sizeof(log),nullptr,log);
    std::cerr<<"Post shader: "<<log<<'\n';
    glDeleteShader(shader); return 0;
}
GLuint Program(const char* fragment) {
    GLuint v=Shader(GL_VERTEX_SHADER,Fullscreen), f=Shader(GL_FRAGMENT_SHADER,fragment);
    if(!v || !f) { if(v) glDeleteShader(v); if(f) glDeleteShader(f); return 0; }
    GLuint program=glCreateProgram();
    if(program) {
        glAttachShader(program,v); glAttachShader(program,f); glLinkProgram(program);
    }
    glDeleteShader(v); glDeleteShader(f);
    if(!program) return 0;
    GLint ok=0; glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(ok) return program;
    char log[2048]={}; glGetProgramInfoLog(program,sizeof(log),nullptr,log);
    std::cerr<<"Post link: "<<log<<'\n';
    glDeleteProgram(program); return 0;
}
void FloatUniform(GLuint program,const char* name,float value) {
    glUniform1f(glGetUniformLocation(program,name),value);
}
}

bool PostProcessor::Allocate(Target& target,int width,int height) {
    glGenTextures(1,&target.texture);
    glBindTexture(GL_TEXTURE_2D,target.texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,width,height,0,GL_RGBA,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1,&target.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target.texture,0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    return target.texture && target.fbo && glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
}
bool PostProcessor::Initialize() {
    Shutdown();
    filterProgram=Program(FilterShader); compositeProgram=Program(CompositeShader);
    glGenVertexArrays(1,&vao);
    ready=filterProgram && compositeProgram && vao && Allocate(scene,1280,800) &&
        Allocate(soft[0],640,400) && Allocate(soft[1],640,400) &&
        Allocate(bloom[0],640,400) && Allocate(bloom[1],640,400);
    glBindFramebuffer(GL_FRAMEBUFFER,0); glBindTexture(GL_TEXTURE_2D,0);
    if(!ready) {
        std::cerr<<"HDR post-processing unavailable; using direct scene rendering.\n";
        Shutdown();
    }
    return ready;
}
void PostProcessor::Release(Target& target) {
    if(target.fbo) glDeleteFramebuffers(1,&target.fbo);
    if(target.texture) glDeleteTextures(1,&target.texture);
    target=Target{};
}
void PostProcessor::Shutdown() {
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    Release(scene);
    for(auto& target:soft) Release(target);
    for(auto& target:bloom) Release(target);
    if(vao) glDeleteVertexArrays(1,&vao);
    if(filterProgram) glDeleteProgram(filterProgram);
    if(compositeProgram) glDeleteProgram(compositeProgram);
    vao=filterProgram=compositeProgram=0; ready=false;
}
bool PostProcessor::BeginScene() {
    if(!ready || !settings.enabled) return false;
    glGetIntegerv(GL_VIEWPORT,viewport);
    glBindFramebuffer(GL_FRAMEBUFFER,scene.fbo);
    glViewport(0,0,1280,800);
    return true;
}
void PostProcessor::Filter(GLuint input,const Target& output,int mode,float dx,float dy) {
    glBindFramebuffer(GL_FRAMEBUFFER,output.fbo); glViewport(0,0,640,400);
    glUseProgram(filterProgram);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,input);
    glUniform1i(glGetUniformLocation(filterProgram,"source"),0);
    glUniform1i(glGetUniformLocation(filterProgram,"mode"),mode);
    glUniform2f(glGetUniformLocation(filterProgram,"direction"),dx,dy);
    FloatUniform(filterProgram,"threshold",settings.bloomThreshold);
    FloatUniform(filterProgram,"knee",settings.bloomKnee);
    glDrawArrays(GL_TRIANGLES,0,3);
}
void PostProcessor::Composite() {
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_FRAMEBUFFER_SRGB);
    glBindVertexArray(vao);
    if(settings.edgeBlur) {
        Filter(scene.texture,soft[0],1,2,0);
        Filter(soft[0].texture,soft[1],1,0,1);
        Filter(soft[1].texture,soft[0],1,1,0);
        Filter(soft[0].texture,soft[1],1,0,1);
    }
    if(settings.bloom) {
        Filter(scene.texture,bloom[0],0,0,0);
        for(int i=0;i<3;++i) {
            Filter(bloom[0].texture,bloom[1],1,1,0);
            Filter(bloom[1].texture,bloom[0],1,0,1);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
    glClearColor(.022f,.03f,.04f,1); glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(compositeProgram);
    const GLuint textures[]={scene.texture,settings.edgeBlur?soft[1].texture:scene.texture,
                             settings.bloom?bloom[0].texture:scene.texture};
    const char* samplers[]={"sceneImage","softImage","bloomImage"};
    for(int i=0;i<3;++i) {
        glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,textures[i]);
        glUniform1i(glGetUniformLocation(compositeProgram,samplers[i]),i);
    }
    FloatUniform(compositeProgram,"exposure",settings.exposure);
    FloatUniform(compositeProgram,"bloomStrength",settings.bloom?settings.bloomStrength:0);
    FloatUniform(compositeProgram,"vignetteStrength",settings.vignette?settings.vignetteStrength:0);
    FloatUniform(compositeProgram,"edgeBlurStrength",settings.edgeBlur?settings.edgeBlurStrength:0);
    glDrawArrays(GL_TRIANGLES,0,3);
    for(int i=2;i>=0;--i) { glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,0); }
    glBindVertexArray(0);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
}
