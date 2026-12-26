#include "eng_3d.h"
#include <stdio.h>
/* The fixture contains one quad (negative position indices, UVs and normal). */
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    ENG_3D* e=eng3d_create("Mesh contract",96,96);
    if (!e) return 1;
    ENG_3D_MeshID m=eng3d_mesh_load_obj(e,argv[1]);
    int ok=m && eng3d_mesh_vertex_count(e,m)==6;
    if (m) eng3d_mesh_destroy(e,m);
    if (!eng3d_mesh_sphere(e,1,16,8)) ok=0;
    eng3d_destroy(e);
    return !ok;
}
