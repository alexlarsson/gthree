#include "gthreeprivate.h"
#include <math.h>
#include "gthreepostprocessingprivate.h"
#include "gthreemeshdepthmaterial.h"
#include "gthreeperspectivecamera.h"
#include "gthreemesh.h"

struct _GthreeOutlinePass {
  GthreePass parent;
  GthreeScene *scene;
  GthreeCamera *camera;
  GPtrArray *selected;
  GthreePass *quad;
  GthreeMeshDepthMaterial *depth;
  GthreeShaderMaterial *mask, *edge, *blur, *composite;
  GthreeRenderTarget *scene_depth, *selected_depth, *mask_target;
  GthreeRenderTarget *edges[2], *blur_targets[2];
  graphene_vec3_t visible_color, hidden_color;
  int width, height;
  float strength, thickness, glow, pulse;
  double elapsed;
};
typedef struct {
  GthreePassClass parent_class;
} GthreeOutlinePassClass;
G_DEFINE_TYPE (GthreeOutlinePass, gthree_outline_pass, GTHREE_TYPE_PASS)

static gboolean
gather_mesh (GthreeObject *object, gpointer data)
{
  if (GTHREE_IS_MESH (object))
    g_hash_table_add (data, object);
  return TRUE;
}

static void
outline_resize (GthreePass *base, int width, int height)
{
  GthreeOutlinePass *pass = GTHREE_OUTLINE_PASS (base);
  pass->width = MAX (1, width);
  pass->height = MAX (1, height);
  gthree_render_target_set_size (pass->scene_depth, pass->width, pass->height);
  gthree_render_target_set_size (pass->selected_depth, pass->width, pass->height);
  gthree_render_target_set_size (pass->mask_target, pass->width, pass->height);
  int w = MAX (1, (pass->width + 1) / 2), h = MAX (1, (pass->height + 1) / 2);
  graphene_vec2_t size;
  gthree_uniforms_setq_vec2 (gthree_postprocessing_uniforms (pass->edge), GTHREE_QUARK (texSize),
                             graphene_vec2_init (&size, w, h));
  for (int i = 0; i < 2; i++)
    {
      gthree_render_target_set_size (pass->edges[i], w, h);
      gthree_render_target_set_size (pass->blur_targets[i], w, h);
      w = MAX (1, (w + 1) / 2);
      h = MAX (1, (h + 1) / 2);
    }
}

static void
outline_render (GthreePass *base,
                GthreeRenderer *renderer,
                GthreeRenderTarget *write,
                GthreeRenderTarget *read,
                float delta,
                gboolean screen,
                gboolean mask_active)
{
  GthreeOutlinePass *pass = GTHREE_OUTLINE_PASS (base);
  if (pass->width != gthree_render_target_get_width (read) ||
      pass->height != gthree_render_target_get_height (read))
    outline_resize (base, gthree_render_target_get_width (read),
                    gthree_render_target_get_height (read));
  GthreeUniforms *composite = gthree_postprocessing_uniforms (pass->composite);
  gthree_uniforms_setq_texture (composite, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read));
  g_autoptr(GHashTable) selection = g_hash_table_new (g_direct_hash, g_direct_equal);
  for (guint i = 0; i < pass->selected->len; i++)
    gthree_object_traverse (g_ptr_array_index (pass->selected, i), gather_mesh, selection);
  if (g_hash_table_size (selection) == 0 || pass->strength == 0)
    {
      gthree_uniforms_setq_float (composite, GTHREE_QUARK (edgeStrength), 0);
      gthree_postprocessing_draw (pass->quad, pass->composite, renderer, screen ? NULL : write);
      return;
    }
  if (isfinite (delta) && delta > 0)
    pass->elapsed += delta;
  graphene_vec3_t clear;
  graphene_vec3_init (&clear, 1, 1, 1);
  if (!gthree_postprocessing_render_scene (renderer, pass->scene, pass->camera,
                                           GTHREE_MATERIAL (pass->depth), pass->scene_depth, &clear,
                                           selection, TRUE) ||
      !gthree_postprocessing_render_scene (renderer, pass->scene, pass->camera,
                                           GTHREE_MATERIAL (pass->depth), pass->selected_depth,
                                           &clear, selection, FALSE))
    return;
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->mask);
  gthree_shader_set_define (gthree_shader_material_get_shader (pass->mask), "PERSPECTIVE_CAMERA",
                            GTHREE_IS_PERSPECTIVE_CAMERA (pass->camera) ? "1" : "0");
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraNear),
                              gthree_camera_get_near (pass->camera));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraFar),
                              gthree_camera_get_far (pass->camera));
  if (!gthree_postprocessing_draw (pass->quad, pass->mask, renderer, pass->mask_target))
    return;
  uniforms = gthree_postprocessing_uniforms (pass->edge);
  float pulse = pass->pulse > 0 ? 0.625 + 0.375 * cos (2 * G_PI * pass->elapsed / pass->pulse) : 1;
  graphene_vec3_t color;
  graphene_vec3_scale (&pass->visible_color, pulse, &color);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (visibleEdgeColor), &color);
  graphene_vec3_scale (&pass->hidden_color, pulse, &color);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (hiddenEdgeColor), &color);
  if (!gthree_postprocessing_draw (pass->quad, pass->edge, renderer, pass->edges[0]))
    return;
  uniforms = gthree_postprocessing_uniforms (pass->blur);
  for (int i = 0; i < 2; i++)
    {
      graphene_vec2_t size, direction;
      gthree_uniforms_setq_vec2 (
          uniforms, GTHREE_QUARK (texSize),
          graphene_vec2_init (&size, gthree_render_target_get_width (pass->edges[i]),
                              gthree_render_target_get_height (pass->edges[i])));
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (kernelRadius),
                                  i == 0 ? pass->thickness : 4);
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (colorTexture),
                                    gthree_render_target_get_texture (pass->edges[0]));
      gthree_uniforms_setq_vec2 (uniforms, GTHREE_QUARK (direction),
                                 graphene_vec2_init (&direction, 1, 0));
      if (!gthree_postprocessing_draw (pass->quad, pass->blur, renderer, pass->blur_targets[i]))
        return;
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (colorTexture),
                                    gthree_render_target_get_texture (pass->blur_targets[i]));
      gthree_uniforms_setq_vec2 (uniforms, GTHREE_QUARK (direction),
                                 graphene_vec2_init (&direction, 0, 1));
      if (!gthree_postprocessing_draw (pass->quad, pass->blur, renderer, pass->edges[i]))
        return;
    }
  gthree_uniforms_setq_float (composite, GTHREE_QUARK (edgeStrength), pass->strength);
  gthree_uniforms_setq_float (composite, GTHREE_QUARK (edgeGlow), pass->glow);
  gthree_postprocessing_draw (pass->quad, pass->composite, renderer, screen ? NULL : write);
}

static void
gthree_outline_pass_init (GthreeOutlinePass *pass)
{
  GthreeUniformsDefinition mask[] = {
    { "selectedDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "sceneDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "cameraNear", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "cameraFar", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  GthreeUniformsDefinition edge[] = {
    { "maskTexture", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "texSize", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "visibleEdgeColor", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "hiddenEdgeColor", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
  };
  GthreeUniformsDefinition blur[] = {
    { "colorTexture", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "texSize", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "direction", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "kernelRadius", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  GthreeUniformsDefinition composite[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "maskTexture", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "edgeTexture1", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "edgeTexture2", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "edgeStrength", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "edgeGlow", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  pass->selected = g_ptr_array_new_with_free_func (g_object_unref);
  pass->quad = gthree_fullscreen_quad_pass_new (NULL);
  pass->depth = gthree_mesh_depth_material_new ();
  gthree_material_set_side (GTHREE_MATERIAL (pass->depth), GTHREE_SIDE_DOUBLE);
  gthree_material_set_blend_mode (GTHREE_MATERIAL (pass->depth), GTHREE_BLEND_NO, 0, 0, 0);
  gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (pass->depth), TRUE);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (pass->depth), TRUE);
  pass->scene_depth = gthree_postprocessing_scene_target (1, 1);
  pass->selected_depth = gthree_postprocessing_scene_target (1, 1);
  pass->mask_target = gthree_postprocessing_target (1, 1);
  for (int i = 0; i < 2; i++)
    {
      pass->edges[i] = gthree_postprocessing_target (1, 1);
      pass->blur_targets[i] = gthree_postprocessing_target (1, 1);
    }
  pass->mask = gthree_postprocessing_material ("outline_mask", "outline_mask_frag.glsl", mask,
                                               G_N_ELEMENTS (mask));
  pass->edge = gthree_postprocessing_material ("outline_edge", "outline_edge_frag.glsl", edge,
                                               G_N_ELEMENTS (edge));
  pass->blur = gthree_postprocessing_material ("outline_blur", "outline_blur_frag.glsl", blur,
                                               G_N_ELEMENTS (blur));
  pass->composite = gthree_postprocessing_material (
      "outline_composite", "outline_composite_frag.glsl", composite, G_N_ELEMENTS (composite));
  gthree_shader_set_define (gthree_shader_material_get_shader (pass->blur), "MAX_RADIUS", "4");
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->mask);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (selectedDepth),
                                gthree_render_target_get_depth_texture (pass->selected_depth));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (sceneDepth),
                                gthree_render_target_get_depth_texture (pass->scene_depth));
  gthree_uniforms_setq_texture (gthree_postprocessing_uniforms (pass->edge),
                                GTHREE_QUARK (maskTexture),
                                gthree_render_target_get_texture (pass->mask_target));
  uniforms = gthree_postprocessing_uniforms (pass->composite);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (maskTexture),
                                gthree_render_target_get_texture (pass->mask_target));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (edgeTexture1),
                                gthree_render_target_get_texture (pass->edges[0]));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (edgeTexture2),
                                gthree_render_target_get_texture (pass->edges[1]));
  pass->strength = 3;
  pass->thickness = 1;
  graphene_vec3_init (&pass->visible_color, 1, 1, 1);
  graphene_vec3_init (&pass->hidden_color, 0.1, 0.04, 0.02);
  outline_resize (GTHREE_PASS (pass), 1, 1);
}

static void
outline_finalize (GObject *object)
{
  GthreeOutlinePass *pass = GTHREE_OUTLINE_PASS (object);
  g_clear_object (&pass->scene);
  g_clear_object (&pass->camera);
  g_clear_pointer (&pass->selected, g_ptr_array_unref);
  g_clear_object (&pass->quad);
  g_clear_object (&pass->depth);
  g_clear_object (&pass->mask);
  g_clear_object (&pass->edge);
  g_clear_object (&pass->blur);
  g_clear_object (&pass->composite);
  g_clear_object (&pass->scene_depth);
  g_clear_object (&pass->selected_depth);
  g_clear_object (&pass->mask_target);
  for (int i = 0; i < 2; i++)
    {
      g_clear_object (&pass->edges[i]);
      g_clear_object (&pass->blur_targets[i]);
    }
  G_OBJECT_CLASS (gthree_outline_pass_parent_class)->finalize (object);
}

static void
gthree_outline_pass_class_init (GthreeOutlinePassClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = outline_finalize;
  GTHREE_PASS_CLASS (klass)->render = outline_render;
  GTHREE_PASS_CLASS (klass)->set_size = outline_resize;
}

/**
 * gthree_outline_pass_new:
 * @scene: scene containing the selected objects
 * @camera: camera used to render the scene
 *
 * Draws visible and occluded outlines around selected meshes and descendants
 * of selected groups. Add after the scene's render pass and before output
 * conversion. Thickness uses half-resolution pixels. Pulse period uses seconds
 * supplied by gthree_effect_composer_render().
 *
 * Returns: (transfer full): an outline pass
 */
GthreePass *
gthree_outline_pass_new (GthreeScene *scene, GthreeCamera *camera)
{
  GthreeOutlinePass *pass = g_object_new (GTHREE_TYPE_OUTLINE_PASS, NULL);
  pass->scene = g_object_ref (scene);
  pass->camera = g_object_ref (camera);
  return GTHREE_PASS (pass);
}

/**
 * gthree_outline_pass_add_selected_object:
 * @pass: an outline pass
 * @object: a mesh or a parent whose mesh descendants should be outlined
 *
 * Adds @object to the selection and takes a reference to it. Repeated additions of the same
 * object have no effect.
 */
void
gthree_outline_pass_add_selected_object (GthreeOutlinePass *pass, GthreeObject *object)
{
  g_return_if_fail (GTHREE_IS_OBJECT (object));
  if (!g_ptr_array_find (pass->selected, object, NULL))
    g_ptr_array_add (pass->selected, g_object_ref (object));
}

/**
 * gthree_outline_pass_remove_selected_object:
 * @pass: an outline pass
 * @object: an object previously added to the selection
 *
 * Removes @object from the selection and releases the pass's reference to it.
 */
void
gthree_outline_pass_remove_selected_object (GthreeOutlinePass *pass, GthreeObject *object)
{
  g_ptr_array_remove (pass->selected, object);
}

/**
 * gthree_outline_pass_clear_selection:
 * @pass: an outline pass
 *
 * Removes all selected objects and releases their references.
 */
void
gthree_outline_pass_clear_selection (GthreeOutlinePass *pass)
{
  g_ptr_array_set_size (pass->selected, 0);
}

const graphene_vec3_t *
gthree_outline_pass_get_visible_edge_color (GthreeOutlinePass *pass)
{
  return &pass->visible_color;
}

void
gthree_outline_pass_set_visible_edge_color (GthreeOutlinePass *pass, const graphene_vec3_t *color)
{
  pass->visible_color = *color;
}

const graphene_vec3_t *
gthree_outline_pass_get_hidden_edge_color (GthreeOutlinePass *pass)
{
  return &pass->hidden_color;
}

void
gthree_outline_pass_set_hidden_edge_color (GthreeOutlinePass *pass, const graphene_vec3_t *color)
{
  pass->hidden_color = *color;
}

float
gthree_outline_pass_get_edge_strength (GthreeOutlinePass *pass)
{
  return pass->strength;
}
void
gthree_outline_pass_set_edge_strength (GthreeOutlinePass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->strength = value;
}
float
gthree_outline_pass_get_edge_thickness (GthreeOutlinePass *pass)
{
  return pass->thickness;
}
/**
 * gthree_outline_pass_set_edge_thickness:
 * @pass: an outline pass
 * @thickness: edge thickness in half-resolution pixels
 *
 * Changes the outline width in the edge detection buffer, whose dimensions are half those of
 * the scene image.
 */
void
gthree_outline_pass_set_edge_thickness (GthreeOutlinePass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->thickness = value;
}
float
gthree_outline_pass_get_edge_glow (GthreeOutlinePass *pass)
{
  return pass->glow;
}
void
gthree_outline_pass_set_edge_glow (GthreeOutlinePass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->glow = value;
}
float
gthree_outline_pass_get_pulse_period (GthreeOutlinePass *pass)
{
  return pass->pulse;
}
/**
 * gthree_outline_pass_set_pulse_period:
 * @pass: an outline pass
 * @seconds: the period in seconds, or zero to disable pulsing
 *
 * Sets the time for the outline colors to complete a pulse. Pass elapsed time to
 * gthree_effect_composer_render() to advance it.
 */
void
gthree_outline_pass_set_pulse_period (GthreeOutlinePass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->pulse = value;
}
