/* Independent host window/context plus hidden rendering context. */
#include <SDL2/SDL.h>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#include <OpenGL/OpenGL.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#endif
#include <stdio.h>
#ifdef ENGINE_CONTEXT_3D
#include "eng_3d.h"
#else
#include "eng_render.h"
#endif
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);++failures;}}while(0)
int main(void) {
    int failures=0;
    if(SDL_InitSubSystem(SDL_INIT_VIDEO|SDL_INIT_EVENTS)!=0)return 2;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window* host=SDL_CreateWindow("Host GL",0,0,64,64,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    if(!host)return 2;
    SDL_GLContext gl=SDL_GL_CreateContext(host);if(!gl)return 2;
#ifdef __APPLE__
    CGLContextObj native_host=CGLGetCurrentContext();
#endif
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    unsigned char reference[]={7,123,201,255},pixel[4]={0};
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,reference);
#ifdef ENGINE_CONTEXT_3D
    ENG_3D* engine=eng3d_create_hidden(64,64);if(!engine)return 2;
    CHECK(SDL_GL_GetCurrentContext()!=gl);
    ENG_3D_ViewOptions opt={.background={0,0,0,0},.mode=1};
    ENG_3D_ViewStats stat;
    for(int pass=0;pass<3;++pass) {
        CHECK(SDL_GL_MakeCurrent(host,gl)==0);
        CHECK(!eng3d_view_render(engine,16,16,&opt,NULL,0,&stat));
        CHECK(eng3d_make_current(engine));
        opt.background[0]=(float)pass*.5f;opt.background[3]=1;
        CHECK(eng3d_view_render(engine,16,16,&opt,NULL,0,&stat));
        CHECK(eng3d_view_rgba(engine,0,0,1,1,pixel,4));
        CHECK(pixel[0]>=(unsigned)(pass*127)&&pixel[0]<=(unsigned)(pass*128)&&pixel[3]==255);
    }
#ifdef __APPLE__
    /* Cocoa/CGLだけでbindするとSDLのTLSはengineのまま。 */
    CHECK(CGLSetCurrentContext(native_host)==kCGLNoError);
    CHECK(SDL_GL_GetCurrentContext()!=gl);
    CHECK(!eng3d_view_render(engine,16,16,&opt,NULL,0,&stat));
    CHECK(eng3d_make_current(engine)&&CGLGetCurrentContext()!=native_host);
    CHECK(eng3d_view_render(engine,16,16,&opt,NULL,0,&stat));
#endif
    CHECK(SDL_GL_MakeCurrent(host,gl)==0);
    eng3d_destroy(engine); /* hostのGL名を削除しない */
#else
    ENG_Renderer* engine=eng_create_hidden(64,64);if(!engine)return 2;
    CHECK(SDL_GL_GetCurrentContext()!=gl);ENG_TexID fbo=eng_target_create(engine,16,16);CHECK(fbo>0);
    for(int pass=0;pass<3;++pass){
        CHECK(SDL_GL_MakeCurrent(host,gl)==0);
        CHECK(!eng_target_begin(engine,fbo,0,0,0,1));
        CHECK(eng_make_current(engine));
        CHECK(eng_target_begin(engine,fbo,(float)pass*.5f,0,0,1));
        CHECK(eng_target_end(engine));CHECK(eng_target_read(engine,fbo,0,0,1,1,pixel,4));
        CHECK(pixel[0]>=(unsigned)(127*pass)&&pixel[0]<=(unsigned)(128*pass)&&pixel[3]==255);
    }
#ifdef __APPLE__
    CHECK(CGLSetCurrentContext(native_host)==kCGLNoError);
    CHECK(SDL_GL_GetCurrentContext()!=gl);
    CHECK(!eng_target_begin(engine,fbo,0,0,0,1));
    CHECK(eng_make_current(engine)&&CGLGetCurrentContext()!=native_host);
    CHECK(eng_target_begin(engine,fbo,1,0,0,1));CHECK(eng_target_end(engine));
#endif
    CHECK(SDL_GL_MakeCurrent(host,gl)==0);
    eng_destroy(engine);
#endif
    CHECK(SDL_GL_GetCurrentContext()==gl&&SDL_WasInit(SDL_INIT_VIDEO)!=0);
#ifdef __APPLE__
#ifdef ENGINE_CONTEXT_3D
    engine=eng3d_create_hidden(64,64);CHECK(engine!=NULL);
    CHECK(CGLSetCurrentContext(native_host)==kCGLNoError);eng3d_destroy(engine);
#else
    engine=eng_create_hidden(64,64);CHECK(engine!=NULL);
    CHECK(CGLSetCurrentContext(native_host)==kCGLNoError);eng_destroy(engine);
#endif
    CHECK(CGLGetCurrentContext()==native_host&&SDL_WasInit(SDL_INIT_VIDEO)!=0);
    CHECK(SDL_GL_MakeCurrent(host,gl)==0);
#endif
    glBindTexture(GL_TEXTURE_2D,tex);glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
    for(int k=0;k<4;++k)CHECK(pixel[k]==reference[k]);
    CHECK(glGetError()==GL_NO_ERROR);glDeleteTextures(1,&tex);SDL_GL_DeleteContext(gl);SDL_DestroyWindow(host);
    SDL_QuitSubSystem(SDL_INIT_VIDEO|SDL_INIT_EVENTS);return failures!=0;
}
