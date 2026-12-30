#include "gthreeclippingprivate.h"

void
gthree_clipping_init (GthreeClipping *clipping)
{
  *clipping = (GthreeClipping){ 0 };
  clipping->state = g_array_new (FALSE, FALSE, sizeof (float));
  clipping->global_state = g_array_new (FALSE, FALSE, sizeof (float));
}

void
gthree_clipping_clear (GthreeClipping *clipping)
{
  g_array_unref (clipping->state);
  g_array_unref (clipping->global_state);
}

static void
project_planes (GthreeClipping *clipping,
                const graphene_plane_t *planes,
                int n_planes,
                GthreeCamera *camera,
                int dst_offset,
                gboolean skip_transform)
{
  guint flat_size = dst_offset + n_planes * 4;

  g_array_set_size (clipping->state, flat_size);

  if (n_planes != 0)
    {
      graphene_matrix_t viewNormalMatrix;
      float *dst_array;

      dst_array = (float *) clipping->state->data;

      if (!skip_transform)
        {
          const graphene_matrix_t *viewMatrix = gthree_camera_get_world_inverse_matrix (camera);

          /* Get normal matrix */
          graphene_matrix_inverse (viewMatrix, &viewNormalMatrix);
          graphene_matrix_transpose (&viewNormalMatrix, &viewNormalMatrix);

          for (int i = 0, i4 = dst_offset; i != n_planes; i++, i4 += 4)
            {
              graphene_plane_t transformed_plane;
              graphene_vec3_t normal;

              graphene_plane_transform (&planes[i], viewMatrix, &viewNormalMatrix,
                                        &transformed_plane);
              graphene_plane_get_normal (&transformed_plane, &normal);

              dst_array[i4 + 0] = graphene_vec3_get_x (&normal);
              dst_array[i4 + 1] = graphene_vec3_get_y (&normal);
              dst_array[i4 + 2] = graphene_vec3_get_z (&normal);
              dst_array[i4 + 3] = graphene_plane_get_constant (&transformed_plane);
            }
        }
      else
        {
          for (int i = 0, i4 = dst_offset; i != n_planes; i++, i4 += 4)
            {
              graphene_vec3_t normal;
              float constant;

              graphene_plane_get_normal (&planes[i], &normal);
              constant = graphene_plane_get_constant (&planes[i]);

              dst_array[i4 + 0] = graphene_vec3_get_x (&normal);
              dst_array[i4 + 1] = graphene_vec3_get_y (&normal);
              dst_array[i4 + 2] = graphene_vec3_get_z (&normal);
              dst_array[i4 + 3] = constant;
            }
        }
    }

  clipping->num_planes = n_planes;

  return;
}

void
gthree_clipping_begin (GthreeClipping *clipping,
                       GArray *planes,
                       gboolean local_enabled,
                       GthreeCamera *camera)
{
  clipping->enabled = planes->len != 0 || local_enabled;
  clipping->rendering_shadows = FALSE;

  project_planes (clipping, (const graphene_plane_t *) planes->data, planes->len, camera, 0, FALSE);

  clipping->local_enabled = local_enabled;
  clipping->num_global_planes = clipping->num_planes;
  clipping->is_global = TRUE;
  clipping->num_intersections = 0;

  /* Save global state */
  g_array_set_size (clipping->global_state, clipping->state->len);
  memcpy ((guchar *) clipping->global_state->data, (guchar *) clipping->state->data,
          sizeof (float) * clipping->state->len);
}

void
gthree_clipping_set_shadows (GthreeClipping *clipping, gboolean shadows)
{
  clipping->rendering_shadows = shadows;
}

static void
clipping_reset_global_state (GthreeClipping *clipping)
{

  if (clipping->is_global)
    return;

  clipping->is_global = TRUE;

  g_array_set_size (clipping->state, clipping->global_state->len);
  memcpy ((guchar *) clipping->state->data, (guchar *) clipping->global_state->data,
          sizeof (float) * clipping->global_state->len);

  clipping->num_planes = clipping->num_global_planes;
  clipping->num_intersections = 0;
}

void
gthree_clipping_set_material (GthreeClipping *clipping,
                              GthreeCamera *camera,
                              GthreeMaterial *material)
{
  GArray *material_planes = gthree_material_get_clipping_planes (material);
  gboolean clip_shadows = gthree_material_get_clip_shadows (material);
  int i;

  if (!clipping->local_enabled || material_planes == NULL || material_planes->len == 0 ||
      (clipping->rendering_shadows && !clip_shadows))
    {
      // there's no local clipping
      if (clipping->rendering_shadows)
        {
          g_array_set_size (clipping->state, 0);
          clipping->num_planes = 0;
          clipping->num_intersections = 0;
          clipping->is_global = FALSE;
        }
      else
        {
          clipping_reset_global_state (clipping);
        }
    }
  else
    {
      int n_global = clipping->rendering_shadows ? 0 : clipping->num_global_planes;
      int l_global = n_global * 4;

      /* TODO: Cache projected material planes for repeated draws using the same camera. */

      project_planes (clipping, (const graphene_plane_t *) material_planes->data,
                      material_planes->len, camera, l_global, FALSE);

      /* Copy in global planes first */
      if (n_global > 0)
        {
          float *src_array = (float *) clipping->global_state->data;
          float *dst_array = (float *) clipping->state->data;

          for (i = 0; i < l_global; i++)
            dst_array[i] = src_array[i];

          clipping->num_planes += n_global;
        }

      clipping->num_intersections =
          gthree_material_get_clip_intersection (material) ? material_planes->len : 0;
      clipping->is_global = FALSE;
    }
}
