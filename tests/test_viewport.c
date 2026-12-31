/* GPUの色・整数ID・深度と実際の4096配置を検証。シェーダーのmockではない。 */
#include "eng_3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); ++failures; } } while(0)
static ENG_3D_ViewInstance place(ENG_3D_MeshID id,uint32_t object,float x,float y,float z,float scale) {
    ENG_3D_ViewInstance v={.mesh_id=id,.object_id=object,.tint={1,1,1,1}};
    v.model[0]=v.model[4*1+1]=v.model[4*2+2]=scale; v.model[15]=1;
    v.model[12]=x; v.model[13]=y; v.model[14]=z; return v;
}
int main(int argc,char** argv) {
    int failures=0;
    ENG_3D* ctx=eng3d_create("Offscreen viewport tests",128,128); if(!ctx) return 2;
    printf("renderer %s\n",glGetString(GL_RENDERER));
    ENG_3D_DisplayVertex verts[]={
        {{-.5,-.5,0},{0,0,1},{1,1,1,1}},{{.5,-.5,0},{0,0,1},{1,1,1,1}},
        {{.5,.5,0},{0,0,1},{1,1,1,1}},{{-.5,.5,0},{0,0,1},{1,1,1,1}}};
    const uint32_t indices[]={0,1,2,0,2,3};
    ENG_3D_MeshID mesh=eng3d_mesh_indexed(ctx,verts,4,indices,6); CHECK(mesh>0);
    ENG_3D_SurfaceVertex surface[]={{{0,0},{1,0,0,1}},{{1,0},{1,0,0,1}},
        {{1,1},{1,0,0,1}},{{0,1},{1,0,0,1}}};
    CHECK(!eng3d_mesh_surface(ctx,mesh,1,surface,1));
    CHECK(eng3d_mesh_surface(ctx,mesh,0,surface,4));
    surface[2].tangent[3]=-1;
    CHECK(eng3d_mesh_surface(ctx,mesh,2,surface+2,1));
    surface[2].tangent[0]=NAN;
    CHECK(!eng3d_mesh_surface(ctx,mesh,2,surface+2,1));
    ENG_3D_SurfaceGroup g[]={
        {.first_triangle=0,.count=1,.rgba={1,0,0,1},.metallic=.4,.roughness=.3},
        {.first_triangle=1,.count=1,.rgba={0,1,0,1},.metallic=0,.roughness=.7}};
    CHECK(eng3d_mesh_materials(ctx,mesh,g,2)); CHECK(!eng3d_mesh_materials(ctx,mesh,g,1));
    eng3d_cam_lookat(ctx,0,0,4,0,0,0); CHECK(eng3d_cam_ortho(ctx,4,.1f,10));
    ENG_3D_ViewOptions opt={.mode=1,.backface_cull=true};
    ENG_3D_ViewInstance v[]={place(mesh,100,-.7f,0,0,1),place(mesh,200,.7f,0,0,1),
                            place(mesh,300,.7f,0,1,1),place(mesh,400,200,0,0,1)};
    ENG_3D_ViewStats stats={0};
    glViewport(4,5,100,101); glEnable(GL_BLEND); glDisable(GL_DEPTH_TEST); glEnable(GL_SCISSOR_TEST);
    glScissor(0,0,2,2); glActiveTexture(GL_TEXTURE2);
    GLuint pbo; glGenBuffers(1,&pbo); glBindBuffer(GL_PIXEL_PACK_BUFFER,pbo);
    glBufferData(GL_PIXEL_PACK_BUFFER,64,NULL,GL_STREAM_READ); glPixelStorei(GL_PACK_ROW_LENGTH,5);
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats));
    CHECK(stats.visible_instances==3 && stats.draw_calls==2 && stats.instance_upload_bytes==3*sizeof(*v));
    ENG_3D_ViewPick pick; unsigned char pixel[4];
    CHECK(eng3d_view_pick(ctx,48,72,&pick) && pick.object_id==100 && pick.triangle==0);
    CHECK(eng3d_view_pick(ctx,32,56,&pick) && pick.object_id==100 && pick.triangle==1);
    CHECK(eng3d_view_pick(ctx,94,72,&pick) && pick.object_id==300 && pick.triangle==0);
    CHECK(pick.depth>0 && pick.depth<1);
    CHECK(eng3d_view_rgba(ctx,48,72,1,1,pixel,4) && pixel[0]>250 && pixel[1]<4 && pixel[3]==255);
    CHECK(eng3d_view_rgba(ctx,32,56,1,1,pixel,4) && pixel[1]>250 && pixel[0]<4);
    CHECK(eng3d_view_rgba(ctx,2,2,1,1,pixel,4) && pixel[3]==0);
    CHECK(eng3d_view_pick(ctx,0,0,&pick) && !pick.object_id && fabsf(pick.depth-1)<.00001);
    CHECK(!eng3d_view_rgba(ctx,127,127,2,1,pixel,4));
    double world[3]; CHECK(eng3d_view_world(ctx,94,72,world) && fabs(world[2]-1)<1e-5);
    uint32_t selected[3];
    CHECK(eng3d_view_objects(ctx,0,0,128,128,selected,3)==2 && selected[0]==100 && selected[1]==300);
    CHECK(eng3d_view_objects(ctx,0,0,128,128,selected,1)==-1);
    ENG_3D_ViewFeature feature;
    CHECK(eng3d_view_feature(ctx,56,78,4,&feature) && feature.kind==2 && feature.vertex_a==1);
    CHECK(eng3d_view_feature(ctx,44,79,3,&feature) && feature.kind==1);
    if(argc==4) { CHECK(eng3d_view_save_png(ctx,argv[3])); CHECK(!eng3d_view_save_png(ctx,argv[3])); }
    GLint viewport[4],active,pack,row;
    glGetIntegerv(GL_VIEWPORT,viewport); glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack); glGetIntegerv(GL_PACK_ROW_LENGTH,&row);
    CHECK(viewport[0]==4 && viewport[1]==5 && viewport[2]==100 && viewport[3]==101);
    CHECK(active==GL_TEXTURE2 && (GLuint)pack==pbo && row==5);
    CHECK(glIsEnabled(GL_BLEND) && !glIsEnabled(GL_DEPTH_TEST) && glIsEnabled(GL_SCISSOR_TEST));
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats) && stats.instance_upload_bytes==0);
    v[2].tint[1]=.25f;
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats) && stats.instance_upload_bytes==sizeof(*v));
    opt.clip_enabled=true; opt.clip_plane[0]=1;
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats));
    CHECK(eng3d_view_pick(ctx,48,72,&pick) && !pick.object_id);
    CHECK(eng3d_view_pick(ctx,94,72,&pick) && pick.object_id==300);
    opt.clip_enabled=false;
    opt.mode=0;
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats));
    CHECK(eng3d_view_rgba(ctx,48,72,1,1,pixel,4) && pixel[0]>0 && pixel[3]==255);
    opt.mode=3;
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats) && stats.draw_calls==4);
    CHECK(eng3d_view_rgba(ctx,94,72,1,1,pixel,4) && pixel[0]>245 && pixel[3]>110 && pixel[3]<135);
    CHECK(eng3d_view_pick(ctx,94,72,&pick) && pick.object_id==300);
    opt.mode=4; CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats) && stats.draw_calls==4);
    CHECK(eng3d_view_pick(ctx,48,72,&pick) && pick.object_id==100);
    opt.mode=1;
    double anchor[3];
    CHECK(eng3d_view_world(ctx,94,72,anchor));
    CHECK(eng3d_cam_zoom_at(ctx,128,128,94.5f,72.5f,1.5f));
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats));
    CHECK(eng3d_view_world(ctx,94,72,world) && fabs(world[0]-anchor[0])<1e-5 && fabs(world[1]-anchor[1])<1e-5);
    CHECK(eng3d_cam_pan_px(ctx,128,10,-5)); CHECK(eng3d_cam_orbit(ctx,30,15));
    CHECK(eng3d_cam_standard(ctx,4)); CHECK(eng3d_cam_fit(ctx,(ENG_3D_AABB){{-1,-1,-1},{1,1,1}},1,1.2f));
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,4,&stats));
    double t;
    CHECK(eng3d_drag_axis((float[]){0,0,0},(float[]){1,0,0},(float[]){3,0,5},(float[]){0,0,-1},&t) && fabs(t-3)<1e-12);
    CHECK(!eng3d_drag_axis((float[]){0,0,0},(float[]){1,0,0},(float[]){3,0,5},(float[]){1,0,0},&t));
    CHECK(eng3d_drag_plane((float[]){0,0,0},(float[]){0,0,1},(float[]){3,4,5},(float[]){0,0,-2},world) &&
          world[0]==3 && world[1]==4 && world[2]==0);
    eng3d_cam_lookat(ctx,0,0,4,0,0,0);
    CHECK(eng3d_cam_ortho(ctx,4,.1f,10));
    /* UVとnormal mapがシェーダに実際に届くことを色から確認。 */
    if(argc>=3) {
        int albedo=eng3d_tex_load(ctx,argv[1]),normal=eng3d_tex_load(ctx,argv[2]);
        CHECK(albedo>0 && normal>0);
        ENG_3D_SurfaceGroup material={.count=2,.rgba={1,1,1,1},.roughness=.5f,.albedo=albedo};
        CHECK(eng3d_mesh_materials(ctx,mesh,&material,1));
        ENG_3D_ViewInstance one=place(mesh,900,0,0,0,1);
        opt.mode=1;
        CHECK(eng3d_view_render(ctx,128,128,&opt,&one,1,&stats));
        CHECK(eng3d_view_rgba(ctx,56,56,1,1,pixel,4));
        unsigned char texel[4]; memcpy(texel,pixel,4);
        CHECK(eng3d_view_rgba(ctx,72,56,1,1,pixel,4) && memcmp(pixel,texel,3)!=0);
        material.albedo=0;CHECK(eng3d_mesh_materials(ctx,mesh,&material,1));
        eng3d_ambient(ctx,0,0,0);eng3d_dir_light(ctx,0,0,-1,1,1,1);
        opt.mode=0;
        CHECK(eng3d_view_render(ctx,128,128,&opt,&one,1,&stats));
        CHECK(eng3d_view_rgba(ctx,70,70,1,1,pixel,4)); unsigned before=pixel[0];
        material.normal_map=normal;CHECK(eng3d_mesh_materials(ctx,mesh,&material,1));
        CHECK(eng3d_view_render(ctx,128,128,&opt,&one,1,&stats));
        CHECK(eng3d_view_rgba(ctx,70,70,1,1,pixel,4) && before>100 && pixel[0]+40<before);
        eng3d_tex_destroy(ctx,normal);eng3d_tex_destroy(ctx,albedo);
    }
    /* 4096配置の一括描画と端点・中央ID、個別配置の更新量。 */
    CHECK(eng3d_mesh_materials(ctx,mesh,NULL,0));
    ENG_3D_ViewInstance* many=malloc(4096*sizeof(*many));
    CHECK(many!=NULL);
    if(many) {
        opt.mode=1; eng3d_cam_ortho(ctx,64,.1f,10);
        for (int i=0;i<4096;++i) many[i]=place(mesh,(uint32_t)(i+1),(i%64)-31.5f,31.5f-(i/64),0,.8f);
        CHECK(eng3d_view_render(ctx,512,512,&opt,many,4096,&stats));
        CHECK(stats.draw_calls==1 && stats.visible_instances==4096 && stats.instance_upload_bytes==4096*sizeof(*many));
        for(int i=0;i<4096;i+=61) {
            CHECK(eng3d_view_pick(ctx,i%64*8+4,i/64*8+4,&pick) && pick.object_id==(uint32_t)i+1);
        }
        CHECK(eng3d_view_render(ctx,512,512,&opt,many,4096,&stats) && stats.instance_upload_bytes==0);
        many[260].tint[0]=0;
        CHECK(eng3d_view_render(ctx,512,512,&opt,many,4096,&stats) && stats.instance_upload_bytes==sizeof(*many));
        many[1].object_id=many[0].object_id;
        CHECK(!eng3d_view_render(ctx,512,512,&opt,many,4096,&stats)); /* 旧snapshotを壊さない */
        CHECK(eng3d_view_pick(ctx,4,4,&pick) && pick.object_id==1);
        CHECK(!eng3d_view_render(ctx,4096,4096,&opt,many,4096,&stats));
        free(many);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER,0); glDeleteBuffers(1,&pbo);
    eng3d_view_release(ctx); CHECK(!eng3d_view_pick(ctx,0,0,&pick)); CHECK(glGetError()==GL_NO_ERROR);
    eng3d_destroy(ctx); return failures!=0;
}
