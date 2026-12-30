#include "gthreepostprocessingprivate.h"
#include "gthreemeshdepthmaterial.h"
#include "gthreeperspectivecamera.h"
#include "gthreeprivate.h"
#include "gthreescene.h"

struct _GthreeBokehPass {
  GthreePass parent;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreePass *quad;
  GthreeMeshDepthMaterial *depth;
  GthreeShaderMaterial *material;
  GthreeRenderTarget *depth_target;
  float focus, aperture, max_blur;
};

typedef struct {
  GthreePassClass parent_class;
} GthreeBokehPassClass;

G_DEFINE_TYPE (GthreeBokehPass, gthree_bokeh_pass, GTHREE_TYPE_PASS)

static void
bokeh_render (GthreePass *base,
              GthreeRenderer *renderer,
              GthreeRenderTarget *write,
              GthreeRenderTarget *read,
              float delta,
              gboolean screen,
              gboolean mask)
{
  GthreeBokehPass *pass = GTHREE_BOKEH_PASS (base);
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->material);
  if (pass->aperture > 0 && pass->max_blur > 0)
    {
      gthree_render_target_set_size (pass->depth_target, gthree_render_target_get_width (read),
                                      gthree_render_target_get_height (read));
      if (!gthree_postprocessing_render_scene (renderer, pass->scene, pass->camera,
                                               GTHREE_MATERIAL (pass->depth), pass->depth_target,
                                               graphene_vec3_zero (), NULL, FALSE))
        return;
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDepth),
                                    gthree_render_target_get_depth_texture (pass->depth_target));
    }

  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraNear),
                              gthree_camera_get_near (pass->camera));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraFar),
                              gthree_camera_get_far (pass->camera));
  gthree_uniforms_set_int (uniforms, "perspectiveCamera",
                           GTHREE_IS_PERSPECTIVE_CAMERA (pass->camera));
  gthree_uniforms_set_float (uniforms, "focus", pass->focus);
  gthree_uniforms_set_float (uniforms, "aperture", pass->aperture);
  gthree_uniforms_set_float (uniforms, "maxBlur", pass->max_blur);
  gthree_postprocessing_draw (pass->quad, pass->material, renderer, screen ? NULL : write);
}

static void
gthree_bokeh_pass_init (GthreeBokehPass *pass)
{
  GthreeUniformsDefinition definitions[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "cameraNear", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "cameraFar", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "perspectiveCamera", GTHREE_UNIFORM_TYPE_INT, NULL },
    { "focus", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "aperture", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "maxBlur", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  pass->material =
      gthree_postprocessing_material ("bokeh", "bokeh_frag.glsl", definitions,
                                      G_N_ELEMENTS (definitions));
  pass->quad = gthree_fullscreen_quad_pass_new (GTHREE_MATERIAL (pass->material));
  pass->depth_target = gthree_postprocessing_scene_target (1, 1);
  pass->depth = gthree_mesh_depth_material_new ();
  gthree_material_set_blend_mode (GTHREE_MATERIAL (pass->depth), GTHREE_BLEND_NO, 0, 0, 0);
  gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (pass->depth), TRUE);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (pass->depth), TRUE);
}

static void
gthree_bokeh_pass_finalize (GObject *object)
{
  GthreeBokehPass *pass = GTHREE_BOKEH_PASS (object);
  g_clear_object (&pass->scene);
  g_clear_object (&pass->camera);
  g_clear_object (&pass->quad);
  g_clear_object (&pass->depth);
  g_clear_object (&pass->material);
  g_clear_object (&pass->depth_target);
  G_OBJECT_CLASS (gthree_bokeh_pass_parent_class)->finalize (object);
}

static void
gthree_bokeh_pass_class_init (GthreeBokehPassClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_bokeh_pass_finalize;
  GTHREE_PASS_CLASS (klass)->render = bokeh_render;
}

/**
 * gthree_bokeh_pass_new:
 * @scene: the scene supplying mesh depth
 * @camera: the camera used to render the input image
 * @focus: distance to the focal plane along the camera's view axis
 * @aperture: blur radius in pixels per unit of distance from the focal plane
 * @max_blur: maximum blur radius in pixels
 *
 * Blurs the input using the supplied scene's depth. Apply after rendering
 * the scene and before the output pass. A zero aperture or maximum blur
 * copies the input.
 *
 * Returns: (transfer full): a bokeh depth-of-field pass
 */
GthreePass *
gthree_bokeh_pass_new (GthreeScene *scene,
                      GthreeCamera *camera,
                      float focus,
                      float aperture,
                      float max_blur)
{
  g_return_val_if_fail (GTHREE_IS_SCENE (scene), NULL);
  g_return_val_if_fail (GTHREE_IS_CAMERA (camera), NULL);
  GthreeBokehPass *pass = g_object_new (GTHREE_TYPE_BOKEH_PASS, NULL);
  pass->scene = g_object_ref (scene);
  pass->camera = g_object_ref (camera);
  gthree_bokeh_pass_set_focus (pass, focus);
  gthree_bokeh_pass_set_aperture (pass, aperture);
  gthree_bokeh_pass_set_max_blur (pass, max_blur);
  return GTHREE_PASS (pass);
}

float
gthree_bokeh_pass_get_focus (GthreeBokehPass *pass)
{
  return pass->focus;
}

void
gthree_bokeh_pass_set_focus (GthreeBokehPass *pass, float focus)
{
  pass->focus = MAX (0, focus);
}

float
gthree_bokeh_pass_get_aperture (GthreeBokehPass *pass)
{
  return pass->aperture;
}

void
gthree_bokeh_pass_set_aperture (GthreeBokehPass *pass, float aperture)
{
  pass->aperture = MAX (0, aperture);
}

float
gthree_bokeh_pass_get_max_blur (GthreeBokehPass *pass)
{
  return pass->max_blur;
}

void
gthree_bokeh_pass_set_max_blur (GthreeBokehPass *pass, float max_blur)
{
  pass->max_blur = MAX (0, max_blur);
}
