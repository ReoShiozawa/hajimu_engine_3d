#include "eng_3d.h"
#include <math.h>
#include <stdio.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);++failures;}}while(0)
static ENG_3D_ViewInstance placement(int mesh,uint32_t id) {
    ENG_3D_ViewInstance v={.mesh_id=mesh,.object_id=id,.tint={1,1,1,1}};
    v.model[0]=v.model[5]=v.model[10]=v.model[15]=1;return v;
}
int main(void) {
    int failures=0;ENG_3D* ctx=eng3d_create_hidden(64,64);if(!ctx)return 2;
    ENG_3D_DisplayVertex v[8];
    const float corners[8][3]={{-.5,-.5,-.5},{.5,-.5,-.5},{.5,.5,-.5},{-.5,.5,-.5},
                              {-.5,-.5,.5},{.5,-.5,.5},{.5,.5,.5},{-.5,.5,.5}};
    for(int i=0;i<8;++i)v[i]=(ENG_3D_DisplayVertex){{corners[i][0],corners[i][1],corners[i][2]},{0,0,1},{.5f,.5f,.5f,1}};
    uint32_t ix[]={0,2,1,0,3,2,4,5,6,4,6,7,0,1,5,0,5,4,1,2,6,1,6,5,2,3,7,2,7,6,3,0,4,3,4,7};
    int closed=eng3d_mesh_indexed(ctx,v,8,ix,36);CHECK(closed>0);
    const float red[]={1,0,0,1};ENG_3D_SectionStats stats;
    int cap=eng3d_mesh_section_cap(ctx,closed,(double[]){0,0,-1,0},red,&stats);
    CHECK(cap>0&&stats.polygon_vertices==4&&fabs(stats.area-1)<1e-10&&fabs(stats.perimeter-4)<1e-10);
    double bias=stats.display_bias;
    int oblique=eng3d_mesh_section_cap(ctx,closed,(double[]){1,1,0,0},red,&stats);
    CHECK(oblique>0&&stats.polygon_vertices==4&&fabs(stats.area-sqrt(2))<1e-9&&fabs(stats.perimeter-2*(1+sqrt(2)))<1e-9);
    eng3d_mesh_destroy(ctx,oblique);
    CHECK(!eng3d_mesh_section_cap(ctx,closed,(double[]){0,0,1,-.5},red,&stats)); /* tangent */
    CHECK(!eng3d_mesh_section_cap(ctx,closed,(double[]){0,0,1,-2},red,&stats)); /* outside */
    int open=eng3d_mesh_indexed(ctx,v,8,ix,33);CHECK(!eng3d_mesh_section_cap(ctx,open,(double[]){0,0,1,0},red,&stats));
    ENG_3D_DisplayVertex seam[36];uint32_t dup[36];
    for(uint32_t i=0;i<36;++i){seam[i]=v[ix[i]];dup[i]=i;}
    int welded=eng3d_mesh_indexed(ctx,seam,36,dup,36);
    int weldcap=eng3d_mesh_section_cap(ctx,welded,(double[]){0,0,-1,0},red,&stats);
    CHECK(weldcap>0&&fabs(stats.area-1)<1e-10);
    ENG_3D_DisplayVertex dent[8];for(int i=0;i<8;++i)dent[i]=v[i];dent[6].pos[0]=dent[6].pos[1]=dent[6].pos[2]=0;
    int nonconvex=eng3d_mesh_indexed(ctx,dent,8,ix,36);CHECK(!eng3d_mesh_section_cap(ctx,nonconvex,(double[]){0,0,1,0},red,&stats));
    uint32_t mixed[36];for(int i=0;i<36;++i)mixed[i]=ix[i];mixed[0]=ix[1];mixed[1]=ix[0];
    int badwinding=eng3d_mesh_indexed(ctx,v,8,mixed,36);CHECK(!eng3d_mesh_section_cap(ctx,badwinding,(double[]){0,0,1,0},red,&stats));
    eng3d_cam_lookat(ctx,0,0,4,0,0,0);eng3d_cam_ortho(ctx,2,.1,10);
    ENG_3D_ViewInstance objects[]={placement(closed,10),placement(cap,20)};
    ENG_3D_ViewOptions o={.clip_enabled=true,.clip_plane={0,0,-1,0},.mode=1,.backface_cull=true};
    ENG_3D_ViewStats view;ENG_3D_ViewPick pick;unsigned char px[4];double world[3];
    CHECK(eng3d_view_render(ctx,128,128,&o,objects,1,&view));
    CHECK(eng3d_view_pick(ctx,64,64,&pick)&&pick.object_id==0);
    CHECK(eng3d_view_render(ctx,128,128,&o,objects,2,&view));
    CHECK(eng3d_view_pick(ctx,64,64,&pick)&&pick.object_id==20);
    CHECK(eng3d_view_rgba(ctx,64,64,1,1,px,4)&&px[0]==255&&px[1]==0&&px[2]==0&&px[3]==255);
    CHECK(eng3d_view_world(ctx,64,64,world)&&fabs(world[2]+bias)<1e-5);
    CHECK(eng3d_view_pick(ctx,95,95,&pick)&&pick.object_id==20);
    CHECK(eng3d_view_pick(ctx,100,64,&pick)&&pick.object_id==0);
    eng3d_destroy(ctx);return failures!=0;
}
