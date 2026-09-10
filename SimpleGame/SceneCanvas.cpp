#include "stdafx.h"
#include "SceneCanvas.h"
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
Color Ink(int r, int g, int b, float alpha) { return {r/255.f,g/255.f,b/255.f,alpha}; }
Color Dim(Color c, float s) { return {c.r*s,c.g*s,c.b*s,c.a}; }
Color Emissive(Color c, float energy)
{
    auto boost=[energy](float value) {
        float linear=value<=.04045f ? value/12.92f : std::pow((value+.055f)/1.055f,2.4f);
        linear*=(std::max)(0.f,energy);
        return linear<=.0031308f ? linear*12.92f : 1.055f*std::pow(linear,1.f/2.4f)-.055f;
    };
    return {boost(c.r),boost(c.g),boost(c.b),c.a};
}

namespace
{
GLuint Compile(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char log[2048] = {};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::cerr << "Scene shader: " << log << '\n';
    glDeleteShader(shader);
    return 0;
}
}

bool SceneCanvas::Initialize()
{
    const char* vs = "#version 330 core\n"
        "layout(location=0) in vec2 pos; layout(location=1) in vec2 uv;"
        "layout(location=2) in vec4 color; out vec2 texCoord; out vec4 tint;"
        "void main(){gl_Position=vec4(pos.x/640.0-1.0,1.0-pos.y/400.0,0,1);texCoord=uv;tint=color;}";
    const char* fs = "#version 330 core\n"
        "in vec2 texCoord; in vec4 tint; uniform sampler2D image; out vec4 pixel;"
        "uniform bool linearOutput;"
        "void main(){pixel=tint*texture(image,texCoord);"
        "if(linearOutput) pixel.rgb=mix(pixel.rgb/12.92,"
        "pow(max((pixel.rgb+0.055)/1.055,vec3(0.0)),vec3(2.4)),"
        "step(vec3(0.04045),pixel.rgb));}";
    GLuint v = Compile(GL_VERTEX_SHADER, vs), f = Compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f)
    {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return false;
    }
    program = glCreateProgram();
    glAttachShader(program, v); glAttachShader(program, f);
    glLinkProgram(program);
    glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[2048] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "Scene link: " << log << '\n';
        Shutdown(); return false;
    }
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
    glBindVertexArray(0);
    glGenTextures(1, &white); glBindTexture(GL_TEXTURE_2D, white);
    unsigned char pixel[] = {255,255,255,255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glUseProgram(program); glUniform1i(glGetUniformLocation(program, "image"), 0);
    linearLocation=glGetUniformLocation(program,"linearOutput");
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    vertices.reserve(100000);
    return vao && vbo && white;
}

void SceneCanvas::Shutdown()
{
    for (const auto& item : labels) glDeleteTextures(1, &item.second.texture);
    labels.clear(); vertices.clear();
    if (white) glDeleteTextures(1, &white);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    if (program) glDeleteProgram(program);
    white = vbo = vao = program = activeTexture = 0;
    linearLocation=-1; linearOutput=false;
}

void SceneCanvas::Resize(int w, int h)
{
    w = (std::max)(1, w); h = (std::max)(1, h);
    float s = (std::min)(w/1280.f, h/800.f);
    int width = (std::max)(1, int(1280*s)), height = (std::max)(1, int(800*s));
    glViewport((w-width)/2, (h-height)/2, width, height);
}

void SceneCanvas::Begin()
{
    glDisable(GL_FRAMEBUFFER_SRGB); // Explicit transfer functions, including sharp SDR UI.
    if(linearOutput) glClearColor(.001703f,.002322f,.003096f,1.f);
    else glClearColor(.022f,.03f,.04f,1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    vertices.clear(); activeTexture = white;
}

void SceneCanvas::SetLinearOutput(bool enabled)
{
    if(linearOutput==enabled) return;
    Flush(); linearOutput=enabled;
}

void SceneCanvas::SelectTexture(GLuint texture)
{
    if (activeTexture == texture) return;
    Flush(); activeTexture = texture;
}

void SceneCanvas::Flush()
{
    if (vertices.empty()) return;
    glUseProgram(program); glActiveTexture(GL_TEXTURE0);
    glUniform1i(linearLocation,linearOutput?1:0);
    glBindTexture(GL_TEXTURE_2D, activeTexture);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size()*sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glBindVertexArray(0); vertices.clear();
}

void SceneCanvas::Triangle(Vec2 a, Vec2 b, Vec2 c, Color color)
{
    SelectTexture(white);
    for (Vec2 p : {a,b,c}) vertices.push_back({p,{0,0},color});
}
void SceneCanvas::Quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color)
{
    Triangle(a,b,c,color); Triangle(a,c,d,color);
}
void SceneCanvas::Rect(float x,float y,float w,float h,Color c)
{
    Quad({x,y},{x+w,y},{x+w,y+h},{x,y+h},c);
}
void SceneCanvas::Line(Vec2 a,Vec2 b,float width,Color c)
{
    float dx=b.x-a.x, dy=b.y-a.y, len=std::sqrt(dx*dx+dy*dy);
    if (len<.001f) return;
    Vec2 n={-dy/len*width*.5f,dx/len*width*.5f};
    Quad({a.x+n.x,a.y+n.y},{b.x+n.x,b.y+n.y},{b.x-n.x,b.y-n.y},{a.x-n.x,a.y-n.y},c);
}
void SceneCanvas::Oval(Vec2 p,float rx,float ry,Color c)
{
    for (int i=0;i<24;++i)
    {
        float a=i*.261799388f,b=(i+1)*.261799388f;
        Triangle(p,{p.x+std::cos(a)*rx,p.y+std::sin(a)*ry},
            {p.x+std::cos(b)*rx,p.y+std::sin(b)*ry},c);
    }
}
SceneCanvas::Label SceneCanvas::Rasterize(const std::wstring& text,int size,int maxWidth,bool bold)
{
    Label label;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return label;
    HFONT font = CreateFontW(-size,0,0,0,bold ? FW_BOLD : FW_NORMAL,FALSE,FALSE,FALSE,
        DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
        DEFAULT_PITCH,L"Malgun Gothic");
    if (!font) { DeleteDC(dc); return label; }
    HGDIOBJ previousFont = SelectObject(dc,font);
    RECT rect = {0,0,maxWidth,0};
    UINT flags = DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL;
    DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&rect,flags|DT_CALCRECT);
    label.width = (std::max)(1, static_cast<int>(rect.right + 2));
    label.height = (std::max)(1, static_cast<int>(rect.bottom + 2));
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = label.width;
    info.bmiHeader.biHeight = -label.height; // Top-down DIB, matching the screen UVs.
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if (bitmap && bits)
    {
        HGDIOBJ previousBitmap = SelectObject(dc,bitmap);
        const std::size_t count = std::size_t(label.width)*label.height*4;
        auto bytes = static_cast<unsigned char*>(bits);
        std::fill(bytes,bytes+count,0);
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,0x00ffffff);
        rect = {0,0,label.width,label.height};
        DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&rect,flags);
        GdiFlush();
        std::vector<unsigned char> pixels(count,255);
        for(std::size_t i=0;i<count;i+=4)
            pixels[i+3] = (std::max)(bytes[i],(std::max)(bytes[i+1],bytes[i+2]));
        glGenTextures(1,&label.texture); glBindTexture(GL_TEXTURE_2D,label.texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,label.width,label.height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        SelectObject(dc,previousBitmap);
    }
    if (bitmap) DeleteObject(bitmap);
    SelectObject(dc,previousFont); DeleteObject(font); DeleteDC(dc);
    return label;
}

void SceneCanvas::Text(float x,float y,const std::wstring& text,int size,Color color,int maxWidth,bool bold)
{
    if(text.empty()) return;
    LabelKey key(text,size,maxWidth,bold);
    auto found=labels.find(key);
    if(found==labels.end())
    {
        Flush();
        // Bounds GPU text memory even when HUD values and dialogue keep changing.
        if(labels.size()>=192)
        {
            for(const auto& entry:labels) glDeleteTextures(1,&entry.second.texture);
            labels.clear(); activeTexture=white;
        }
        Label label=Rasterize(text,size,maxWidth,bold);
        if(!label.texture) { textFailed=true; return; }
        found=labels.emplace(key,label).first;
    }
    const Label& label=found->second;
    SelectTexture(label.texture);
    float w=float(label.width),h=float(label.height);
    vertices.push_back({{x,y},{0,0},color});
    vertices.push_back({{x+w,y},{1,0},color});
    vertices.push_back({{x+w,y+h},{1,1},color});
    vertices.push_back({{x,y},{0,0},color});
    vertices.push_back({{x+w,y+h},{1,1},color});
    vertices.push_back({{x,y+h},{0,1},color});
}
}
