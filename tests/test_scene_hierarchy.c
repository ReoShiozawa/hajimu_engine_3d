/* Requires an SDL/OpenGL display. Run from the package's native test build. */
#include "eng_3d.h"
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#include <math.h>
#include <stdio.h>
int main(void) {
    int bad = 0;
    ENG_3D *s = eng3d_create("Scene regression", 96, 96);
    if (!s) return 1;
    ENG_3D_NodeID parent = eng3d_node_create(s), child = eng3d_node_create(s);
    eng3d_node_pos(s, parent, 5, 0, 0);
    eng3d_node_pos(s, child, 2, 0, 0);
    eng3d_node_parent(s, child, parent);
    float x, y, z;
    eng3d_node_world_pos(s, child, &x, &y, &z);
    if (fabsf(x - 7) > .001f) bad++;
    eng3d_node_scale(s,parent,2,3,1);
    eng3d_node_rot(s,parent,0,0,90);
    ENG_3D_MeshID cube=eng3d_mesh_cube(s,1,1,1);
    eng3d_node_mesh(s,child,cube);
    eng3d_begin(s,0,0,0);
    eng3d_node_draw(s,child);
    GLint program; float model[16]={0};
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    glGetUniformfv((GLuint)program,glGetUniformLocation((GLuint)program,"uModel"),model);
    if (fabsf(model[1]-2)>.001f || fabsf(model[4]+3)>.001f ||
        fabsf(model[12]-5)>.001f || fabsf(model[13]-4)>.001f) bad++;
    eng3d_end(s);
    eng3d_node_destroy(s, parent);
    ENG_3D_NodeID replacement = eng3d_node_create(s);
    eng3d_node_pos(s, replacement, 10, 0, 0);
    eng3d_node_world_pos(s, child, &x, &y, &z);
    if (fabsf(x - 2) > .001f) { fprintf(stderr,"reused slot changed child's x to %.1f\n",x); bad++; }
    eng3d_destroy(s);
    return bad != 0;
}
