#pragma once
#include "hd.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <stdio.h>

/* SDL's OpenGL 2 renderer owns the compatibility context. Load its functions
 * at runtime so portable builds continue to work without a GL library. */
#define HD_GL_API(X) \
    X(GLuint,CreateShader,(GLenum)) \
    X(void,ShaderSource,(GLuint,GLsizei,const GLchar *const *,const GLint *)) \
    X(void,CompileShader,(GLuint)) \
    X(void,GetShaderiv,(GLuint,GLenum,GLint *)) \
    X(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei *,GLchar *)) \
    X(void,DeleteShader,(GLuint)) \
    X(GLuint,CreateProgram,(void)) \
    X(void,AttachShader,(GLuint,GLuint)) \
    X(void,LinkProgram,(GLuint)) \
    X(void,GetProgramiv,(GLuint,GLenum,GLint *)) \
    X(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei *,GLchar *)) \
    X(void,DeleteProgram,(GLuint)) \
    X(void,UseProgram,(GLuint)) \
    X(GLint,GetUniformLocation,(GLuint,const GLchar *)) \
    X(void,Uniform2f,(GLint,GLfloat,GLfloat)) \
    X(void,GetIntegerv,(GLenum,GLint *)) \
    X(void,PushAttrib,(GLbitfield)) \
    X(void,PopAttrib,(void)) \
    X(void,ActiveTexture,(GLenum)) \
    X(void,Disable,(GLenum)) \
    X(void,Viewport,(GLint,GLint,GLsizei,GLsizei)) \
    X(void,Begin,(GLenum)) \
    X(void,Vertex2f,(GLfloat,GLfloat)) \
    X(void,End,(void)) \
    X(GLenum,GetError,(void))
static struct {
    bool tried;
    GLuint program;
    GLint pixel,crop;
#define HD_DECLARE(ret,fn,signature) ret (APIENTRY *fn) signature;
    HD_GL_API(HD_DECLARE)
#undef HD_DECLARE
} filter;

static GLuint compile_filter(GLenum stage,int count,const char **source) {
    GLuint shader=filter.CreateShader(stage);
    if (!shader) return 0;
    filter.ShaderSource(shader,count,source,NULL);
    filter.CompileShader(shader);
    GLint compiled=0;
    filter.GetShaderiv(shader,GL_COMPILE_STATUS,&compiled);
    if (!compiled) {
        char reason[512]={0};
        filter.GetShaderInfoLog(shader,sizeof reason,NULL,reason);
        fprintf(stderr,"Smooth 4X shader: %s\n",reason);
        filter.DeleteShader(shader);
        return 0;
    }
    return shader;
}

static bool start_filter(SDL_Renderer *r) {
    filter.tried=true;
    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(r,&info) || strcmp(info.name,"opengl") ||
        SDL_RenderFlush(r) || !SDL_GL_GetCurrentContext()) return false;
#define HD_LOAD(ret,fn,signature) if (!(filter.fn=SDL_GL_GetProcAddress("gl" #fn))) return false;
    HD_GL_API(HD_LOAD)
#undef HD_LOAD
    const char *vert[]={"#version 120\nvarying vec2 coord;"
        "void main(){ gl_Position=gl_Vertex; coord=gl_Vertex.xy*vec2(0.5,-0.5)+vec2(0.5); }"};
    const char *frag[]={"#version 120\nvarying vec2 coord; uniform vec2 pixel, crop;"
        "uniform sampler2D frameBuffer;"
        "vec4 readPixel(vec2 pos){ return texture2D(frameBuffer,clamp(pos,vec2(0.5),"
        "vec2(351.5,223.5))*pixel); }\n",
        eb_smooth_shader,
        "\nvoid main(){ gl_FragColor=scale4x(coord*vec2(crop.y,224.0)+vec2(crop.x,0.0)); }"};
    GLuint vs=compile_filter(GL_VERTEX_SHADER,1,vert);
    GLuint fs=compile_filter(GL_FRAGMENT_SHADER,3,frag);
    GLuint p=vs && fs ? filter.CreateProgram():0;
    if (p) {
        filter.AttachShader(p,vs);
        filter.AttachShader(p,fs);
        filter.LinkProgram(p);
    }
    if (vs) filter.DeleteShader(vs);
    if (fs) filter.DeleteShader(fs);
    if (!p) return false;
    GLint linked=0;
    filter.GetProgramiv(p,GL_LINK_STATUS,&linked);
    filter.pixel=filter.GetUniformLocation(p,"pixel");
    filter.crop=filter.GetUniformLocation(p,"crop");
    if (!linked || filter.pixel<0 || filter.crop<0) {
        char reason[512]={0};
        filter.GetProgramInfoLog(p,sizeof reason,NULL,reason);
        fprintf(stderr,"Smooth 4X link: %s\n",reason);
        filter.DeleteProgram(p);
        return false;
    }
    filter.program=p;
    return true;
}

static void close_filter(void) {
    if (filter.program) filter.DeleteProgram(filter.program);
    filter.program=0;
}

static bool draw_filter(SDL_Renderer *r,SDL_Texture *frame,SDL_Rect src,SDL_Rect dst,int height) {
    if (!filter.tried) start_filter(r);
    if (!filter.program || SDL_RenderFlush(r)) return false;
    GLint old=0;
    filter.GetIntegerv(GL_CURRENT_PROGRAM,&old);
    filter.PushAttrib(GL_VIEWPORT_BIT|GL_TEXTURE_BIT|GL_COLOR_BUFFER_BIT|GL_ENABLE_BIT|GL_CURRENT_BIT);
    filter.ActiveTexture(GL_TEXTURE0);
    float tw=0,th=0;
    bool bound=SDL_GL_BindTexture(frame,&tw,&th)==0;
    bool valid=bound && tw>0 && th>0 && tw<=1 && th<=1;
    if (valid) {
        filter.Disable(GL_BLEND);
        filter.Disable(GL_SCISSOR_TEST);
        filter.Viewport(dst.x,height-dst.y-dst.h,dst.w,dst.h);
        filter.UseProgram(filter.program);
        filter.Uniform2f(filter.pixel,tw/EB_WIDTH,th/EB_HEIGHT);
        filter.Uniform2f(filter.crop,(float)src.x,(float)src.w);
        filter.Begin(GL_TRIANGLE_STRIP);
        filter.Vertex2f(-1,-1);filter.Vertex2f(1,-1);
        filter.Vertex2f(-1,1);filter.Vertex2f(1,1);
        filter.End();
        filter.UseProgram((GLuint)old);
        valid=filter.GetError()==GL_NO_ERROR;
    }
    if (bound) SDL_GL_UnbindTexture(frame);
    filter.PopAttrib();
    if (!valid) close_filter();
    return valid;
}
#undef HD_GL_API
