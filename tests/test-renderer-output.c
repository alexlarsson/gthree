#include "resource-test-utils.h"
#include <math.h>

typedef struct {
  GthreePass parent;
  int width, height, calls;
  int samples;
  GthreeMemoryFormat format;
  float pixel[4];
} ProbePass;
typedef struct {
  GthreePassClass parent;
} ProbePassClass;
G_DEFINE_TYPE (ProbePass, probe_pass, GTHREE_TYPE_PASS)

static void
probe_resize (GthreePass *base, int width, int height)
{
  ProbePass *pass = (ProbePass *) base;
  pass->width = width;
  pass->height = height;
}

static void
probe_render (GthreePass *base,
              GthreeRenderer *renderer,
              GthreeRenderTarget *write,
              GthreeRenderTarget *read,
              float delta,
              gboolean screen,
              gboolean mask)
{
  ProbePass *pass = (ProbePass *) base;
  pass->calls++;
  g_assert_false (screen);
  g_assert_false (mask);
  g_assert_cmpfloat (delta, >=, 0);
  g_assert_cmpint (gthree_render_target_get_width (read), ==, pass->width);
  g_assert_cmpint (gthree_render_target_get_height (read), ==, pass->height);
  pass->samples = gthree_render_target_get_effective_samples (read, renderer);
  pass->format = gthree_texture_get_memory_format (gthree_render_target_get_texture (read));
  cairo_rectangle_int_t area = { pass->width / 2, pass->height / 2, 1, 1 };
  g_assert_true (gthree_render_target_read_pixels (
      read, renderer, 0, 0, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, (guint8 *) pass->pixel,
      sizeof pass->pixel, 0, FALSE, NULL));
}

static void
probe_pass_init (ProbePass *pass)
{
  GTHREE_PASS (pass)->need_swap = FALSE;
}

static void
probe_pass_class_init (ProbePassClass *klass)
{
  GTHREE_PASS_CLASS (klass)->set_size = probe_resize;
  GTHREE_PASS_CLASS (klass)->render = probe_render;
}

static GthreeMesh *
add_plane (GthreeScene *scene, float r, float g, float b)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  graphene_vec3_t color;
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&color, r, g, b));
  GthreeMesh *mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  return mesh;
}

static GthreeCamera *
new_camera (void)
{
  GthreeCamera *camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  return camera;
}

static float
srgb (float value)
{
  return value <= 0.0031308f ? value * 12.92f : 1.055f * powf (value, 1.f / 2.4f) - 0.055f;
}

static void
assert_pixel (float r, float g, float b)
{
  guint8 pixel[4];
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  float values[] = { r, g, b };
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c] / 255.f, srgb (values[c]), 2.f / 255);
}

static void
output_transform (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  GthreeRenderer *renderer = fixture->renderer;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) mesh = add_plane (scene, 4, 2, 1);
  g_autoptr(GthreePass) probe = g_object_new (probe_pass_get_type (), NULL);
  ProbePass *capture = (ProbePass *) probe;
  g_autoptr(GPtrArray) effects = g_ptr_array_new ();
  g_ptr_array_add (effects, probe);
  gthree_renderer_set_size (renderer, 32, 32);
  g_assert_cmpint (gthree_renderer_get_output_buffer_type (renderer), ==,
                   GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE);
  g_assert_cmpint (gthree_renderer_get_output_buffer_samples (renderer), ==, 0);
  gthree_renderer_set_tone_mapping (renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_renderer_set_tone_mapping_exposure (renderer, 1.5);
  int samples = GPOINTER_TO_INT (data);
  for (int type = GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT; type <= GTHREE_OUTPUT_BUFFER_TYPE_FLOAT;
       type++)
    {
      g_object_set (renderer, "output-buffer-type", type, "output-buffer-samples", samples, NULL);
      gthree_renderer_set_effects (renderer, effects);
      g_assert_true (gthree_renderer_get_effects (renderer) != effects);
      for (int frame = 0; frame < 3; frame++)
        {
          gthree_pass_set_enabled (probe, frame != 1);
          g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
          assert_pixel (6.f / 7, 3.f / 4, 1.5f / 2.5f);
          g_assert_null (gthree_renderer_get_render_target (renderer));
          g_assert_cmpint (gthree_renderer_get_tone_mapping (renderer), ==,
                           GTHREE_TONE_MAPPING_REINHARD);
        }
      g_assert_cmpfloat_with_epsilon (capture->pixel[0], 4, 0.001);
      g_assert_cmpfloat_with_epsilon (capture->pixel[1], 2, 0.001);
      g_assert_cmpint (capture->format, ==,
                       type == GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT
                           ? GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT
                           : GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
      if (samples > 1)
        g_assert_cmpint (capture->samples, >, 1);
      gthree_renderer_set_effects (renderer, NULL);
      g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
      assert_pixel (6.f / 7, 3.f / 4, 1.5f / 2.5f);
    }
  gthree_renderer_set_effects (renderer, effects);
  int calls = capture->calls;
  g_assert_true (gthree_renderer_compile (renderer, scene, camera, NULL));
  g_assert_cmpint (capture->calls, ==, calls);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  g_assert_true (gthree_renderer_get_render_target (renderer) == target);
  g_assert_cmpint (capture->calls, ==, calls);
  float pixel[4];
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 4, 0.001);
  g_assert_true (gthree_renderer_set_render_target (renderer, NULL, 0, 0, NULL));
  gthree_renderer_set_effects (renderer, NULL);
  gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE);
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  assert_pixel (6.f / 7, 3.f / 4, 1.5f / 2.5f);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static GthreePass *
shader_pass (const char *fragment)
{
  GthreeUniformsDefinition defs[] = { { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL } };
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new_from_definitions (defs, 1);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms,
      "varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position, 1.0); }", fragment);
  return gthree_shader_pass_new (shader, NULL);
}

static void
ordered_effects (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  GthreeRenderer *renderer = fixture->renderer;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) mesh = add_plane (scene, 0.1, 0.2, 0.3);
  g_autoptr(GthreePass) twice = shader_pass (
      "uniform sampler2D tDiffuse; varying vec2 vUv; void main() { gl_FragColor = texture2D(tDiffuse,vUv)*2.0; }");
  g_autoptr(GthreePass) add = shader_pass (
      "uniform sampler2D tDiffuse; varying vec2 vUv; void main() { gl_FragColor = texture2D(tDiffuse,vUv)+vec4(0.1,0.1,0.1,0); }");
  g_autoptr(GthreePass) probe = g_object_new (probe_pass_get_type (), NULL);
  g_autoptr(GPtrArray) effects = g_ptr_array_new ();
  g_ptr_array_add (effects, twice);
  g_ptr_array_add (effects, add);
  g_ptr_array_add (effects, probe);
  gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
  gthree_renderer_set_effects (renderer, effects);
  g_ptr_array_set_size (effects, 0);
  g_assert_cmpuint (gthree_renderer_get_effects (renderer)->len, ==, 3);
  gthree_renderer_set_pixel_ratio (renderer, 2);
  gthree_renderer_set_size (renderer, 24, 24);
  for (int frame = 0; frame < 3; frame++)
    {
      gthree_renderer_set_viewport (renderer, 4, 3, 10 + frame, 12 + frame);
      gthree_renderer_set_scissor (renderer, 6, 5, 6, 7);
      gthree_renderer_set_scissor_test (renderer, TRUE);
      graphene_rect_t viewport = *gthree_renderer_get_viewport (renderer);
      graphene_rect_t scissor = *gthree_renderer_get_scissor (renderer);
      g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
      ProbePass *capture = (ProbePass *) probe;
      g_assert_cmpint (capture->width, ==, 2 * (10 + frame));
      g_assert_cmpint (capture->height, ==, 2 * (12 + frame));
      g_assert_cmpfloat_with_epsilon (capture->pixel[0], 0.3, 0.001);
      g_assert_cmpfloat_with_epsilon (capture->pixel[1], 0.5, 0.001);
      g_assert_cmpfloat_with_epsilon (capture->pixel[2], 0.7, 0.001);
      g_assert_true (graphene_rect_equal (gthree_renderer_get_viewport (renderer), &viewport));
      g_assert_true (graphene_rect_equal (gthree_renderer_get_scissor (renderer), &scissor));
      g_assert_true (gthree_renderer_get_scissor_test (renderer));
      GLint actual[4];
      glGetIntegerv (GL_VIEWPORT, actual);
      g_assert_cmpint (actual[0], ==, 8);
      g_assert_cmpint (actual[1], ==, 6);
      g_assert_cmpint (actual[2], ==, capture->width);
      assert_pixel (0.3, 0.5, 0.7);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
render_pass_and_errors (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  GthreeRenderer *renderer = fixture->renderer;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeScene) alternate = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) mesh = add_plane (scene, 1, 0, 0);
  g_autoptr(GthreeMesh) other = add_plane (alternate, 0, 1, 0);
  g_autoptr(GthreePass) render = gthree_render_pass_new (alternate, camera, NULL);
  g_autoptr(GPtrArray) effects = g_ptr_array_new ();
  g_ptr_array_add (effects, render);
  gthree_renderer_set_size (renderer, 32, 32);
  gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
  gthree_renderer_set_effects (renderer, effects);
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  assert_pixel (0, 1, 0);
  gthree_pass_set_enabled (render, FALSE);
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  assert_pixel (1, 0, 0);
  g_autoptr(GthreePass) broken = shader_pass ("invalid shader");
  g_ptr_array_add (effects, broken);
  gthree_renderer_set_effects (renderer, effects);
  g_autoptr(GError) error = NULL;
  g_assert_false (gthree_renderer_render (renderer, scene, camera, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_SHADER);
  g_assert_null (gthree_renderer_get_render_target (renderer));
  gthree_pass_set_enabled (broken, FALSE);
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  assert_pixel (1, 0, 0);
  gthree_renderer_set_effects (renderer, NULL);
  gthree_renderer_set_tone_mapping (renderer, GTHREE_TONE_MAPPING_NONE);
  g_autoptr(GthreePass) probe = g_object_new (probe_pass_get_type (), NULL);
  g_ptr_array_set_size (effects, 0);
  g_ptr_array_add (effects, probe);
  gthree_renderer_set_effects (renderer, effects);
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  g_assert_cmpint (((ProbePass *) probe)->calls, ==, 1);
  gthree_renderer_set_effects (renderer, NULL);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
neutral_effects (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  GthreeRenderer *renderer = fixture->renderer;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) mesh = add_plane (scene, 0.25, 2, 4);
  g_autoptr(GthreePass) ao = gthree_gtao_pass_new (scene, camera);
  g_autoptr(GthreePass) bloom = gthree_unreal_bloom_pass_new (0, 0, 1);
  g_autoptr(GthreePass) outline = gthree_outline_pass_new (scene, camera);
  gthree_gtao_pass_set_blend_intensity (GTHREE_GTAO_PASS (ao), 0);
  g_autoptr(GPtrArray) effects = g_ptr_array_new ();
  g_ptr_array_add (effects, ao);
  g_ptr_array_add (effects, bloom);
  g_ptr_array_add (effects, outline);
  gthree_renderer_set_size (renderer, 32, 32);
  for (int mapping = GTHREE_TONE_MAPPING_NONE; mapping <= GTHREE_TONE_MAPPING_NEUTRAL; mapping++)
    {
      guint8 direct[4], pixel[4];
      gthree_renderer_set_effects (renderer, NULL);
      gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE);
      gthree_renderer_set_tone_mapping (renderer, mapping);
      gthree_renderer_set_tone_mapping_exposure (renderer, 1.3);
      g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
      glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, direct);
      gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
      for (int mode = 0; mode < 5; mode++)
        {
          gthree_pass_set_enabled (ao, mode == 1 || mode == 4);
          gthree_pass_set_enabled (bloom, mode == 2 || mode == 4);
          gthree_pass_set_enabled (outline, mode == 3 || mode == 4);
          gthree_renderer_set_effects (renderer, mode == 0 ? NULL : effects);
          g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
          glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
          for (int c = 0; c < 3; c++)
            g_assert_cmpint (abs ((int) pixel[c] - direct[c]), <=, 1);
        }
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

typedef struct {
  GthreeScene *scene;
  GthreeCamera *camera;
  gboolean called;
} NestedRender;

static void
render_nested (GthreeObject *object,
               GthreeRenderer *renderer,
               GthreeScene *scene,
               GthreeCamera *camera,
               gpointer data)
{
  NestedRender *nested = data;
  if (nested->called)
    return;
  nested->called = TRUE;
  g_autoptr(GthreeRenderTarget) saved = g_object_ref (gthree_renderer_get_render_target (renderer));
  graphene_rect_t viewport = *gthree_renderer_get_viewport (renderer);
  g_assert_true (gthree_renderer_set_render_target (renderer, NULL, 0, 0, NULL));
  gthree_renderer_set_viewport (renderer, 0, 0, 8, 8);
  g_assert_true (gthree_renderer_render (renderer, nested->scene, nested->camera, NULL));
  gthree_renderer_set_effects (renderer, NULL);
  gthree_renderer_set_viewport (renderer, viewport.origin.x, viewport.origin.y, viewport.size.width,
                                viewport.size.height);
  g_assert_true (gthree_renderer_set_render_target (renderer, saved, 0, 0, NULL));
}

static void
nested_rendering (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  GthreeRenderer *renderer = fixture->renderer;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeScene) nested_scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) mesh = add_plane (scene, 4, 2, 1);
  g_autoptr(GthreeMesh) other = add_plane (nested_scene, 1, 0, 0);
  g_autoptr(GthreePass) probe = g_object_new (probe_pass_get_type (), NULL);
  g_autoptr(GPtrArray) effects = g_ptr_array_new ();
  g_ptr_array_add (effects, probe);
  gthree_renderer_set_size (renderer, 32, 32);
  gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
  gthree_renderer_set_tone_mapping (renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_renderer_set_effects (renderer, effects);
  NestedRender nested = { nested_scene, camera, FALSE };
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), render_nested, &nested, NULL);
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  g_assert_true (nested.called);
  g_assert_cmpint (((ProbePass *) probe)->calls, ==, 2);
  g_assert_cmpint (((ProbePass *) probe)->width, ==, 32);
  g_assert_cmpfloat_with_epsilon (((ProbePass *) probe)->pixel[0], 4, 0.001);
  g_assert_cmpuint (gthree_renderer_get_effects (renderer)->len, ==, 0);
  assert_pixel (4.f / 5, 2.f / 3, 0.5);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/renderer-output/transform", Fixture, NULL, setup, output_transform, teardown);
  g_test_add ("/renderer-output/transform-msaa", Fixture, GINT_TO_POINTER (4), setup,
              output_transform, teardown);
  g_test_add ("/renderer-output/ordered-effects", Fixture, NULL, setup, ordered_effects, teardown);
  g_test_add ("/renderer-output/render-pass-and-errors", Fixture, NULL, setup,
              render_pass_and_errors, teardown);
  g_test_add ("/renderer-output/neutral-effects", Fixture, NULL, setup, neutral_effects, teardown);
  g_test_add ("/renderer-output/nested-rendering", Fixture, NULL, setup, nested_rendering,
              teardown);
  return g_test_run ();
}
