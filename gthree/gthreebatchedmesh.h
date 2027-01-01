#ifndef __GTHREE_BATCHED_MESH_H__
#define __GTHREE_BATCHED_MESH_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemesh.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_BATCHED_MESH (gthree_batched_mesh_get_type ())
#define GTHREE_BATCHED_MESH(inst)                                                                  \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_BATCHED_MESH, GthreeBatchedMesh))
#define GTHREE_IS_BATCHED_MESH(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_BATCHED_MESH))

struct _GthreeBatchedMesh {
  GthreeMesh parent;
};

typedef struct {
  GthreeMeshClass parent_class;
} GthreeBatchedMeshClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeBatchedMesh, g_object_unref)

GTHREE_API
GType gthree_batched_mesh_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeBatchedMesh *gthree_batched_mesh_new (int max_instance_count,
                                            int max_vertex_count,
                                            int max_index_count,
                                            GthreeMaterial *material);
GTHREE_API
int gthree_batched_mesh_add_geometry (GthreeBatchedMesh *mesh,
                                      GthreeGeometry *geometry,
                                      int reserved_vertex_count,
                                      int reserved_index_count,
                                      GError **error);
GTHREE_API
gboolean gthree_batched_mesh_set_geometry_at (GthreeBatchedMesh *mesh,
                                              int geometry_id,
                                              GthreeGeometry *geometry,
                                              GError **error);
GTHREE_API
void gthree_batched_mesh_delete_geometry (GthreeBatchedMesh *mesh, int geometry_id);
GTHREE_API
void gthree_batched_mesh_optimize (GthreeBatchedMesh *mesh);
GTHREE_API
gboolean gthree_batched_mesh_set_geometry_size (GthreeBatchedMesh *mesh,
                                                int max_vertex_count,
                                                int max_index_count,
                                                GError **error);

GTHREE_API
int gthree_batched_mesh_add_instance (GthreeBatchedMesh *mesh, int geometry_id, GError **error);
GTHREE_API
void gthree_batched_mesh_delete_instance (GthreeBatchedMesh *mesh, int instance_id);
GTHREE_API
int gthree_batched_mesh_get_instance_count (GthreeBatchedMesh *mesh);
GTHREE_API
gboolean gthree_batched_mesh_set_instance_capacity (GthreeBatchedMesh *mesh,
                                                    int max_instance_count,
                                                    GError **error);
GTHREE_API
void
gthree_batched_mesh_set_geometry_id_at (GthreeBatchedMesh *mesh, int instance_id, int geometry_id);
GTHREE_API
int gthree_batched_mesh_get_geometry_id_at (GthreeBatchedMesh *mesh, int instance_id);
GTHREE_API
void gthree_batched_mesh_set_matrix_at (GthreeBatchedMesh *mesh,
                                        int instance_id,
                                        const graphene_matrix_t *matrix);
GTHREE_API
void gthree_batched_mesh_get_matrix_at (GthreeBatchedMesh *mesh,
                                        int instance_id,
                                        graphene_matrix_t *matrix);
GTHREE_API
void gthree_batched_mesh_set_color_at (GthreeBatchedMesh *mesh,
                                       int instance_id,
                                       const graphene_vec3_t *color);
GTHREE_API
void
gthree_batched_mesh_get_color_at (GthreeBatchedMesh *mesh, int instance_id, graphene_vec3_t *color);
GTHREE_API
void
gthree_batched_mesh_set_visible_at (GthreeBatchedMesh *mesh, int instance_id, gboolean visible);
GTHREE_API
gboolean gthree_batched_mesh_get_visible_at (GthreeBatchedMesh *mesh, int instance_id);
GTHREE_API
void gthree_batched_mesh_set_per_object_frustum_culled (GthreeBatchedMesh *mesh, gboolean enabled);
GTHREE_API
gboolean gthree_batched_mesh_get_per_object_frustum_culled (GthreeBatchedMesh *mesh);
GTHREE_API
void gthree_batched_mesh_set_sort_objects (GthreeBatchedMesh *mesh, gboolean enabled);
GTHREE_API
gboolean gthree_batched_mesh_get_sort_objects (GthreeBatchedMesh *mesh);

G_END_DECLS

#endif /* __GTHREE_BATCHED_MESH_H__ */
