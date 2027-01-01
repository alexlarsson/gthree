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
#include "gthreeprimitives.h"
#include "gthreeorthographiccamera.h"
#include "gthreerendertarget.h"

#define PMREM_SHADER_PATH "/org/gnome/gthree/shader_lib/"
#define MIN_SIZE 256
#define LOD_MIN 3
#define GGX_SAMPLES 256
#define INTEGRATION_SIZE 16
#define INTEGRATION_LEVELS 3

typedef struct {
  GthreeRenderer *renderer;
  GthreeScene *scene;
  GthreeMesh *mesh;
  GthreeCamera *camera;
  GthreeShaderMaterial *cubemap_material;
  GthreeShaderMaterial *equirect_material;
  GthreeShaderMaterial *ggx_material;
  GthreeShaderMaterial *integration_material;
  GthreeRenderTarget *source_target;
} GthreePMREMGeneratorPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreePMREMGenerator, gthree_pmrem_generator, G_TYPE_OBJECT)

static GthreeShaderMaterial *
build_pmrem_material (const char *name,
                      const char *fragment,
                      GthreeUniformsDefinition *definitions,
                      int n_definitions)
{
  g_autoptr(GBytes) vertex =
                g_resources_lookup_data (PMREM_SHADER_PATH "pmrem_cubemap_vert.glsl", 0, NULL);
  g_autofree char *path = g_strconcat (PMREM_SHADER_PATH, fragment, NULL);
  g_autoptr(GBytes) source = g_resources_lookup_data (path, 0, NULL);
  g_autoptr(GthreeUniforms) uniforms =
                gthree_uniforms_new_from_definitions (definitions, n_definitions);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms, g_bytes_get_data (vertex, NULL), g_bytes_get_data (source, NULL));
  gthree_shader_set_name (shader, name);
  GthreeShaderMaterial *material = gthree_shader_material_new (shader);
  gthree_material_set_depth_test (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_side (GTHREE_MATERIAL (material), GTHREE_SIDE_DOUBLE);
  gthree_material_set_blend_mode (GTHREE_MATERIAL (material), GTHREE_BLEND_NO, 0, 0, 0);
  return material;
}

void
gthree_pmrem_generator_unrealize (GthreePMREMGenerator *gen)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (gen);
  g_clear_object (&priv->source_target);
}

static void
gthree_pmrem_generator_finalize (GObject *object)
{
  GthreePMREMGeneratorPrivate *priv =
      gthree_pmrem_generator_get_instance_private (GTHREE_PMREM_GENERATOR (object));
  g_clear_object (&priv->source_target);
  g_clear_object (&priv->cubemap_material);
  g_clear_object (&priv->equirect_material);
  g_clear_object (&priv->ggx_material);
  g_clear_object (&priv->integration_material);
  g_clear_object (&priv->mesh);
  g_clear_object (&priv->scene);
  g_clear_object (&priv->camera);
  G_OBJECT_CLASS (gthree_pmrem_generator_parent_class)->finalize (object);
}

static void
gthree_pmrem_generator_init (GthreePMREMGenerator *gen)
{
  gthree_register_resource ();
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
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  GthreeUniformsDefinition cubemap_defs[] = {
    { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "flipEnvMap", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "faceIndex", GTHREE_UNIFORM_TYPE_INT, NULL },
  };
  GthreeUniformsDefinition equirect_defs[] = {
    { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "faceIndex", GTHREE_UNIFORM_TYPE_INT, NULL },
  };
  GthreeUniformsDefinition ggx_defs[] = {
    { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "roughness", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "lodBias", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "faceIndex", GTHREE_UNIFORM_TYPE_INT, NULL },
  };
  GthreeUniformsDefinition integration_defs[] = {
    { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "roughness", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "sourceLod", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "sourceSize", GTHREE_UNIFORM_TYPE_INT, NULL },
    { "faceIndex", GTHREE_UNIFORM_TYPE_INT, NULL },
  };

  priv->renderer = renderer;
  priv->camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0, 1));
  priv->scene = gthree_scene_new ();
  priv->mesh = gthree_mesh_new (geometry, NULL);
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (priv->mesh), FALSE);
  gthree_object_add_child (GTHREE_OBJECT (priv->scene), GTHREE_OBJECT (priv->mesh));
  priv->cubemap_material = build_pmrem_material ("pmrem_cubemap", "pmrem_cubemap_frag.glsl",
                                                 cubemap_defs, G_N_ELEMENTS (cubemap_defs));
  priv->equirect_material = build_pmrem_material ("pmrem_equirect", "pmrem_equirect_frag.glsl",
                                                  equirect_defs, G_N_ELEMENTS (equirect_defs));
  priv->ggx_material =
      build_pmrem_material ("pmrem_ggx", "pmrem_ggx_frag.glsl", ggx_defs, G_N_ELEMENTS (ggx_defs));
  priv->integration_material =
      build_pmrem_material ("pmrem_integration", "pmrem_integration_frag.glsl", integration_defs,
                            G_N_ELEMENTS (integration_defs));
  return gen;
}

static GthreeRenderTarget *
create_target (int size, gboolean generate_mipmaps)
{
  GthreeRenderTarget *target = gthree_render_target_new_cube (size);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_depth_buffer (target, FALSE);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  gthree_texture_set_generate_mipmaps (texture, generate_mipmaps);
  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  return target;
}

static gboolean
render_cube (GthreePMREMGeneratorPrivate *priv,
             GthreeRenderTarget *target,
             int lod,
             GthreeShaderMaterial *material,
             GError **error)
{
  GthreeUniforms *uniforms =
      gthree_shader_get_uniforms (gthree_material_get_shader (GTHREE_MATERIAL (material)));
  int size = gthree_render_target_get_width (target) >> lod;
  gthree_render_target_set_viewport (target, 0, 0, size, size);
  gthree_mesh_set_material (priv->mesh, 0, GTHREE_MATERIAL (material));
  for (int face = 0; face < 6; face++)
    {
      gthree_uniforms_setq_int (uniforms, GTHREE_QUARK (faceIndex), face);
      if (!gthree_renderer_set_render_target (priv->renderer, target, face, lod, error) ||
          !gthree_renderer_render (priv->renderer, priv->scene, priv->camera, error))
        return FALSE;
    }
  return TRUE;
}

int
gthree_pmrem_generator_get_cube_size (int size)
{
  return MAX (MIN_SIZE, 1 << g_bit_nth_msf (MAX (1, size), -1));
}

static GthreeTexture *
generate_pmrem (GthreePMREMGenerator *generator,
                GthreeShaderMaterial *source_material,
                int cube_size,
                GError **error)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (generator);
  GthreeRenderer *renderer = priv->renderer;
  g_return_val_if_fail (cube_size > 0, NULL);
  cube_size = gthree_pmrem_generator_get_cube_size (cube_size);
  int max_lod = (int) log2 (cube_size) - LOD_MIN;
  g_autoptr(GthreeRenderTarget) target = create_target (cube_size, FALSE);
  GthreeTexture *result = gthree_render_target_get_texture (target);
  gthree_texture_set_mip_levels (result, max_lod + 1);
  gthree_texture_set_is_pmrem (result, TRUE);
  gthree_texture_set_name (result, "PMREM");

  if (!priv->source_target || gthree_render_target_get_width (priv->source_target) != cube_size)
    {
      g_clear_object (&priv->source_target);
      priv->source_target = create_target (cube_size, TRUE);
    }

  g_autoptr(GthreeRenderTarget) old_target = NULL;
  g_set_object (&old_target, gthree_renderer_get_render_target (renderer));
  int old_face = gthree_renderer_get_active_cube_face (renderer);
  int old_mip = gthree_renderer_get_active_mipmap_level (renderer);
  gboolean old_autoclear = gthree_renderer_get_autoclear (renderer);
  gthree_renderer_set_autoclear (renderer, FALSE);

  gboolean success = FALSE;
  if (!render_cube (priv, priv->source_target, 0, source_material, error))
    goto out;
  gthree_render_target_update_mipmap (priv->source_target, renderer);

  GthreeTexture *source = gthree_render_target_get_texture (priv->source_target);
  GthreeUniforms *ggx = gthree_shader_get_uniforms (
      gthree_material_get_shader (GTHREE_MATERIAL (priv->ggx_material)));
  GthreeUniforms *integration = gthree_shader_get_uniforms (
      gthree_material_get_shader (GTHREE_MATERIAL (priv->integration_material)));
  gthree_uniforms_setq_texture (ggx, GTHREE_QUARK (envMap), source);
  gthree_uniforms_setq_texture (integration, GTHREE_QUARK (envMap), source);
  gthree_uniforms_setq_float (integration, GTHREE_QUARK (sourceLod),
                              log2f ((float) cube_size / INTEGRATION_SIZE));
  gthree_uniforms_setq_int (integration, GTHREE_QUARK (sourceSize), INTEGRATION_SIZE);

  for (int lod = 0; lod <= max_lod; lod++)
    {
      float roughness = 1.f - sqrtf (1.f - (float) lod / max_lod);
      GthreeShaderMaterial *material;
      if (lod > max_lod - INTEGRATION_LEVELS)
        {
          gthree_uniforms_setq_float (integration, GTHREE_QUARK (roughness), roughness);
          material = priv->integration_material;
        }
      else
        {
          float bias = roughness > 0
                           ? log2f (cube_size) +
                                 0.5f * log2f (6.f / (GGX_SAMPLES * powf (roughness, 4))) + 0.5f
                           : 0;
          gthree_uniforms_setq_float (ggx, GTHREE_QUARK (roughness), roughness);
          gthree_uniforms_setq_float (ggx, GTHREE_QUARK (lodBias), bias);
          material = priv->ggx_material;
        }
      if (!render_cube (priv, target, lod, material, error))
        goto out;
    }
  success = TRUE;

out:
  if (!gthree_renderer_set_render_target (renderer, old_target, old_face, old_mip,
                                          success ? error : NULL))
    success = FALSE;
  gthree_renderer_set_autoclear (renderer, old_autoclear);
  return success ? g_object_ref (result) : NULL;
}

GthreeTexture *
gthree_pmrem_generator_from_cubemap (GthreePMREMGenerator *generator,
                                     GthreeTexture *cube_texture,
                                     int cube_size,
                                     GError **error)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (generator);
  GthreeUniforms *uniforms = gthree_shader_get_uniforms (
      gthree_material_get_shader (GTHREE_MATERIAL (priv->cubemap_material)));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (envMap), cube_texture);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (flipEnvMap),
                              GTHREE_IS_CUBE_TEXTURE (cube_texture) ? -1.f : 1.f);
  GthreeTexture *pmrem = generate_pmrem (generator, priv->cubemap_material, cube_size, error);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (envMap), NULL);
  return pmrem;
}

GthreeTexture *
gthree_pmrem_generator_from_equirectangular (GthreePMREMGenerator *generator,
                                             GthreeTexture *texture,
                                             GError **error)
{
  GthreePMREMGeneratorPrivate *priv = gthree_pmrem_generator_get_instance_private (generator);
  GthreeUniforms *uniforms = gthree_shader_get_uniforms (
      gthree_material_get_shader (GTHREE_MATERIAL (priv->equirect_material)));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (envMap), texture);
  GthreeTexture *pmrem = generate_pmrem (generator, priv->equirect_material,
                                        MAX (1, gthree_texture_get_width (texture) / 4), error);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (envMap), NULL);
  return pmrem;
}
