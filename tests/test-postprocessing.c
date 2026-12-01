#include "resource-test-utils.h"
#include <math.h>

typedef struct {
  GthreePass parent;
  int width, height;
  float pixel[4];
} CapturePass;
typedef struct {
  GthreePassClass parent_class;
} CapturePassClass;
G_DEFINE_TYPE (CapturePass, capture_pass, GTHREE_TYPE_PASS)

static void
capture_resize (GthreePass *base, int width, int height)
{
  CapturePass *pass = (CapturePass *) base;
  pass->width = width;
  pass->height = height;
}

static void
capture_render (GthreePass *base,
                GthreeRenderer *renderer,
                GthreeRenderTarget *write,
                GthreeRenderTarget *read,
                float delta,
                gboolean screen,
                gboolean mask)
{
  CapturePass *pass = (CapturePass *) base;
  cairo_rectangle_int_t area = { pass->width / 2, pass->height / 2, 1, 1 };
  g_assert_cmpint (gthree_render_target_get_width (read), ==, pass->width);
  g_assert_cmpint (gthree_render_target_get_height (read), ==, pass->height);
  g_assert_cmpint (gthree_texture_get_memory_format (gthree_render_target_get_texture (read)), ==,
                   GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  g_assert_true (gthree_render_target_read_pixels (
      read, renderer, 0, 0, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, (guint8 *) pass->pixel,
      sizeof pass->pixel, 0, FALSE, NULL));
}

static void
capture_pass_init (CapturePass *pass)
{
  GthreePass *base = GTHREE_PASS (pass);
  base->need_swap = FALSE;
  base->can_render_to_screen = FALSE;
}

static void
capture_pass_class_init (CapturePassClass *klass)
{
  GTHREE_PASS_CLASS (klass)->set_size = capture_resize;
  GTHREE_PASS_CLASS (klass)->render = capture_render;
}

static float
srgb (float value)
{
  return value <= 0.0031308f ? value * 12.92f : 1.055f * powf (value, 1.f / 2.4f) - 0.055f;
}

static void
hdr_composer (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  graphene_vec3_t color;
  const float input[] = { 4, 2, 1 };
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&color, 4, 2, 1));
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeEffectComposer) composer = gthree_effect_composer_new ();
  g_autoptr(GthreePass) render = gthree_render_pass_new (scene, camera, NULL);
  g_autoptr(GthreePass) before = g_object_new (capture_pass_get_type (), NULL);
  g_autoptr(GthreePass) output = gthree_output_pass_new ();
  g_autoptr(GthreePass) after = g_object_new (capture_pass_get_type (), NULL);
  gthree_renderer_set_pixel_ratio (fixture->renderer, 2);
  gthree_renderer_set_size (fixture->renderer, 16, 16);
  gthree_effect_composer_set_size (composer, 9, 7);
  gthree_effect_composer_set_render_to_screen (composer, FALSE);
  g_assert_false (gthree_effect_composer_get_render_to_screen (composer));
  gthree_effect_composer_add_pass (composer, render);
  gthree_effect_composer_add_pass (composer, before);
  gthree_effect_composer_add_pass (composer, output);
  gthree_renderer_set_tone_mapping (fixture->renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_renderer_set_tone_mapping_exposure (fixture->renderer, 1.3);
  g_autoptr(GthreeRenderTarget) saved = gthree_render_target_new_cube (16);
  GthreeTexture *texture = gthree_render_target_get_texture (saved);
  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, saved, 4, 1, NULL));
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  gthree_effect_composer_add_pass (composer, after);
  g_assert_cmpint (((CapturePass *) after)->width, ==, 18);
  for (int frame = 0; frame < 2; frame++)
    {
      gthree_effect_composer_render (composer, fixture->renderer, 0);
      for (int c = 0; c < 3; c++)
        {
          g_assert_cmpfloat_with_epsilon (((CapturePass *) before)->pixel[c], input[c], 0.001);
          float value = input[c] * 1.3f;
          g_assert_cmpfloat_with_epsilon (((CapturePass *) after)->pixel[c],
                                          srgb (value / (1 + value)), 0.002);
        }
      g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);
      g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
      g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, 1);
      g_assert_cmpint (gthree_renderer_get_tone_mapping (fixture->renderer), ==,
                       GTHREE_TONE_MAPPING_REINHARD);
    }
  gthree_pass_set_enabled (output, FALSE);
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  for (int c = 0; c < 3; c++)
    {
      float value = input[c] * 1.3f;
      g_assert_cmpfloat_with_epsilon (((CapturePass *) before)->pixel[c], value / (1 + value),
                                      0.002);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
output_alpha (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (8, 8);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (source, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_texture_format (dest, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  g_autoptr(GthreePass) pass = gthree_output_pass_new ();
  graphene_vec3_t color;
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 0.5, 2, 4));
  gthree_renderer_set_clear_alpha (fixture->renderer, 0.25);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, source, 0, 0, NULL));
  gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
  gthree_renderer_set_tone_mapping (fixture->renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_pass_render (pass, fixture->renderer, dest, source, 0, FALSE, FALSE);
  float pixel[4];
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], srgb (0.5f / 1.5f), 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[1], srgb (2.f / 3.f), 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[2], srgb (4.f / 5.f), 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[3], 0.25, 0.001);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
unreal_bloom (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (64, 32);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (64, 32);
  gthree_render_target_set_texture_format (source, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_texture_format (dest, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new ();
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms,
      "varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position, 1.0); }",
      "varying vec2 vUv; void main() { gl_FragColor = abs(vUv.x-0.5)<0.06 && abs(vUv.y-0.5)<0.12 ? vec4(8,4,2,1) : vec4(0.05,0.05,0.05,0.25); }");
  g_autoptr(GthreePass) draw = gthree_shader_pass_new (shader, NULL);
  gthree_pass_render (draw, fixture->renderer, source, source, 0, FALSE, FALSE);
  g_autoptr(GthreePass) bloom = gthree_unreal_bloom_pass_new (0, 0, 1);
  float pixel[4];
  gthree_pass_render (bloom, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (40, 16, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 0.05, 0.001);
  g_assert_cmpfloat_with_epsilon (pixel[3], 0.25, 0.001);
  gthree_unreal_bloom_pass_set_strength (GTHREE_UNREAL_BLOOM_PASS (bloom), 1);
  gthree_pass_render (bloom, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (40, 16, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat (pixel[0], >, 0.1);
  glReadPixels (32, 16, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat (pixel[0], >, 8);
  gthree_unreal_bloom_pass_set_radius (GTHREE_UNREAL_BLOOM_PASS (bloom), 1);
  gthree_pass_render (bloom, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (40, 16, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_true (isfinite (pixel[0]));
  gthree_unreal_bloom_pass_set_threshold (GTHREE_UNREAL_BLOOM_PASS (bloom), 20);
  gthree_pass_render (bloom, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (40, 16, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 0.05, 0.001);
  g_assert_cmpfloat_with_epsilon (pixel[3], 0.25, 0.001);
  gthree_render_target_set_size (source, 1, 3);
  gthree_render_target_set_size (dest, 1, 3);
  gthree_pass_render (draw, fixture->renderer, source, source, 0, FALSE, FALSE);
  gthree_pass_render (bloom, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (0, 1, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_true (isfinite (pixel[0]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/postprocessing/hdr-composer", Fixture, NULL, setup, hdr_composer, teardown);
  g_test_add ("/postprocessing/output-alpha", Fixture, NULL, setup, output_alpha, teardown);
  g_test_add ("/postprocessing/unreal-bloom", Fixture, NULL, setup, unreal_bloom, teardown);
  return g_test_run ();
}
