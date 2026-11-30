#include <math.h>

#include "gthreepmremgeneratorprivate.h"
#include "gthreecubetexture.h"
#include "gthreeprivate.h"
#include "gthree-resources.h"
#include "gthreescene.h"
#include "gthreemesh.h"
#include "gthreeshadermaterial.h"
#include "gthreeshader.h"
#include "gthreeuniforms.h"
#include "gthreegeometry.h"
#include "gthreeattribute.h"
#include "gthreeorthographiccamera.h"
#include "gthreerendertarget.h"
#include "gthreeobject.h"

#define PMREM_SHADER_PATH "/org/gnome/gthree/shader_lib/"

#define LOD_MIN 4
#define MIN_TILE_SIZE 16
#define EXTRA_LOD_COUNT 6
#define GGX_SAMPLES 256

typedef struct {
  GthreeRenderer *renderer; /* not owned */

  GBytes *vert_src;
  GBytes *cubemap_frag_src;
  GBytes *ggx_frag_src;

  /* Scene graph — created once */
  GthreeScene *scene;
  GthreeMesh *mesh;
  GthreeCamera *camera;

  /* Cubemap material — size-independent */
  GthreeShaderMaterial *cubemap_material;
  GthreeUniforms *cubemap_uniforms; /* non-owning */

  /* GGX material — rebuilt when cube_size changes */
  int cube_size;
  int total_lods;
  GthreeShaderMaterial *ggx_material;
  GthreeUniforms *ggx_uniforms; /* non-owning */

  /* Per-LOD geometries — rebuilt when cube_size changes */
  GthreeGeometry **lod_geometries; /* array of total_lods, owned */
} GthreePMREMGeneratorPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreePMREMGenerator, gthree_pmrem_generator, G_TYPE_OBJECT)

static GthreeShaderMaterial *
build_pmrem_material (const char *vert_src,
                      const char *frag_src,
                      const char *name,
                      GPtrArray *defines,
                      GthreeUniforms *uniforms)
{
  GthreeShader *shader = gthree_shader_new (defines, uniforms, vert_src, frag_src);
  gthree_shader_set_name (shader, name);

  GthreeShaderMaterial *mat = gthree_shader_material_new (shader);
  g_object_unref (shader);

  gthree_material_set_depth_test (GTHREE_MATERIAL (mat), FALSE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (mat), FALSE);
  gthree_material_set_side (GTHREE_MATERIAL (mat), GTHREE_SIDE_DOUBLE);
  gthree_material_set_blend_mode (GTHREE_MATERIAL (mat), GTHREE_BLEND_NO, 0, 0, 0);

  return mat;
}

static void
cleanup_sized_resources (GthreePMREMGeneratorPrivate *priv)
{
  if (priv->lod_geometries)
    {
      for (int i = 0; i < priv->total_lods; i++)
        g_clear_object (&priv->lod_geometries[i]);
      g_clear_pointer (&priv->lod_geometries, g_free);
    }

  g_clear_object (&priv->ggx_material);
  priv->ggx_uniforms = NULL;

  priv->cube_size = 0;
  priv->total_lods = 0;
}

void
gthree_pmrem_generator_unrealize (GthreePMREMGenerator *gen)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (gen);
  cleanup_sized_resources (priv);
}

static void
gthree_pmrem_generator_finalize (GObject *obj)
{
  GthreePMREMGenerator *gen = GTHREE_PMREM_GENERATOR (obj);
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (gen);

  cleanup_sized_resources (priv);

  g_clear_object (&priv->cubemap_material);
  priv->cubemap_uniforms = NULL;

  g_clear_object (&priv->mesh);
  g_clear_object (&priv->scene);
  g_clear_object (&priv->camera);

  g_clear_pointer (&priv->vert_src, g_bytes_unref);
  g_clear_pointer (&priv->cubemap_frag_src, g_bytes_unref);
  g_clear_pointer (&priv->ggx_frag_src, g_bytes_unref);

  G_OBJECT_CLASS (gthree_pmrem_generator_parent_class)->finalize (obj);
}

static void
gthree_pmrem_generator_init (GthreePMREMGenerator *gen)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (gen);

  gthree_register_resource ();

  priv->vert_src = g_resources_lookup_data (PMREM_SHADER_PATH "pmrem_cubemap_vert.glsl", 0, NULL);
  priv->cubemap_frag_src =
      g_resources_lookup_data (PMREM_SHADER_PATH "pmrem_cubemap_frag.glsl", 0, NULL);
  priv->ggx_frag_src = g_resources_lookup_data (PMREM_SHADER_PATH "pmrem_ggx_frag.glsl", 0, NULL);
}

static void
gthree_pmrem_generator_class_init (GthreePMREMGeneratorClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_pmrem_generator_finalize;
}

GthreePMREMGenerator *
gthree_pmrem_generator_new (GthreeRenderer *renderer)
{
  GthreePMREMGenerator *gen = g_object_new (GTHREE_TYPE_PMREM_GENERATOR, NULL);
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (gen);

  priv->renderer = renderer;

  /* Scene graph */
  priv->camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0, 1));
  priv->scene = gthree_scene_new ();
  priv->mesh = gthree_mesh_new (NULL, NULL);
  gthree_object_add_child (GTHREE_OBJECT (priv->scene), GTHREE_OBJECT (priv->mesh));

  /* Cubemap material (size-independent) */
  const char *vert_src = g_bytes_get_data (priv->vert_src, NULL);
  const char *cubemap_frag_src = g_bytes_get_data (priv->cubemap_frag_src, NULL);

  GthreeUniformsDefinition cubemap_defs[] = {
    { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "flipEnvMap", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  GthreeUniforms *u =
      gthree_uniforms_new_from_definitions (cubemap_defs, G_N_ELEMENTS (cubemap_defs));
  priv->cubemap_material =
      build_pmrem_material (vert_src, cubemap_frag_src, "pmrem_cubemap", NULL, u);
  priv->cubemap_uniforms = u; /* non-owning: lives inside the material's shader */
  g_object_unref (u);

  return gen;
}

static void
ensure_gpu_resources (GthreePMREMGeneratorPrivate *priv,
                      int cube_size,
                      int lod_max,
                      int total_lods,
                      int tex_width,
                      int tex_height,
                      int *size_lods)
{
  if (priv->cube_size == cube_size)
    return;

  cleanup_sized_resources (priv);

  priv->cube_size = cube_size;
  priv->total_lods = total_lods;

  /* GGX material (size-dependent: defines baked into shader) */
  char tw[G_ASCII_DTOSTR_BUF_SIZE], th[G_ASCII_DTOSTR_BUF_SIZE];
  g_ascii_dtostr (tw, sizeof (tw), 1.0 / tex_width);
  g_ascii_dtostr (th, sizeof (th), 1.0 / tex_height);

  GPtrArray *defines = g_ptr_array_new_with_free_func (g_free);
  g_ptr_array_add (defines, g_strdup ("GGX_SAMPLES"));
  g_ptr_array_add (defines, g_strdup_printf ("%d", GGX_SAMPLES));
  g_ptr_array_add (defines, g_strdup ("CUBEUV_TEXEL_WIDTH"));
  g_ptr_array_add (defines, g_strdup (tw));
  g_ptr_array_add (defines, g_strdup ("CUBEUV_TEXEL_HEIGHT"));
  g_ptr_array_add (defines, g_strdup (th));
  g_ptr_array_add (defines, g_strdup ("CUBEUV_MAX_MIP"));
  g_ptr_array_add (defines, g_strdup_printf ("%d.0", lod_max));

  const char *vert_src = g_bytes_get_data (priv->vert_src, NULL);
  const char *ggx_frag_src = g_bytes_get_data (priv->ggx_frag_src, NULL);

  GthreeUniformsDefinition ggx_defs[] = {
    { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "roughness", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "mipInt", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  GthreeUniforms *u = gthree_uniforms_new_from_definitions (ggx_defs, G_N_ELEMENTS (ggx_defs));
  priv->ggx_material = build_pmrem_material (vert_src, ggx_frag_src, "pmrem_ggx", defines, u);
  priv->ggx_uniforms = u; /* non-owning */
  g_object_unref (u);
  g_ptr_array_unref (defines);

  /* Per-LOD geometries: 6 faces × 2 triangles × 3 vertices = 36 verts
     Vertex layout: position(3) + uv(2) + faceIndex(1) as separate attributes */
  priv->lod_geometries = g_new0 (GthreeGeometry *, total_lods);

  for (int lod_idx = 0; lod_idx < total_lods; lod_idx++)
    {
      int face_size = size_lods[lod_idx];
      float texel_size = 1.0f / (face_size - 2);
      float uv_min = -texel_size;
      float uv_max = 1.0f + texel_size;

      float positions[36 * 3];
      float uvs[36 * 2];
      float face_indices[36];
      int pi = 0, ui = 0, fi = 0;

      for (int face = 0; face < 6; face++)
        {
          float x = (face % 3) * 2.0f / 3.0f - 1.0f;
          float y = face > 2 ? 0.0f : -1.0f;
          float w = 2.0f / 3.0f;
          float h = 1.0f;
          float fi_f = (float) face;

#define VERT(px, py, pu, pv)                                                                       \
  positions[pi++] = (px);                                                                          \
  positions[pi++] = (py);                                                                          \
  positions[pi++] = 0.0f;                                                                          \
  uvs[ui++] = (pu);                                                                                \
  uvs[ui++] = (pv);                                                                                \
  face_indices[fi++] = (fi_f);

          /* Triangle 1 */
          VERT (x, y, uv_min, uv_min)
          VERT (x + w, y, uv_max, uv_min)
          VERT (x + w, y + h, uv_max, uv_max)
          /* Triangle 2 */
          VERT (x, y, uv_min, uv_min)
          VERT (x + w, y + h, uv_max, uv_max)
          VERT (x, y + h, uv_min, uv_max)
#undef VERT
        }

      GthreeGeometry *geo = gthree_geometry_new ();
      gthree_geometry_add_attribute (
          geo, "position", gthree_attribute_new_from_float ("position", positions, 36, 3));
      gthree_geometry_add_attribute (geo, "uv", gthree_attribute_new_from_float ("uv", uvs, 36, 2));
      gthree_geometry_add_attribute (
          geo, "faceIndex", gthree_attribute_new_from_float ("faceIndex", face_indices, 36, 1));
      priv->lod_geometries[lod_idx] = geo;
    }
}

/**
 * gthree_pmrem_generator_from_cubemap:
 *
 * GPU-accelerated PMREM generation via the normal gthree rendering pipeline.
 *
 * Returns: (transfer full): A CubeUV texture
 */
GthreeTexture *
gthree_pmrem_generator_from_cubemap (GthreePMREMGenerator *generator,
                                     GthreeTexture *cube_texture,
                                     int cube_size)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (generator);
  GthreeRenderer *renderer = priv->renderer;

  int lod_max = (int) floor (log2 (cube_size));
  cube_size = 1 << lod_max;
  int tex_width = 3 * MAX (cube_size, MIN_TILE_SIZE * 7);
  int tex_height = 4 * cube_size;
  int total_lods = lod_max - LOD_MIN + 1 + EXTRA_LOD_COUNT;

  int *size_lods = g_newa (int, total_lods);
  {
    int lod = lod_max;
    for (int i = 0; i < total_lods; i++)
      {
        size_lods[i] = 1 << lod;
        if (lod > LOD_MIN)
          lod--;
      }
  }

  ensure_gpu_resources (priv, cube_size, lod_max, total_lods, tex_width, tex_height, size_lods);

  /* Per-call render targets (freed at end of this function) */
  GthreeRenderTarget *cubeuv_target = gthree_render_target_new (tex_width, tex_height);
  gthree_render_target_set_texture_format (cubeuv_target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_depth_buffer (cubeuv_target, FALSE);
  gthree_render_target_set_stencil_buffer (cubeuv_target, FALSE);

  GthreeRenderTarget *pingpong_target = gthree_render_target_new (tex_width, tex_height);
  gthree_render_target_set_texture_format (pingpong_target,
                                           GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_depth_buffer (pingpong_target, FALSE);
  gthree_render_target_set_stencil_buffer (pingpong_target, FALSE);

  /* Save renderer state */
  g_autoptr(GthreeRenderTarget) old_target = NULL;
  g_set_object (&old_target, gthree_renderer_get_render_target (renderer));
  int old_cube_face = gthree_renderer_get_active_cube_face (renderer);
  int old_mipmap_level = gthree_renderer_get_active_mipmap_level (renderer);
  graphene_vec3_t old_clear_color = *gthree_renderer_get_clear_color (renderer);
  float old_clear_alpha = gthree_renderer_get_clear_alpha (renderer);
  gboolean old_autoclear = gthree_renderer_get_autoclear (renderer);
  gthree_renderer_set_autoclear (renderer, FALSE);

  gboolean success = FALSE;
  /* Initial full clears (no scissor) */
  graphene_vec3_t black;
  graphene_vec3_init (&black, 0, 0, 0);
  gthree_renderer_set_clear_color (renderer, &black);
  gthree_renderer_set_clear_alpha (renderer, 1.0f);

  gthree_render_target_set_scissor_test (cubeuv_target, FALSE);
  if (!gthree_renderer_set_render_target (renderer, cubeuv_target, 0, 0, NULL))
    goto out;
  gthree_renderer_clear (renderer, TRUE, FALSE, FALSE);

  gthree_render_target_set_scissor_test (pingpong_target, FALSE);
  if (!gthree_renderer_set_render_target (renderer, pingpong_target, 0, 0, NULL))
    goto out;
  gthree_renderer_clear (renderer, TRUE, FALSE, FALSE);

  /* Ensure cube texture is uploaded */
  gthree_texture_realize (cube_texture, renderer);
  gthree_texture_load (cube_texture, renderer, 0);

  /* Step 1: Cubemap → CubeUV LOD 0 */
  {
    int size = size_lods[0];
    int vp_y = 4 * (cube_size - size);

    gthree_uniforms_set_texture (priv->cubemap_uniforms, "envMap", cube_texture);
    gthree_uniforms_set_float (priv->cubemap_uniforms, "flipEnvMap",
                               GTHREE_IS_CUBE_TEXTURE (cube_texture) ? -1.0f : 1.0f);

    gthree_mesh_set_geometry (priv->mesh, priv->lod_geometries[0]);
    gthree_mesh_set_material (priv->mesh, 0, GTHREE_MATERIAL (priv->cubemap_material));

    gthree_render_target_set_viewport (cubeuv_target, 0, vp_y, 3 * size, 2 * size);
    gthree_render_target_set_scissor (cubeuv_target, 0, vp_y, 3 * size, 2 * size);
    gthree_render_target_set_scissor_test (cubeuv_target, TRUE);
    if (!gthree_renderer_set_render_target (renderer, cubeuv_target, 0, 0, NULL))
      goto out;
    if (!gthree_renderer_render (renderer, priv->scene, priv->camera, NULL))
      goto out;
  }

  /* Step 2: GGX filter for each subsequent LOD */
  GthreeTexture *cubeuv_tex = gthree_render_target_get_texture (cubeuv_target);
  GthreeTexture *pingpong_tex = gthree_render_target_get_texture (pingpong_target);

  gthree_mesh_set_material (priv->mesh, 0, GTHREE_MATERIAL (priv->ggx_material));

  for (int lod_out = 1; lod_out < total_lods; lod_out++)
    {
      int lod_in = lod_out - 1;
      int out_size = size_lods[lod_out];

      float target_roughness = (float) lod_out / (float) (total_lods - 1);
      float source_roughness = (float) lod_in / (float) (total_lods - 1);
      float incremental_roughness =
          sqrtf (target_roughness * target_roughness - source_roughness * source_roughness);
      float adjusted_roughness = incremental_roughness * (target_roughness * 1.25f);

      int x = 3 * out_size * (lod_out > lod_max - LOD_MIN ? lod_out - lod_max + LOD_MIN : 0);
      int y = 4 * (cube_size - out_size);
      int vp_w = 3 * out_size;
      int vp_h = 2 * out_size;

      gthree_mesh_set_geometry (priv->mesh, priv->lod_geometries[lod_out]);

      /* Pass 1: cubeuv → pingpong */
      gthree_uniforms_set_texture (priv->ggx_uniforms, "envMap", cubeuv_tex);
      gthree_uniforms_set_float (priv->ggx_uniforms, "roughness", adjusted_roughness);
      gthree_uniforms_set_float (priv->ggx_uniforms, "mipInt", (float) (lod_max - lod_in));

      gthree_render_target_set_viewport (pingpong_target, x, y, vp_w, vp_h);
      gthree_render_target_set_scissor (pingpong_target, x, y, vp_w, vp_h);
      gthree_render_target_set_scissor_test (pingpong_target, TRUE);
      if (!gthree_renderer_set_render_target (renderer, pingpong_target, 0, 0, NULL))
        goto out;
      if (!gthree_renderer_render (renderer, priv->scene, priv->camera, NULL))
        goto out;

      /* Pass 2: pingpong → cubeuv */
      gthree_uniforms_set_texture (priv->ggx_uniforms, "envMap", pingpong_tex);
      gthree_uniforms_set_float (priv->ggx_uniforms, "roughness", 0.0f);
      gthree_uniforms_set_float (priv->ggx_uniforms, "mipInt", (float) (lod_max - lod_out));

      gthree_render_target_set_viewport (cubeuv_target, x, y, vp_w, vp_h);
      gthree_render_target_set_scissor (cubeuv_target, x, y, vp_w, vp_h);
      gthree_render_target_set_scissor_test (cubeuv_target, TRUE);
      if (!gthree_renderer_set_render_target (renderer, cubeuv_target, 0, 0, NULL))
        goto out;
      if (!gthree_renderer_render (renderer, priv->scene, priv->camera, NULL))
        goto out;
    }

  success = TRUE;

out:
  /* Restore renderer state */
  gthree_renderer_set_render_target (renderer, old_target, old_cube_face, old_mipmap_level, NULL);
  gthree_renderer_set_clear_color (renderer, &old_clear_color);
  gthree_renderer_set_clear_alpha (renderer, old_clear_alpha);
  gthree_renderer_set_autoclear (renderer, old_autoclear);

  if (!success)
    {
      g_object_unref (pingpong_target);
      g_object_unref (cubeuv_target);
      return NULL;
    }

  /* Build output texture.
     We ref the render target's texture before freeing the target; the FBO is
     deleted but the GL texture handle lives on as long as result is alive. */
  GthreeTexture *result = g_object_ref (gthree_render_target_get_texture (cubeuv_target));
  gthree_texture_set_mapping (result, GTHREE_MAPPING_CUBE_UV_REFLECTION);
  gthree_texture_set_generate_mipmaps (result, FALSE);
  gthree_texture_set_mag_filter (result, GTHREE_FILTER_LINEAR);
  gthree_texture_set_min_filter (result, GTHREE_FILTER_LINEAR);
  gthree_texture_set_name (result, "PMREM.cubeUv");

  float *meta = g_new (float, 3);
  meta[0] = 1.0f / tex_width;
  meta[1] = 1.0f / tex_height;
  meta[2] = (float) lod_max;
  g_object_set_data_full (G_OBJECT (result), "cubeuv-meta", meta, g_free);

  g_object_unref (pingpong_target);
  g_object_unref (cubeuv_target);

  return result;
}
