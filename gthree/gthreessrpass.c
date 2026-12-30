#include "gthreepostprocessingprivate.h"
#include "gthreemesh.h"
#include "gthreemeshnormalmaterial.h"
#include "gthreeperspectivecamera.h"
#include "gthreeprivate.h"
#include "gthreescene.h"

struct _GthreeSsrPass {
  GthreePass parent;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreePass *quad;
  GthreeMeshNormalMaterial *normal;
  GthreeShaderMaterial *material;
  GthreeRenderTarget *gbuffer, *reflector_target;
  GHashTable *reflectors;
  float opacity, max_distance, thickness;
};

typedef struct {
  GthreePassClass parent_class;
} GthreeSsrPassClass;

G_DEFINE_TYPE (GthreeSsrPass, gthree_ssr_pass, GTHREE_TYPE_PASS)

static void
ssr_render (GthreePass *base,
            GthreeRenderer *renderer,
            GthreeRenderTarget *write,
            GthreeRenderTarget *read,
            float delta,
            gboolean screen,
            gboolean mask)
{
  GthreeSsrPass *pass = GTHREE_SSR_PASS (base);
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->material);
  float opacity = 0;
  const graphene_matrix_t *projection = gthree_camera_get_projection_matrix (pass->camera);
  graphene_matrix_t inverse;
  if (pass->opacity > 0 && pass->max_distance > 0 && pass->thickness > 0 &&
      graphene_matrix_inverse (projection, &inverse))
    {
      int width = gthree_render_target_get_width (read);
      int height = gthree_render_target_get_height (read);
      gthree_render_target_set_size (pass->gbuffer, width, height);
      GthreeMaterial *normal = GTHREE_MATERIAL (pass->normal);
      if (!gthree_postprocessing_render_scene (renderer, pass->scene, pass->camera, normal,
                                               pass->gbuffer, graphene_vec3_zero (), NULL, FALSE))
        return;
      gboolean selective = g_hash_table_size (pass->reflectors) > 0;
      GthreeTexture *depth = gthree_render_target_get_depth_texture (pass->gbuffer);
      GthreeTexture *reflector_depth = depth;
      if (selective)
        {
          gthree_render_target_set_size (pass->reflector_target, width, height);
          if (!gthree_postprocessing_render_scene (renderer, pass->scene, pass->camera, normal,
                                                   pass->reflector_target, graphene_vec3_zero (),
                                                   pass->reflectors, FALSE))
            return;
          reflector_depth = gthree_render_target_get_depth_texture (pass->reflector_target);
        }
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tNormal),
                                    gthree_render_target_get_texture (pass->gbuffer));
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDepth), depth);
      gthree_uniforms_set_texture (uniforms, "tReflectorDepth", reflector_depth);
      gthree_uniforms_set_int (uniforms, "selective", selective);
      gthree_uniforms_set_int (uniforms, "perspectiveCamera",
                               GTHREE_IS_PERSPECTIVE_CAMERA (pass->camera));
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraNear),
                                  gthree_camera_get_near (pass->camera));
      gthree_uniforms_setq_matrix4 (uniforms, GTHREE_QUARK (cameraProjectionMatrix), projection);
      gthree_uniforms_setq_matrix4 (uniforms, GTHREE_QUARK (cameraProjectionMatrixInverse),
                                    &inverse);
      opacity = pass->opacity;
    }

  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (opacity), opacity);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (thickness), pass->thickness);
  gthree_uniforms_set_float (uniforms, "maxDistance", pass->max_distance);
  gthree_postprocessing_draw (pass->quad, pass->material, renderer, screen ? NULL : write);
}

static void
gthree_ssr_pass_init (GthreeSsrPass *pass)
{
  GthreeUniformsDefinition definitions[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tNormal", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tReflectorDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "cameraProjectionMatrix", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "cameraProjectionMatrixInverse", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "cameraNear", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "perspectiveCamera", GTHREE_UNIFORM_TYPE_INT, NULL },
    { "selective", GTHREE_UNIFORM_TYPE_INT, NULL },
    { "opacity", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "maxDistance", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "thickness", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  pass->material =
      gthree_postprocessing_material ("ssr", "ssr_frag.glsl", definitions,
                                      G_N_ELEMENTS (definitions));
  pass->quad = gthree_fullscreen_quad_pass_new (GTHREE_MATERIAL (pass->material));
  pass->normal = gthree_mesh_normal_material_new ();
  gthree_material_set_blend_mode (GTHREE_MATERIAL (pass->normal), GTHREE_BLEND_NO, 0, 0, 0);
  gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (pass->normal), TRUE);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (pass->normal), TRUE);
  gthree_mesh_material_set_morph_normals (GTHREE_MESH_MATERIAL (pass->normal), TRUE);
  pass->gbuffer = gthree_postprocessing_scene_target (1, 1);
  pass->reflector_target = gthree_postprocessing_scene_target (1, 1);
  pass->reflectors = g_hash_table_new_full (g_direct_hash, g_direct_equal, g_object_unref, NULL);
  pass->opacity = 0.5;
  pass->max_distance = 100;
  pass->thickness = 0.2;
}

static void
gthree_ssr_pass_finalize (GObject *object)
{
  GthreeSsrPass *pass = GTHREE_SSR_PASS (object);
  g_clear_object (&pass->scene);
  g_clear_object (&pass->camera);
  g_clear_object (&pass->quad);
  g_clear_object (&pass->normal);
  g_clear_object (&pass->material);
  g_clear_object (&pass->gbuffer);
  g_clear_object (&pass->reflector_target);
  g_clear_pointer (&pass->reflectors, g_hash_table_unref);
  G_OBJECT_CLASS (gthree_ssr_pass_parent_class)->finalize (object);
}

static void
gthree_ssr_pass_class_init (GthreeSsrPassClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_ssr_pass_finalize;
  GTHREE_PASS_CLASS (klass)->render = ssr_render;
}

/**
 * gthree_ssr_pass_new:
 * @scene: the scene supplying mesh depth and normals
 * @camera: the camera used to render the input image
 *
 * Adds screen-space reflections to the input using a mesh normal and depth pass.
 * Apply after rendering the scene and before the output pass. By default all
 * visible meshes receive reflections. Use gthree_ssr_pass_add_reflector() to
 * restrict reflections to selected meshes.
 *
 * Returns: (transfer full): a screen-space reflection pass
 */
GthreePass *
gthree_ssr_pass_new (GthreeScene *scene, GthreeCamera *camera)
{
  g_return_val_if_fail (GTHREE_IS_SCENE (scene), NULL);
  g_return_val_if_fail (GTHREE_IS_CAMERA (camera), NULL);
  GthreeSsrPass *pass = g_object_new (GTHREE_TYPE_SSR_PASS, NULL);
  pass->scene = g_object_ref (scene);
  pass->camera = g_object_ref (camera);
  return GTHREE_PASS (pass);
}

float
gthree_ssr_pass_get_opacity (GthreeSsrPass *pass)
{
  return pass->opacity;
}

void
gthree_ssr_pass_set_opacity (GthreeSsrPass *pass, float opacity)
{
  pass->opacity = CLAMP (opacity, 0, 1);
}

float
gthree_ssr_pass_get_max_distance (GthreeSsrPass *pass)
{
  return pass->max_distance;
}

/**
 * gthree_ssr_pass_set_max_distance:
 * @pass: an SSR pass
 * @distance: maximum reflection ray length in scene units
 */
void
gthree_ssr_pass_set_max_distance (GthreeSsrPass *pass, float distance)
{
  pass->max_distance = MAX (0, distance);
}

float
gthree_ssr_pass_get_thickness (GthreeSsrPass *pass)
{
  return pass->thickness;
}

/**
 * gthree_ssr_pass_set_thickness:
 * @pass: an SSR pass
 * @thickness: depth tolerance for ray hits in scene units
 */
void
gthree_ssr_pass_set_thickness (GthreeSsrPass *pass, float thickness)
{
  pass->thickness = MAX (0, thickness);
}

void
gthree_ssr_pass_add_reflector (GthreeSsrPass *pass, GthreeMesh *mesh)
{
  g_return_if_fail (GTHREE_IS_MESH (mesh));
  g_hash_table_add (pass->reflectors, g_object_ref (mesh));
}

void
gthree_ssr_pass_remove_reflector (GthreeSsrPass *pass, GthreeMesh *mesh)
{
  g_hash_table_remove (pass->reflectors, mesh);
}

/**
 * gthree_ssr_pass_clear_reflectors:
 * @pass: an SSR pass
 *
 * Removes the reflector restriction so every mesh can receive reflections.
 */
void
gthree_ssr_pass_clear_reflectors (GthreeSsrPass *pass)
{
  g_hash_table_remove_all (pass->reflectors);
}
