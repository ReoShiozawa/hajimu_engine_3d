/* 実OpenGLで色・座標・インデックスを変え、GPUで描いた結果とCPU側の選択を照合する。 */
#include "eng_3d.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#endif
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); failures++; } } while(0)
static ENG_3D_DisplayVertex vertex(float x, float y, float z, float r, float g) {
    ENG_3D_DisplayVertex v={{x,y,z},{0,0,1},{r,g,0,1}}; return v;
}
static void pixel(int x,int y,unsigned char out[4]) {
    glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,out);
}
int main(void) {
    int failures=0;
    ENG_3D* ctx=eng3d_create("Indexed mesh regression",128,128);
    if (!ctx) return 1;
    printf("Renderer: %s\n",(const char*)glGetString(GL_RENDERER));
    ENG_3D_DisplayVertex v[4]={vertex(-.8f,-.8f,0,1,0),vertex(.8f,-.8f,0,1,0),
                                 vertex(.8f,.8f,0,1,0),vertex(-.8f,.8f,0,1,0)};
    uint32_t ix[]={0,1,2,0,2,3},invalid[]={0,1,4};
    CHECK(!eng3d_mesh_indexed(ctx,v,4,invalid,3));
    CHECK(!eng3d_mesh_indexed(ctx,v,4,ix,5));
    ENG_3D_MeshID id=eng3d_mesh_indexed(ctx,v,4,ix,6);
    CHECK(id>0 && eng3d_mesh_vertex_count(ctx,id)==4);
    ENG_3D_MeshTransfer stats={0};
    CHECK(eng3d_mesh_transfer(ctx,id,&stats) && stats.index_bytes==2 && stats.upload_calls==2);
    const uint64_t initial=4*sizeof(*v)+6*2;
    CHECK(stats.uploaded_bytes==initial && stats.resident_bytes==initial);
    eng3d_cam_lookat(ctx,0,0,4,0,0,0);
    CHECK(eng3d_cam_ortho(ctx,2,.1f,10));
    CHECK(!eng3d_cam_ortho(ctx,0,.1f,10));
    CHECK(!eng3d_cam_ortho(ctx,2,10,10));
    eng3d_ambient(ctx,1,1,1); eng3d_dir_light(ctx,1,0,-1,0,0,0);
    eng3d_mesh_specular(ctx,id,0,1);
    ENG_3D_NodeID instance=eng3d_node_create(ctx);
    eng3d_node_mesh(ctx,instance,id);
    unsigned char a[4],b[4];
    eng3d_begin(ctx,0,0,0); eng3d_node_draw(ctx,instance);
    pixel(32,90,a); pixel(90,32,b);
    CHECK(a[0]>200 && a[1]<8 && b[0]>200 && b[1]<8);
    eng3d_end(ctx);
    const float right[]={.4f,-.4f,3}, left[]={-.4f,.4f,3}, back[]={0,0,-2};
    double dist=-1;
    CHECK(eng3d_mesh_pick_local(ctx,id,right,back,&dist)==0 && fabs(dist-3)<1e-6);
    CHECK(eng3d_mesh_pick_local(ctx,id,left,back,NULL)==1);
    CHECK(eng3d_mesh_pick_local(ctx,id,left,(float[]){0,0,0},NULL)==-1);
    /* 2枚目だけを退化三角形に差し替える。共有ノード側の描画にも反映される。 */
    CHECK(!eng3d_mesh_update_triangles(ctx,id,1,invalid,3));
    CHECK(eng3d_mesh_update_triangles(ctx,id,1,(uint32_t[]){0,0,0},3));
    CHECK(eng3d_mesh_pick_local(ctx,id,left,back,NULL)==-1);
    CHECK(eng3d_mesh_pick_local(ctx,id,right,back,NULL)==0);
    ENG_3D_DisplayVertex green=v[1];
    green.rgba[0]=0; green.rgba[1]=1;
    CHECK(eng3d_mesh_update_vertices(ctx,id,1,&green,1));
    green.pos[0]=NAN;
    CHECK(!eng3d_mesh_update_vertices(ctx,id,1,&green,1));
    CHECK(!eng3d_mesh_update_vertices(ctx,id,UINT32_MAX,v,1));
    eng3d_begin(ctx,0,0,0); eng3d_node_draw(ctx,instance);
    pixel(32,90,a); pixel(108,20,b);
    CHECK(a[0]<8 && a[1]<8 && b[1]>175 && b[0]<85);
    eng3d_end(ctx);
    CHECK(eng3d_mesh_transfer(ctx,id,&stats) && stats.upload_calls==4 &&
          stats.uploaded_bytes==initial+sizeof(*v)+6 && stats.resident_bytes==initial);
    /* 奥へ平行移動しても、同じ正射影フットプリントになる。 */
    eng3d_node_pos(ctx,instance,0,0,-3);
    eng3d_begin(ctx,0,0,0); eng3d_node_draw(ctx,instance); pixel(108,20,a);
    CHECK(abs((int)a[1]-(int)b[1])<=1 && abs((int)a[0]-(int)b[0])<=1); eng3d_end(ctx);
    /* メッシュ外枠が縮む編集と、古いIDによる削除・更新・描画を確認。 */
    v[0].pos[0]=-.5f; v[3].pos[0]=-.5f;
    CHECK(eng3d_mesh_update_vertices(ctx,id,0,v,4));
    CHECK(fabsf(eng3d_mesh_bounds(ctx,id).min[0]+.5f)<1e-6f);
    eng3d_mesh_destroy(ctx,id);
    ENG_3D_MeshID other=eng3d_mesh_cube(ctx,1,1,1);
    CHECK(other && other!=id && eng3d_mesh_vertex_count(ctx,id)==0);
    eng3d_mesh_destroy(ctx,id);
    CHECK(!eng3d_mesh_update_vertices(ctx,id,0,v,1));
    CHECK(eng3d_mesh_vertex_count(ctx,other)==24);
    eng3d_begin(ctx,0,0,0); eng3d_node_draw(ctx,instance); pixel(64,64,a);
    CHECK(a[0]<8 && a[1]<8 && a[2]<8); eng3d_end(ctx);
    /* 65536をまたぐindexを含む実描画。誤って16bitに切り捨てると面は退化する。 */
    const uint32_t wide_count=65537;
    ENG_3D_DisplayVertex* wide=malloc(wide_count*sizeof(*wide));
    CHECK(wide!=NULL);
    if (wide) {
        for(uint32_t i=0;i<wide_count;++i) wide[i]=v[0];
        wide[1]=v[1]; wide[65536]=v[2];
        ENG_3D_MeshID wide_id=eng3d_mesh_indexed(ctx,wide,wide_count,(uint32_t[]){0,1,65536},3);
        CHECK(wide_id>0 && eng3d_mesh_transfer(ctx,wide_id,&stats) && stats.index_bytes==4);
        eng3d_begin(ctx,0,0,0); eng3d_draw(ctx,wide_id,0,0,0,0,0,0,1,1,1);
        pixel(90,32,a); CHECK(a[0]>200 && a[1]<8); eng3d_end(ctx);
        CHECK(eng3d_mesh_update_triangles(ctx,wide_id,0,(uint32_t[]){0,0,65536},3));
        CHECK(eng3d_mesh_pick_local(ctx,wide_id,right,back,NULL)==-1);
        eng3d_mesh_destroy(ctx,wide_id);
        free(wide);
    }
    CHECK(glGetError()==GL_NO_ERROR);
    eng3d_destroy(ctx); return failures!=0;
}
