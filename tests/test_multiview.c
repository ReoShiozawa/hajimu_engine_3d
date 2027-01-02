/* 独立GPU表示面を隠しウィンドウ上で比較する。被写体は平面モザイクのみ。 */
#include "eng_3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#define REQUIRE(cond) do{if(!(cond)){fprintf(stderr,"line %d: %s\n",__LINE__,#cond);return 1;}}while(0)
static ENG_3D_ViewInstance row(int mesh,uint32_t id,float r,float g,float b,float x,float y) {
    ENG_3D_ViewInstance v={.mesh_id=mesh,.object_id=id,.tint={r,g,b,1}};
    v.model[0]=v.model[5]=v.model[10]=v.model[15]=1;
    v.model[12]=x;v.model[13]=y;return v;
}
int main(int argc,char** argv) {
    ENG_3D* c=eng3d_create_hidden(64,64); if(!c)return 2;
    printf("Renderer=%s; GL=%s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    const ENG_3D_DisplayVertex v[]={
        {{-.35f,-.35f,0},{0,0,1},{1,1,1,1}},{{.35f,-.35f,0},{0,0,1},{1,1,1,1}},
        {{.35f,.35f,0},{0,0,1},{1,1,1,1}},{{-.35f,.35f,0},{0,0,1},{1,1,1,1}}};
    uint32_t indices[]={0,1,2,0,2,3}, faces[]={901,901},edges[]={101,102,0,0,103,104},vert[]={11,12,13,14};
    int mesh=eng3d_mesh_indexed(c,v,4,indices,6); REQUIRE(mesh>0);
    REQUIRE(eng3d_mesh_semantics(c,mesh,faces,2,edges,6,vert,4));
    eng3d_cam_lookat(c,0,0,4,0,0,0); REQUIRE(eng3d_cam_ortho(c,2,.1f,10));
    ENG_3D_ViewCamera original, saved, candidate;
    REQUIRE(eng3d_view_camera_get(c,&original)&&original.ortho_height==2);
    ENG_3D_ViewOptions op={.mode=1};
    ENG_3D_ViewInstance a=row(mesh,17,1,0,0,0,0),b=row(mesh,23,0,1,0,0,0);
    ENG_3D_ViewStats stat; ENG_3D_MeshTransfer before,after;
    REQUIRE(eng3d_mesh_transfer(c,mesh,&before));
    REQUIRE(eng3d_view_render(c,96,96,&op,&a,1,&stat));
    uint32_t f0=eng3d_view_snapshot(c); REQUIRE(f0);
    unsigned char pixels[96*96*4],back[sizeof(pixels)];
    REQUIRE(eng3d_view_rgba(c,0,0,96,96,pixels,sizeof(pixels)));
    int slot=eng3d_view_create(c); REQUIRE(slot>0&&eng3d_view_active(c)==0);
    REQUIRE(eng3d_view_select(c,(uint32_t)slot));
    REQUIRE(eng3d_view_snapshot(c)==0 && !eng3d_view_rgba(c,0,0,96,96,back,sizeof(back)));
    REQUIRE(eng3d_view_camera_get(c,&saved)&&memcmp(&saved,&original,sizeof(saved))==0);
    /* 2面目のカメラのみを移動し、モード/サイズも別にする。 */
    REQUIRE(eng3d_cam_pan_px(c,96,24,0));
    REQUIRE(eng3d_view_camera_get(c,&candidate)&&memcmp(&candidate,&saved,sizeof(saved))!=0);
    ENG_3D_ViewCamera bad=candidate; bad.near_z=bad.far_z;
    REQUIRE(!eng3d_view_camera_restore(c,&bad));
    REQUIRE(eng3d_view_camera_get(c,&bad)&&memcmp(&bad,&candidate,sizeof(bad))==0);
    op.background[2]=.3f;op.background[3]=1;
    REQUIRE(eng3d_view_render(c,144,80,&op,&b,1,&stat)&&stat.draw_calls==1&&stat.instance_upload_bytes==sizeof(b));
    uint32_t f1=eng3d_view_snapshot(c); REQUIRE(f1 && f0!=f1);
    ENG_3D_ViewPick pick={.object_id=77};
    REQUIRE(!eng3d_view_pick_frame(c,f0,48,48,&pick)&&pick.object_id==77);
    REQUIRE(eng3d_view_pick_frame(c,f1,92,39,&pick)&&pick.object_id==23);
    REQUIRE(eng3d_view_pick_frame(c,f1,70,39,&pick)&&pick.object_id==0);
    REQUIRE(eng3d_view_select(c,0)&&eng3d_view_snapshot(c)==f0);
    REQUIRE(eng3d_view_camera_get(c,&saved)&&memcmp(&saved,&original,sizeof(saved))==0);
    REQUIRE(eng3d_view_rgba(c,0,0,96,96,back,sizeof(back))&&memcmp(back,pixels,sizeof(back))==0);
    REQUIRE(eng3d_view_pick_frame(c,f0,48,48,&pick)&&pick.object_id==17);
    ENG_3D_SemanticPick sem;
    REQUIRE(eng3d_view_semantic_pick_frame(c,f0,48,48,0,&sem)&&sem.face_id==901);
    /* 切替によるGPU mesh再転送は起きない。配置バッファも各ビューで保存。 */
    op=(ENG_3D_ViewOptions){.mode=1};
    REQUIRE(eng3d_view_render(c,96,96,&op,&a,1,&stat)&&stat.instance_upload_bytes==0);
    uint32_t f2=eng3d_view_snapshot(c); REQUIRE(f2!=f0);
    REQUIRE(!eng3d_view_pick_frame(c,f0,48,48,&pick));
    REQUIRE(eng3d_view_select(c,(uint32_t)slot));
    REQUIRE(eng3d_view_camera_get(c,&saved)&&memcmp(&saved,&candidate,sizeof(saved))==0);
    REQUIRE(eng3d_view_render(c,144,80,&op,&b,1,&stat)&&stat.instance_upload_bytes==0);
    b.tint[1]=.5f;
    REQUIRE(eng3d_view_render(c,144,80,&op,&b,1,&stat)&&stat.instance_upload_bytes==sizeof(b));
    REQUIRE(eng3d_mesh_transfer(c,mesh,&after)&&after.uploaded_bytes==before.uploaded_bytes);
    uint32_t old_second=eng3d_view_snapshot(c);
    REQUIRE(!eng3d_view_render(c,2048,2048,&op,&b,1,&stat)); /* 既定ビューもあるため上限超過 */
    REQUIRE(eng3d_view_snapshot(c)==old_second);
    REQUIRE(eng3d_view_camera_restore(c,&original));
    REQUIRE(eng3d_view_render(c,144,80,&op,&b,1,&stat));
    REQUIRE(eng3d_view_pick_frame(c,eng3d_view_snapshot(c),72,40,&pick)&&pick.object_id==23);
    REQUIRE(eng3d_view_select(c,0)&&eng3d_view_snapshot(c)==f2);
    REQUIRE(eng3d_mesh_update_vertices(c,mesh,0,v,1));
    REQUIRE(eng3d_view_snapshot(c)==0&&!eng3d_view_semantic_pick_frame(c,f2,48,48,0,&sem));
    REQUIRE(eng3d_view_select(c,(uint32_t)slot)&&eng3d_view_snapshot(c)==0);
    REQUIRE(eng3d_view_close(c,(uint32_t)slot)&&eng3d_view_active(c)==0&&!eng3d_view_select(c,(uint32_t)slot));
    uint32_t slots[7]; for(int i=0;i<7;++i) { slots[i]=eng3d_view_create(c); REQUIRE(slots[i]&&slots[i]!=(uint32_t)slot); }
    REQUIRE(eng3d_view_create(c)==0&&!eng3d_view_close(c,0));
    for(int i=0;i<7;++i) REQUIRE(eng3d_view_close(c,slots[i]));
    REQUIRE(eng3d_view_render(c,96,96,&op,&a,1,&stat));
    if(argc>1) REQUIRE(eng3d_view_save_png(c,argv[1]));
    REQUIRE(glGetError()==GL_NO_ERROR);
    printf("PASS independent cameras/modes, color/depth/semantic IDs, 36,864 retained RGBA bytes, shared geometry %llu bytes, 0/single-instance uploads, view quota and stale generations\n",
           (unsigned long long)before.uploaded_bytes);
    eng3d_destroy(c);
    c=eng3d_create_hidden(64,64);REQUIRE(c&&!eng3d_view_select(c,(uint32_t)slot));
    REQUIRE(eng3d_view_render(c,32,32,&op,NULL,0,&stat)&&eng3d_view_snapshot(c)!=f2);
    eng3d_destroy(c); return 0;
}
