#include "eng_3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);++failures;}}while(0)
static ENG_3D_DisplayVertex vtx(float x,float y) {return (ENG_3D_DisplayVertex){{x,y,0},{0,0,1},{1,1,1,1}};}
static ENG_3D_ViewInstance place(int mesh,uint32_t id,float z) {
    ENG_3D_ViewInstance v={.mesh_id=mesh,.object_id=id,.tint={1,1,1,1}};
    v.model[0]=v.model[5]=v.model[10]=v.model[15]=1;v.model[14]=z;return v;
}
int main(void){
    int failures=0;
    ENG_3D* ctx=eng3d_create_hidden(96,96);if(!ctx)return 2;
    ENG_3D_DisplayVertex verts[]={vtx(-.5,-.5),vtx(.5,-.5),vtx(.5,.5),vtx(-.5,.5)};
    uint32_t ix[]={0,1,2,0,2,3},face[]={77,77},edge[]={601,602,0,0,603,604},vertex[]={501,502,503,504};
    int mesh=eng3d_mesh_indexed(ctx,verts,4,ix,6);CHECK(mesh>0);
    CHECK(!eng3d_mesh_semantics(ctx,mesh,face,1,edge,6,vertex,4));
    CHECK(eng3d_mesh_semantics(ctx,mesh,face,2,edge,6,vertex,4));
    ENG_3D_ViewInstance v[]={place(mesh,27,0),place(mesh,11,1)};
    eng3d_cam_lookat(ctx,0,0,4,0,0,0);eng3d_cam_ortho(ctx,2,.1,20);
    ENG_3D_ViewOptions opt={.mode=1,.backface_cull=true};ENG_3D_ViewStats stats;
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,2,&stats));
    ENG_3D_SemanticPick sem;
    CHECK(eng3d_view_semantic_pick(ctx,94,94,4,&sem)&&sem.display.object_id==11&&sem.face_id==77&&
          sem.display.kind==2&&sem.feature_id==502);
    CHECK(eng3d_view_semantic_pick(ctx,64,94,4,&sem)&&sem.display.kind==1&&sem.feature_id==601);
    CHECK(eng3d_view_semantic_pick(ctx,63,63,3,&sem)&&sem.display.kind==0&&sem.feature_id==77);
    ENG_3D_CycleHit hit[8];bool overflow=false;
    int n=eng3d_view_cycle(ctx,60,70,false,hit,8,&overflow);
    CHECK(n==2&&!overflow&&hit[0].object_id==11&&hit[1].object_id==27&&hit[0].face_id==77);
    CHECK(fabs(hit[0].world[2]-1)<1e-7&&fabs(hit[1].world[2])<1e-7);
    CHECK(eng3d_view_cycle(ctx,60,70,false,hit,1,&overflow)==1&&overflow&&hit[0].object_id==11);
    opt.clip_enabled=true;opt.clip_plane[2]=1;opt.clip_plane[3]=-.5f;
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,2,&stats));
    CHECK(eng3d_view_cycle(ctx,60,70,false,hit,8,&overflow)==1&&!overflow&&hit[0].object_id==11);
    opt.clip_enabled=false;eng3d_cam_lookat(ctx,0,0,-4,0,0,0);
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,2,&stats));
    CHECK(eng3d_view_cycle(ctx,60,70,false,hit,8,&overflow)==0&&!overflow);
    CHECK(eng3d_view_cycle(ctx,60,70,true,hit,8,&overflow)==2&&hit[0].object_id==27);
    CHECK(eng3d_mesh_update_triangles(ctx,mesh,0,(uint32_t[]){0,0,0},3));
    CHECK(eng3d_view_cycle(ctx,60,70,true,hit,8,&overflow)==-1);
    CHECK(!eng3d_view_semantic_pick(ctx,63,63,3,&sem));
    eng3d_cam_lookat(ctx,0,0,4,0,0,0);
    CHECK(eng3d_view_render(ctx,128,128,&opt,v,2,&stats));
    CHECK(!eng3d_view_semantic_pick(ctx,40,40,4,&sem)); /* stale semantic mapping cleared */
    eng3d_mesh_destroy(ctx,mesh);
    /* 8192 squares, 16384 triangles. Query a spread of grid cells against known coordinates. */
    enum{W=128,H=64,N=W*H};
    ENG_3D_DisplayVertex* grid=malloc((size_t)N*4*sizeof(*grid));
    uint32_t* indices=malloc((size_t)N*6*sizeof(*indices));CHECK(grid&&indices);
    if(grid&&indices){
        for(int i=0;i<N;++i){
            float x=i%W-W/2+.5f,y=H/2-.5f-i/W;
            grid[i*4]=vtx(x-.4,y-.4);grid[i*4+1]=vtx(x+.4,y-.4);
            grid[i*4+2]=vtx(x+.4,y+.4);grid[i*4+3]=vtx(x-.4,y+.4);
            for(int k=0;k<6;++k)indices[i*6+k]=(uint32_t)i*4+ix[k];
        }
        int cells=eng3d_mesh_indexed(ctx,grid,N*4,indices,N*6);
        CHECK(cells>0&&eng3d_mesh_prepare_pick(ctx,cells));
        ENG_3D_ViewInstance one=place(cells,999,0);
        eng3d_cam_ortho(ctx,64,.1,20);
        CHECK(eng3d_view_render(ctx,1024,512,&opt,&one,1,&stats));
        for(int i=0;i<N;i+=137) {
            int x=i%W*8+5,y=i/W*8+5;ENG_3D_ViewPick p;
            CHECK(eng3d_view_pick(ctx,x,y,&p)&&p.object_id==999&&p.triangle/2==(uint32_t)i);
            n=eng3d_view_cycle(ctx,x,y,false,hit,8,&overflow);
            CHECK(n==1&&!overflow&&hit[0].triangle==p.triangle);
        }
        eng3d_mesh_destroy(ctx,cells);
    }
    free(grid);free(indices);eng3d_destroy(ctx);return failures!=0;
}
