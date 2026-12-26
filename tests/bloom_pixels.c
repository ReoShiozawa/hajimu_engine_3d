/*
 * Off-screen pixel assertions for engine_3d's real OpenGL bloom shaders.
 * Build the engine separately with its ordinary C flags, adding
 * -DSDL_GL_SwapWindow=bloom_test_present to capture the backbuffer BEFORE
 * presenting it (GL_FRONT readback is unreliable for composited desktops).
 * See tests/run_bloom.sh. A working OpenGL 3.3 device/display is required.
 */
#include <SDL2/SDL.h>
#ifdef __APPLE__
#  define GL_SILENCE_DEPRECATION
#  include <OpenGL/gl3.h>
#else
#  define GL_GLEXT_PROTOTYPES 1
#  include <GL/gl.h>
#  include <GL/glext.h>
#endif
#include "eng_3d.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH=128, HEIGHT=96 };
static unsigned char capture[WIDTH*HEIGHT*3];
static int failures;

void bloom_test_present(SDL_Window *window) {
    (void)window;
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(0,0,WIDTH,HEIGHT,GL_RGB,GL_UNSIGNED_BYTE,capture);
}
static int red(int x,int y) { return capture[3*(y*WIDTH+x)]; }
static void check(int ok,const char *name) {
    printf("%s %s\n",ok?"PASS":"FAIL", name); if(!ok) ++failures;
}
static void patch(int x,int y,int w,int h,float v) {
    glEnable(GL_SCISSOR_TEST); glScissor(x,y,w,h);
    glClearColor(v,v,v,1); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST);
}
/* Impulse and thin lines with known luminance: isolate the postprocessor
 * from rasterization, MSAA, camera setup, and mesh and material choices. */
static void render(ENG_3D *ctx,float cutoff,float strength) {
    eng3d_bloom_threshold(ctx,cutoff); eng3d_bloom_intensity(ctx,strength);
    eng3d_begin(ctx,0,0,0);
    patch(20,24,24,32,0.25f); patch(80,64,1,1,0.95f);
    patch(0,12,2,2,0.95f);
    eng3d_end(ctx);
}
/* Tightly packed three-channel PPM, deliberately 3*3=9 bytes per row.
 * The 2D loader flips Y; the cubemap loader must NOT flip it. */
static int check_texels(GLenum target,const unsigned char *input,int flip) {
    unsigned char rgb[27];
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glGetTexImage(target,0,GL_RGB,GL_UNSIGNED_BYTE,rgb);
    for(int y=0;y<3;y++) if(memcmp(rgb+9*y,input+9*(flip?2-y:y),9)!=0) return 0;
    return 1;
}
static void textures(ENG_3D *ctx,const char *path) {
    unsigned char raw[27]; for (int i=0;i<27;i++) raw[i]=(unsigned char)(1+7*i);
    FILE *fp=fopen(path,"wb");
    if(!fp){check(0,"create image fixture"); return;}
    fputs("P6\n3 3\n255\n",fp); fwrite(raw,1,sizeof raw,fp); fclose(fp);
    GLint unpack=0; glPixelStorei(GL_UNPACK_ALIGNMENT,8);
    int id=eng3d_tex_load(ctx,path);
    check(id>0 && check_texels(GL_TEXTURE_2D,raw,1),"tight RGB rows survive 2D upload");
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);
    check(unpack==8,"2D loader restores caller's unpack state");
    if(id>0) eng3d_tex_destroy(ctx,id);
    int ok=eng3d_skybox_load(ctx,path,path,path,path,path,path);
    for(int i=0;ok && i<6;i++) ok=check_texels(GL_TEXTURE_CUBE_MAP_POSITIVE_X+i,raw,0);
    check(ok,"all six odd-width RGB cubemap faces preserve their pixels");
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);
    check(unpack==8,"cubemap loader restores caller's unpack state");
    glPixelStorei(GL_UNPACK_ALIGNMENT,4);
}
int main(int argc,char **argv) {
    ENG_3D *ctx=eng3d_create("engine_3d: bloom pixel test",WIDTH,HEIGHT);
    if(!ctx) { fprintf(stderr,"Need SDL2 and a working OpenGL 3.3 display.\n"); return 2; }
    if(argc!=2){fprintf(stderr,"Need temporary fixture path.\n"); eng3d_destroy(ctx); return 2;}
    textures(ctx,argv[1]);
    eng3d_bloom_enable(ctx,true);
    render(ctx,0.5f,0.0f);
    const int edge=red(43,40), inside=red(29,40), dark=red(44,40);
    check(inside>65 && abs(inside-edge)<=2 && dark<=2,"zero glow leaves the tone-mapped edge sharp");
    render(ctx,0.5f,1.0f);
    const int hx=red(81,64), hy=red(80,65);
    check(red(44,40)<=2,"a sub-threshold patch produces no glow");
    check(hx>=8 && hy>=8 && abs(hx-hy)<=3,"one bright pixel has a symmetric two-axis halo");
    check(red(WIDTH-1,12)<=2,"bright edge does not wrap to the opposite edge");
    render(ctx,1.1f,1.0f);
    check(red(81,64)<=2 && red(80,65)<=2,"raising the threshold removes the halo");
    printf("zero edge/inside/dark=%d/%d/%d, halo(X/Y)=%d/%d\n",edge,inside,dark,hx,hy);
    check(glGetError()==GL_NO_ERROR,"no GL errors during the real render");
    eng3d_destroy(ctx);
    return failures ? 1 : 0;
}
