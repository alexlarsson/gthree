#ifndef __GTHREE_OBJECT_PRIVATE_H__
#define __GTHREE_OBJECT_PRIVATE_H__

#include <gthree/gthreeobject.h>
#include <gthree/gthreematerial.h>

G_BEGIN_DECLS

guint gthree_object_get_id (GthreeObject *object);
gboolean gthree_matrix_inverse_transform (const graphene_matrix_t *matrix,
                                          graphene_matrix_t *inverse);
void gthree_object_set_direct_uniforms (GthreeObject *object,
                                        GthreeProgram *program,
                                        GthreeRenderer *renderer);
void gthree_object_fill_render_list (GthreeObject *object, GthreeRenderList *list);
void gthree_object_call_before_render_callback (GthreeObject *object,
                                                GthreeRenderer *renderer,
                                                GthreeScene *scene,
                                                GthreeCamera *camera);

G_END_DECLS

gboolean gthree_object_get_updated_world_matrix (GthreeObject *object, graphene_matrix_t *matrix);

#endif /* __GTHREE_OBJECT_PRIVATE_H__ */
