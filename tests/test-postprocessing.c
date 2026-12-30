#include "resource-test-utils.h"
#include <math.h>

typedef struct {
  GthreePass parent;
  int width, height;
  int samples;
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
  g_assert_cmpint (gthree_render_target_get_samples (read), ==, pass->samples);
  g_assert_cmpint (gthree_render_target_get_samples (write), ==, pass->samples);
  if (pass->samples)
    g_assert_cmpint (gthree_render_target_get_effective_samples (read, renderer), >, 1);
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
render_pass_override (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMeshBasicMaterial) override = gthree_mesh_basic_material_new ();
  graphene_vec3_t color;
  gthree_mesh_basic_material_set_color (override, graphene_vec3_init (&color, 1, 0, 0));
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreePass) pass = gthree_render_pass_new (scene, camera, GTHREE_MATERIAL (override));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);

  for (int i = 0; i < 2; i++)
    {
      GthreeMaterial *previous = i ? GTHREE_MATERIAL (material) : NULL;
      gthree_scene_set_override_material (scene, previous);
      gthree_pass_render (pass, fixture->renderer, NULL, target, 0, FALSE, FALSE);
      g_assert_true (gthree_scene_get_override_material (scene) == previous);
      guint8 pixel[4];
      const guint8 red[] = { 255, 0, 0, 255 };
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpmem (pixel, sizeof pixel, red, sizeof red);
    }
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
  int samples = GPOINTER_TO_INT (data);
  gthree_effect_composer_set_samples (composer, samples);
  ((CapturePass *) before)->samples = samples;
  ((CapturePass *) after)->samples = samples;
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
  for (int frame = 0; frame < 3; frame++)
    {
      GthreeToneMapping mapping =
          frame == 1 ? GTHREE_TONE_MAPPING_NONE : GTHREE_TONE_MAPPING_REINHARD;
      float exposure = frame == 2 ? 0.7f : 1.3f;
      gthree_renderer_set_tone_mapping (fixture->renderer, mapping);
      gthree_renderer_set_tone_mapping_exposure (fixture->renderer, exposure);
      gthree_effect_composer_render (composer, fixture->renderer, 0);
      for (int c = 0; c < 3; c++)
        {
          g_assert_cmpfloat_with_epsilon (((CapturePass *) before)->pixel[c], input[c], 0.001);
          float value = input[c] * exposure;
          float expected = mapping == GTHREE_TONE_MAPPING_NONE ? input[c] : value / (1 + value);
          g_assert_cmpfloat_with_epsilon (((CapturePass *) after)->pixel[c], srgb (expected),
                                          0.002);
        }
      g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);
      g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
      g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, 1);
      g_assert_cmpint (gthree_renderer_get_tone_mapping (fixture->renderer), ==, mapping);
    }
  gthree_renderer_set_pixel_ratio (fixture->renderer, 1);
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  g_assert_cmpint (((CapturePass *) before)->width, ==, 9);
  g_assert_cmpint (((CapturePass *) before)->height, ==, 7);
  g_autoptr(GthreePass) late = g_object_new (capture_pass_get_type (), NULL);
  ((CapturePass *) late)->samples = samples;
  gthree_effect_composer_add_pass (composer, late);
  g_assert_cmpint (((CapturePass *) late)->width, ==, 9);
  gthree_renderer_set_pixel_ratio (fixture->renderer, 2);
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  g_assert_cmpint (((CapturePass *) before)->width, ==, 18);
  g_assert_cmpint (((CapturePass *) before)->height, ==, 14);
  g_assert_cmpint (((CapturePass *) late)->width, ==, 18);
  g_autoptr(GthreeRenderTarget) custom = gthree_render_target_new (8, 6);
  gthree_render_target_set_texture_format (custom, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_samples (custom, samples);
  gthree_effect_composer_reset (composer, fixture->renderer, custom);
  g_assert_cmpint (gthree_effect_composer_get_samples (composer), ==, samples);
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  g_assert_cmpint (((CapturePass *) before)->width, ==, 8);
  gthree_renderer_set_pixel_ratio (fixture->renderer, 1);
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  g_assert_cmpint (((CapturePass *) before)->width, ==, 8);
  g_assert_cmpint (((CapturePass *) before)->height, ==, 6);
  gthree_pass_set_enabled (output, FALSE);
  gthree_effect_composer_render (composer, fixture->renderer, 0);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (((CapturePass *) before)->pixel[c], input[c], 0.002);
  for (int mode = 0; mode < 3; mode++)
    {
      int count = mode == 1 ? 4 : 0;
      gthree_effect_composer_set_samples (composer, count);
      ((CapturePass *) before)->samples = count;
      ((CapturePass *) after)->samples = count;
      ((CapturePass *) late)->samples = count;
      gthree_effect_composer_render (composer, fixture->renderer, 0);
      g_assert_cmpfloat_with_epsilon (((CapturePass *) before)->pixel[0], input[0], 0.002);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
render_target_depth_precision (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const int width = 256, height = 192;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_perspective_camera_new (40, (float) width / height, 1, 2000));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 180, 130, 450);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 15, 0);
  g_autoptr(GthreeMeshBasicMaterial) box_material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMeshBasicMaterial) floor_material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (box_material, graphene_vec3_x_axis ());
  gthree_mesh_basic_material_set_color (floor_material, graphene_vec3_z_axis ());
  g_autoptr(GthreeGeometry) box_geometry = gthree_geometry_new_box (80, 80, 80, 1, 1, 1);
  g_autoptr(GthreeGeometry) floor_geometry = gthree_geometry_new_plane (2000, 2000, 1, 1);
  g_autoptr(GthreeMesh) box = gthree_mesh_new (box_geometry, GTHREE_MATERIAL (box_material));
  g_autoptr(GthreeMesh) floor = gthree_mesh_new (floor_geometry, GTHREE_MATERIAL (floor_material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (floor), 0, -40, 0);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (box));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (floor));
  g_autoptr(GthreeRenderTarget) reference = gthree_render_target_new (width, height);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (width, height);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  g_autofree guint8 *expected = g_malloc (width * height * 4);
  g_autofree guint8 *actual = g_malloc (width * height * 4);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, reference, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, expected);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  int different = 0;
  for (int p = 0; p < width * height; p++)
    different += memcmp (expected + 4 * p, actual + 4 * p, 4) != 0;
  g_test_message ("Disabling stencil changed %d pixels at the box/floor intersection", different);
  g_assert_cmpint (different, ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
material_tone_mapping (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  graphene_vec3_t color;
  const float input[] = { 0.5, 0.25, 0.125 };
  gthree_mesh_basic_material_set_color (material,
                                        graphene_vec3_init (&color, input[0], input[1], input[2]));
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  gthree_renderer_set_size (fixture->renderer, 8, 8);
  gthree_renderer_set_tone_mapping (fixture->renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_renderer_set_tone_mapping_exposure (fixture->renderer, 1.5);
  g_assert_true (gthree_material_get_tone_mapped (GTHREE_MATERIAL (material)));
  for (int frame = 0; frame < 3; frame++)
    {
      gboolean enabled = frame != 1;
      gthree_material_set_tone_mapped (GTHREE_MATERIAL (material), enabled);
      g_autoptr(GthreeMaterial) clone = gthree_material_clone (GTHREE_MATERIAL (material));
      g_assert_cmpint (gthree_material_get_tone_mapped (clone), ==, enabled);
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      float pixel[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
      for (int c = 0; c < 3; c++)
        g_assert_cmpfloat_with_epsilon (pixel[c], input[c], 0.0001);
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, NULL, 0, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      guint8 screen[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, screen);
      for (int c = 0; c < 3; c++)
        {
          float value = input[c] * 1.5f;
          float expected = srgb (enabled ? value / (1 + value) : input[c]);
          g_assert_cmpfloat_with_epsilon (screen[c] / 255.f, expected, 2.f / 255);
        }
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
fxaa (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const int width = 32, height = 24;
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (width, height);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (width, height);
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new ();
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms,
      "varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position, 1.0); }",
      "varying vec2 vUv; void main() { gl_FragColor = vec4(vec3(step(vUv.x, 0.7 * vUv.y + 0.1)), 0.5); }");
  g_autoptr(GthreePass) draw = gthree_shader_pass_new (shader, NULL);
  g_autoptr(GthreePass) effect = gthree_fxaa_pass_new ();
  gthree_pass_render (draw, fixture->renderer, source, source, 0, FALSE, FALSE);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  guint8 pixels[width * height * 4];
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  int smoothed = 0;
  for (int i = 0; i < width * height; i++)
    {
      smoothed += pixels[4 * i] > 0 && pixels[4 * i] < 255;
      g_assert_cmpint (ABS ((int) pixels[4 * i + 3] - 128), <=, 1);
    }
  g_assert_cmpint (smoothed, >, height / 2);
  g_assert_cmpint (pixels[0], ==, 255);
  g_assert_cmpint (pixels[4 * (width - 1)], ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
bokeh (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const int width = 64, height = 32;
  gboolean perspective = GPOINTER_TO_INT (data);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = perspective
      ? GTHREE_CAMERA (gthree_perspective_camera_new (90, 2, 0.1, 20))
      : GTHREE_CAMERA (gthree_orthographic_camera_new (-2, 2, 1, -1, 0.1, 20));
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  for (int i = 0; i < 2; i++)
    {
      float distance = i ? 5 : 3;
      float scale = perspective ? distance : 1;
      g_autoptr(GthreeMesh) mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
      gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), i ? scale : -scale, 0, -distance);
      gthree_object_set_scale_xyz (GTHREE_OBJECT (mesh), scale, scale, 1);
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
    }

  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (width, height);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (width, height);
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new ();
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms,
      "void main() { gl_Position = vec4(position, 1.0); }",
      "void main() { gl_FragColor = vec4(vec3(step(2.0, mod(gl_FragCoord.x, 4.0))), 0.5); }");
  g_autoptr(GthreePass) draw = gthree_shader_pass_new (shader, NULL);
  gthree_pass_render (draw, fixture->renderer, source, source, 0, FALSE, FALSE);
  g_autoptr(GthreePass) effect = gthree_bokeh_pass_new (scene, camera, 3, 0, 8);
  GthreeBokehPass *pass = GTHREE_BOKEH_PASS (effect);
  for (int step = 0; step < 3; step++)
    {
      if (step == 1)
        gthree_bokeh_pass_set_aperture (pass, 4);
      if (step == 2)
        gthree_bokeh_pass_set_focus (pass, 5);
      gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
      guint8 pixels[width * 4];
      glReadPixels (0, height / 2, width, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
      for (int x = 8; x < width - 8; x++)
        {
          if (step == 0 || (step == 1 && x < 24) || (step == 2 && x >= 40))
            g_assert_cmpint (pixels[4 * x], ==, x % 4 >= 2 ? 255 : 0);
          if ((step == 1 && x >= 40) || (step == 2 && x < 24))
            {
              g_assert_cmpint (pixels[4 * x], >, 40);
              g_assert_cmpint (pixels[4 * x], <, 215);
            }
          g_assert_cmpint (ABS ((int) pixels[4 * x + 3] - 128), <=, 1);
        }
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
ssr (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const int width = 64, height = 48;
  gboolean perspective = GPOINTER_TO_INT (data);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = perspective
      ? GTHREE_CAMERA (gthree_perspective_camera_new (50, (float) width / height, 0.1, 50))
      : GTHREE_CAMERA (gthree_orthographic_camera_new (-4, 4, 3, -3, 0.1, 50));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 3, 6);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 0, 0);
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (30, 30, 1, 1);
  g_autoptr(GthreeGeometry) cube = gthree_geometry_new_box (1.5, 1.5, 1.5, 1, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) blue = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMeshBasicMaterial) red = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (blue, graphene_vec3_z_axis ());
  gthree_mesh_basic_material_set_color (red, graphene_vec3_x_axis ());
  g_autoptr(GthreeMesh) floor = gthree_mesh_new (plane, GTHREE_MATERIAL (blue));
  g_autoptr(GthreeMesh) box = gthree_mesh_new (cube, GTHREE_MATERIAL (red));
  gthree_object_set_position_xyz (GTHREE_OBJECT (floor), 0, -1, 0);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (floor));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (box));
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (width, height);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (width, height);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, source, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  guint8 original[width * height * 4], output[width * height * 4];
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, original);

  g_autoptr(GthreePass) effect = gthree_ssr_pass_new (scene, camera);
  GthreeSsrPass *pass = GTHREE_SSR_PASS (effect);
  gthree_ssr_pass_set_max_distance (pass, 10);
  gthree_ssr_pass_add_reflector (pass, floor);
  gthree_ssr_pass_add_reflector (pass, floor);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, output);
  int reflected = 0;
  for (int i = 0; i < width * height; i++)
    {
      guint8 *before = original + 4 * i;
      guint8 *after = output + 4 * i;
      if (before[2] == 255)
        reflected += after[0] > 45 && after[2] < 210;
      else
        g_assert_cmpmem (before, 4, after, 4);
      g_assert_cmpint (before[3], ==, after[3]);
    }
  g_assert_cmpint (reflected, >, 10);

  gthree_ssr_pass_remove_reflector (pass, floor);
  gthree_ssr_pass_add_reflector (pass, box);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, output);
  for (int i = 0; i < width * height; i++)
    if (original[4 * i + 2] == 255)
      g_assert_cmpmem (original + 4 * i, 4, output + 4 * i, 4);
  gthree_ssr_pass_clear_reflectors (pass);
  gthree_ssr_pass_set_opacity (pass, 0);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, output);
  g_assert_cmpmem (original, sizeof original, output, sizeof output);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
lut (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  static const char cube[] =
      "# red runs fastest\n"
      "TITLE \"Test LUT\"\r\n"
      "LUT_3D_SIZE 2\n"
      "DOMAIN_MAX 2 1 1\n"
      "0 0 0\n"
      "0 2 0\n"
      "0 0 1.25\n"
      "0 2 1.25\n"
      "2 0 0\n"
      "2 2 0\n"
      "2 0 1.25\n"
      "3   2\t1.25 # last entry\n";
  g_autoptr(GBytes) bytes = g_bytes_new_static (cube, sizeof cube - 1);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreePass) effect = gthree_lut_pass_new_from_cube (bytes, 1, &error);
  g_assert_no_error (error);
  g_assert_nonnull (effect);
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (8, 8);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (source, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_texture_format (dest, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  const float input[] = { 0.5, 0.5, 0.75, 0.25 };
  const float graded[] = { 1.59375, 0.5, 0.625, 0.25 };
  graphene_vec3_t color;
  gthree_renderer_set_clear_color (fixture->renderer,
                                   graphene_vec3_init (&color, input[0], input[1], input[2]));
  gthree_renderer_set_clear_alpha (fixture->renderer, input[3]);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, source, 0, 0, NULL));
  gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
  for (int step = 0; step < 3; step++)
    {
      float intensity = step * 0.5;
      gthree_lut_pass_set_intensity (GTHREE_LUT_PASS (effect), intensity);
      gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
      float pixel[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
      for (int c = 0; c < 4; c++)
        g_assert_cmpfloat_with_epsilon (pixel[c], input[c] + (graded[c] - input[c]) * intensity,
                                        0.002);
    }

  static const guint8 atlas[] = {
    0, 0, 0,     0, 255, 0,
    0, 0, 255,   0, 255, 255,
    255, 0, 0,   255, 255, 0,
    255, 0, 255, 255, 255, 255,
  };
  g_autoptr(GBytes) atlas_data = g_bytes_new_static (atlas, sizeof atlas);
  g_autoptr(GthreeTexture) texture = gthree_texture_new_from_bytes (
      atlas_data, 2, 4, 6, GTHREE_MEMORY_FORMAT_R8G8B8, 0);
  g_autoptr(GthreePass) atlas_effect = gthree_lut_pass_new (texture, 2, 1);
  gthree_pass_render (atlas_effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  float pixel[4];
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], input[2], 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[1], input[0], 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[2], input[1], 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[3], input[3], 0.002);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);

  static const char malformed[] = "LUT_3D_SIZE 2\n0 0 0\n";
  g_autoptr(GBytes) invalid = g_bytes_new_static (malformed, sizeof malformed - 1);
  g_assert_null (gthree_lut_pass_new_from_cube (invalid, 1, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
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

static void
gtao (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const int width = 64, height = 48;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
          GPOINTER_TO_INT (data)
              ? GTHREE_CAMERA (gthree_perspective_camera_new (55, (float) width / height, 0.1, 20))
              : GTHREE_CAMERA (gthree_orthographic_camera_new (-2, 2, 1.5, -1.5, 0.1, 20));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 2, 2, 4);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 0, 0);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeGeometry) plane_geometry = gthree_geometry_new_plane (8, 8, 1, 1);
  g_autoptr(GthreeGeometry) box_geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  g_autoptr(GthreeMesh) plane = gthree_mesh_new (plane_geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeMesh) box = gthree_mesh_new (box_geometry, GTHREE_MATERIAL (material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (box), 0, 0, 0.5);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (plane));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (box));
  graphene_vec3_t background;
  gthree_scene_set_background_color (scene, graphene_vec3_init (&background, 0.2, 0.3, 0.4));
  g_autoptr(GthreePointsMaterial) points_material = gthree_points_material_new ();
  g_autoptr(GthreePoints) points =
                gthree_points_new (box_geometry, GTHREE_MATERIAL (points_material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (points), 100, 100, 100);
  gthree_object_enable_layer (GTHREE_OBJECT (points), 4);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (points));
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (width, height);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (width, height);
  gthree_render_target_set_texture_format (source, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_texture_format (dest, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_autoptr(GthreePass) render = gthree_render_pass_new (scene, camera, NULL);
  g_autoptr(GthreePass) effect = gthree_gtao_pass_new (scene, camera);
  GthreeGtaoPass *pass = GTHREE_GTAO_PASS (effect);
  gthree_gtao_pass_set_radius (pass, 1);
  gthree_gtao_pass_set_thickness (pass, 2);
  gthree_gtao_pass_set_denoise_radius (pass, 4);
  gthree_pass_render (render, fixture->renderer, source, source, 0, FALSE, FALSE);
  float original[width * height * 4], pixels[width * height * 4];
  glReadPixels (0, 0, width, height, GL_RGBA, GL_FLOAT, original);
  gthree_scene_set_override_material (scene, GTHREE_MATERIAL (material));
  gthree_renderer_set_tone_mapping (fixture->renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_renderer_set_shadow_map_enabled (fixture->renderer, TRUE);
  for (int output = GTHREE_GTAO_OUTPUT_AO; output <= GTHREE_GTAO_OUTPUT_DEPTH; output++)
    {
      gthree_gtao_pass_set_output (pass, output);
      gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
      glReadPixels (0, 0, width, height, GL_RGBA, GL_FLOAT, pixels);
      int dark = 0;
      for (int p = 0; p < width * height; p++)
        {
          for (int c = 0; c < 4; c++)
            {
              g_assert_true (isfinite (pixels[4 * p + c]));
              g_assert_cmpfloat (pixels[4 * p + c], >=, 0);
              g_assert_cmpfloat (pixels[4 * p + c], <=, 1.001);
            }
          dark += pixels[4 * p] < 0.95;
        }
      if (output <= GTHREE_GTAO_OUTPUT_DENOISED)
        {
          g_test_message ("AO output %d: %d occluded pixels", output, dark);
          g_assert_cmpint (dark, >, 10);
        }
      g_assert_true (gthree_scene_get_override_material (scene) == GTHREE_MATERIAL (material));
      g_assert_true (graphene_vec3_equal (gthree_scene_get_background_color (scene), &background));
      g_assert_cmpuint (gthree_object_get_layer_mask (GTHREE_OBJECT (points)), ==, 17);
      g_assert_true (gthree_object_get_visible (GTHREE_OBJECT (points)));
      g_assert_true (gthree_renderer_get_shadow_map_enabled (fixture->renderer));
      g_assert_cmpint (gthree_renderer_get_tone_mapping (fixture->renderer), ==,
                       GTHREE_TONE_MAPPING_REINHARD);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  gthree_gtao_pass_set_output (pass, GTHREE_GTAO_OUTPUT_COMPOSITE);
  gthree_gtao_pass_set_blend_intensity (pass, 0);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (0, 0, width, height, GL_RGBA, GL_FLOAT, pixels);
  for (int i = 0; i < width * height * 4; i++)
    g_assert_cmpfloat_with_epsilon (pixels[i], original[i], 0.001);
  gthree_object_set_visible (GTHREE_OBJECT (box), FALSE);
  gthree_object_set_visible (GTHREE_OBJECT (plane), FALSE);
  gthree_gtao_pass_set_output (pass, GTHREE_GTAO_OUTPUT_DENOISED);
  gthree_render_target_set_size (source, 32, 24);
  gthree_render_target_set_size (dest, 32, 24);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
  glReadPixels (0, 0, 32, 24, GL_RGBA, GL_FLOAT, pixels);
  for (int i = 0; i < 32 * 24 * 4; i++)
    g_assert_cmpfloat_with_epsilon (pixels[i], 1, 0.001);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
gtao_morph_normals (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeAttribute) positions =
                gthree_attribute_copy ("position", gthree_geometry_get_position (geometry));
  g_autoptr(GthreeAttribute) normals =
                gthree_attribute_copy ("normal", gthree_geometry_get_normal (geometry));
  for (int i = 0; i < gthree_attribute_get_count (normals); i++)
    gthree_attribute_set_xyz (normals, i, 0, 0.6, 0.8);
  gthree_geometry_add_morph_attribute (geometry, "position", positions);
  gthree_geometry_add_morph_attribute (geometry, "normal", normals);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreePass) effect = gthree_gtao_pass_new (scene, camera);
  gthree_gtao_pass_set_output (GTHREE_GTAO_PASS (effect), GTHREE_GTAO_OUTPUT_NORMAL);
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (8, 8);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (dest, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  for (int weight = 0; weight <= 1; weight++)
    {
      g_array_index (gthree_mesh_get_morph_targets (mesh), float, 0) = weight;
      gthree_pass_render (effect, fixture->renderer, dest, source, 0, FALSE, FALSE);
      float pixel[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
      g_assert_cmpfloat_with_epsilon (pixel[0], 0.5, 0.002);
      g_assert_cmpfloat_with_epsilon (pixel[1], weight ? 0.8 : 0.5, 0.002);
      g_assert_cmpfloat_with_epsilon (pixel[2], weight ? 0.9 : 1, 0.002);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
outline (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const int width = 64, height = 48;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
          GPOINTER_TO_INT (data)
              ? GTHREE_CAMERA (gthree_perspective_camera_new (45, (float) width / height, 0.1, 20))
              : GTHREE_CAMERA (gthree_orthographic_camera_new (-2, 2, 1.5, -1.5, 0.1, 20));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 5);
  g_autoptr(GthreeGroup) group = gthree_group_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (1.5, 1.5, 1, 1);
  g_autoptr(GthreeGeometry) cover_geometry = gthree_geometry_new_plane (4, 4, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) selected = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeMesh) occluder = gthree_mesh_new (cover_geometry, GTHREE_MATERIAL (material));
  gthree_object_enable_layer (GTHREE_OBJECT (selected), 5);
  gthree_object_add_child (GTHREE_OBJECT (group), GTHREE_OBJECT (selected));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (group));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (occluder));
  gthree_object_set_position_xyz (GTHREE_OBJECT (occluder), 0, 0, 1);
  gthree_scene_set_override_material (scene, GTHREE_MATERIAL (material));
  g_autoptr(GthreeRenderTarget) source = gthree_render_target_new (width, height);
  g_autoptr(GthreeRenderTarget) dest = gthree_render_target_new (width, height);
  gthree_render_target_set_texture_format (source, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_texture_format (dest, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  graphene_vec3_t color;
  gthree_renderer_set_clear_color (fixture->renderer,
                                   graphene_vec3_init (&color, 0.125, 0.25, 0.5));
  gthree_renderer_set_clear_alpha (fixture->renderer, 0.375);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, source, 0, 0, NULL));
  gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
  g_autoptr(GthreePass) effect = gthree_outline_pass_new (scene, camera);
  GthreeOutlinePass *pass = GTHREE_OUTLINE_PASS (effect);
  gthree_outline_pass_set_visible_edge_color (pass, graphene_vec3_init (&color, 1, 0, 0));
  gthree_outline_pass_set_hidden_edge_color (pass, graphene_vec3_init (&color, 0, 1, 0));
  float pixels[width * height * 4];
  for (int mode = 0; mode < 5; mode++)
    {
      if (mode == 1)
        {
          gthree_outline_pass_add_selected_object (pass, GTHREE_OBJECT (group));
          gthree_outline_pass_add_selected_object (pass, GTHREE_OBJECT (group));
          gthree_object_set_visible (GTHREE_OBJECT (occluder), FALSE);
        }
      if (mode == 2)
        gthree_object_set_visible (GTHREE_OBJECT (occluder), TRUE);
      if (mode == 3)
        gthree_object_set_position_xyz (GTHREE_OBJECT (occluder), 1.75, 0, 1);
      if (mode == 4)
        gthree_outline_pass_remove_selected_object (pass, GTHREE_OBJECT (group));
      gthree_pass_render (effect, fixture->renderer, dest, source, 0.016, FALSE, FALSE);
      glReadPixels (0, 0, width, height, GL_RGBA, GL_FLOAT, pixels);
      int red = 0, green = 0;
      for (int p = 0; p < width * height; p++)
        {
          for (int c = 0; c < 4; c++)
            g_assert_true (isfinite (pixels[4 * p + c]));
          red += pixels[4 * p] > 0.15;
          green += pixels[4 * p + 1] > 0.28;
          g_assert_cmpfloat_with_epsilon (pixels[4 * p + 2], 0.5, 0.001);
          g_assert_cmpfloat_with_epsilon (pixels[4 * p + 3], 0.375, 0.001);
        }
      if (mode == 1 || mode == 3)
        g_assert_cmpint (red, >, 30);
      else
        g_assert_cmpint (red, ==, 0);
      if (mode == 2 || mode == 3)
        g_assert_cmpint (green, >, 30);
      else
        g_assert_cmpint (green, ==, 0);
      g_assert_cmpuint (gthree_object_get_layer_mask (GTHREE_OBJECT (selected)), ==, 33);
      g_assert_cmpuint (gthree_object_get_layer_mask (GTHREE_OBJECT (occluder)), ==, 1);
      g_assert_true (gthree_scene_get_override_material (scene) == GTHREE_MATERIAL (material));
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  gthree_outline_pass_add_selected_object (pass, GTHREE_OBJECT (group));
  gthree_outline_pass_set_edge_thickness (pass, 0);
  gthree_outline_pass_set_edge_glow (pass, 2);
  gthree_outline_pass_set_pulse_period (pass, 1);
  gthree_render_target_set_size (source, 1, 3);
  gthree_render_target_set_size (dest, 1, 3);
  gthree_pass_render (effect, fixture->renderer, dest, source, 0.5, FALSE, FALSE);
  glReadPixels (0, 0, 1, 3, GL_RGBA, GL_FLOAT, pixels);
  for (int i = 0; i < 12; i++)
    g_assert_true (isfinite (pixels[i]));
  gthree_outline_pass_clear_selection (pass);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/postprocessing/render-pass-override", Fixture, NULL, setup, render_pass_override,
              teardown);
  g_test_add ("/postprocessing/hdr-composer", Fixture, NULL, setup, hdr_composer, teardown);
  g_test_add ("/postprocessing/hdr-composer-msaa", Fixture, GINT_TO_POINTER (4), setup,
              hdr_composer, teardown);
  g_test_add ("/postprocessing/output-alpha", Fixture, NULL, setup, output_alpha, teardown);
  g_test_add ("/postprocessing/fxaa", Fixture, NULL, setup, fxaa, teardown);
  g_test_add ("/postprocessing/bokeh-perspective", Fixture, GINT_TO_POINTER (TRUE), setup, bokeh,
              teardown);
  g_test_add ("/postprocessing/bokeh-orthographic", Fixture, NULL, setup, bokeh, teardown);
  g_test_add ("/postprocessing/ssr-perspective", Fixture, GINT_TO_POINTER (TRUE), setup, ssr,
              teardown);
  g_test_add ("/postprocessing/ssr-orthographic", Fixture, NULL, setup, ssr, teardown);
  g_test_add ("/postprocessing/lut", Fixture, NULL, setup, lut, teardown);
  g_test_add ("/postprocessing/unreal-bloom", Fixture, NULL, setup, unreal_bloom, teardown);
  g_test_add ("/postprocessing/gtao-perspective", Fixture, GINT_TO_POINTER (TRUE), setup, gtao,
              teardown);
  g_test_add ("/postprocessing/gtao-orthographic", Fixture, GINT_TO_POINTER (FALSE), setup, gtao,
              teardown);
  g_test_add ("/postprocessing/outline-perspective", Fixture, GINT_TO_POINTER (TRUE), setup,
              outline, teardown);
  g_test_add ("/postprocessing/outline-orthographic", Fixture, GINT_TO_POINTER (FALSE), setup,
              outline, teardown);
  g_test_add ("/postprocessing/gtao-morph-normals", Fixture, NULL, setup, gtao_morph_normals,
              teardown);
  g_test_add ("/postprocessing/material-tone-mapping", Fixture, NULL, setup, material_tone_mapping,
              teardown);
  g_test_add ("/postprocessing/render-target-depth-precision", Fixture, NULL, setup,
              render_target_depth_precision, teardown);
  return g_test_run ();
}
