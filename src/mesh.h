/* mesh.h - the generated mesh data's types (build/meshes.c, tools/mkmesh.py). The block between the
 * markers is pasted verbatim into meshes.c by tools/mkmesh.py (tests/test_mesh.py checks it), so the
 * generated file compiles on its own and cannot drift from this header. */
#ifndef MESH_H
#define MESH_H

/* BEGIN mesh types */
typedef struct { short x, y, z; } MeshVert;
/* n: 3 or 4 vertex indices (v[3] unused for triangles); normal 2.14 fixed point, from the baked vertices */
typedef struct { unsigned char n; unsigned char pad; unsigned short v[4]; short nx, ny, nz; } MeshPoly;
/* Vertices are the original's rest pose after the static part of its Draw transform (scale, 180 degree
   turn about y, z offset: tools/mkmesh.py BAKE); normals are computed from these vertices.
   bodylen: longest side of the L0 bounding box, radius: largest distance of an L0 vertex from the
   origin (the pitch rotation centre), both in world units. */
/* axis 0/1/2 = x/y/z, term index into mesh_term_names, mult in 1/1000 (scale of the axis baked in),
   vertices at gv[first..first+count) */
typedef struct { unsigned char axis, term; short mult1000; unsigned short first, count; } MeshGroup;
typedef struct {
    unsigned short nverts, npolys, ngroups; unsigned short bodylen, radius;   /* the whale is 32957 long: unsigned */
    const MeshVert *verts; const MeshPoly *polys; const MeshGroup *groups; const unsigned short *gv;
} MeshLod;
/* END mesh types */

#define MESH_NKIND 3     /* rows of mesh_lods: shark, whale, dolphin (K_SHARK, K_WHALE, K_DOLPHIN) */
#define MESH_NLOD 4      /* L0 original, L1 1/2, L2 1/4, L3 about 12 polygons */
#define MESH_MAXV 128    /* most vertices of an L0..L3 mesh (dolphin L0 has 126) */
#define MESH_MAXP 184    /* most polygons (dolphin L0 has 181) */
#define MESH_MAXG 12     /* most groups of a mesh (whale: 11) */

/* term indices into mesh_term_names */
enum { T_SEG0, T_SEG1, T_SEG2, T_SEG3, T_SEG4, T_SEG5, T_SEG6, T_SEG7, T_SEGUP, T_CHOMP, T_NTERMS };

extern const char *const mesh_term_names[T_NTERMS];
extern const MeshLod mesh_lods[MESH_NKIND][MESH_NLOD];

#endif
