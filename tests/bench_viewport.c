/* Manual bounded benchmark. Reports wall time including glFinish, not a product SLO. */
#include "eng_3d.h"
#include <SDL2/SDL.h>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/resource.h>
static int cmp(const void* x,const void* y){double a=*(const double*)x,b=*(const double*)y;return (a>b)-(a<b);}
int main(void){
    ENG_3D* c=eng3d_create_hidden(64,64);if(!c)return 2;
    int mesh=eng3d_mesh_cube(c,.8f,.8f,.8f);ENG_3D_ViewInstance* v=calloc(4096,sizeof(*v));
    if(!mesh||!v)return 2;
    eng3d_cam_lookat(c,0,0,100,0,0,0);eng3d_cam_ortho(c,64,.1f,200);
    for(int i=0;i<4096;++i){
        v[i].mesh_id=mesh;v[i].object_id=i+1;
        for(int j=0;j<4;++j){v[i].model[j*5]=1;v[i].tint[j]=1;}
        v[i].model[12]=i%64-31.5f;v[i].model[13]=31.5f-i/64;
    }
    ENG_3D_ViewOptions o={.mode=1,.backface_cull=true};
    double time[60];ENG_3D_ViewStats s;uint64_t freq=SDL_GetPerformanceFrequency();
    for(int i=-5;i<60;++i){
        uint64_t start=SDL_GetPerformanceCounter();
        if(!eng3d_view_render(c,1024,1024,&o,v,4096,&s))return 1;
        glFinish();double ms=(double)(SDL_GetPerformanceCounter()-start)/freq*1000;
        if(i>=0)time[i]=ms;
    }
    qsort(time,60,sizeof(time[0]),cmp);struct rusage usage;getrusage(RUSAGE_SELF,&usage);
#ifdef __APPLE__
    double rss=usage.ru_maxrss/1048576.;
#else
    double rss=usage.ru_maxrss/1024.;
#endif
    printf("Renderer=%s, 4096 cubes 1024², frames=60, p50=%.3fms, p95=%.3fms, draw_calls=%u, instance_upload=%lluB, target=%lluB, process_peak_RSS=%.1fMiB\n",
           glGetString(GL_RENDERER),time[29],time[56],s.draw_calls,(unsigned long long)s.instance_upload_bytes,
           (unsigned long long)s.target_bytes,rss);
    free(v);eng3d_destroy(c);return 0;
}
