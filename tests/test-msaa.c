#include "resource-test-utils.h"
#include <math.h>

static GthreeCamera *
new_camera (void)
{
  GthreeCamera *camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  return camera;
}

static GthreeMesh *
add_plane (GthreeScene *scene, float size, float red, float green, float blue)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (size, size, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  graphene_vec3_t color;
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&color, red, green, blue));
  GthreeMesh *mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  return mesh;
}

static void
select_target (GthreeRenderer *renderer, GthreeRenderTarget *target)
{
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 0, &error));
  g_assert_no_error (error);
}

static void
render (GthreeRenderer *renderer, GthreeScene *scene, GthreeCamera *camera)
{
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_render (renderer, scene, camera, &error));
  g_assert_no_error (error);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
read_pixel (GthreeRenderer *renderer, GthreeRenderTarget *target, int level, float *pixel)
{
  cairo_rectangle_int_t area = { 0, 0, 1, 1 };
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_render_target_read_pixels (
      target, renderer, 0, level, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, (guint8 *) pixel,
      sizeof (float) * 4, 0, FALSE, &error));
  g_assert_no_error (error);
}

static void
coverage (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  if (epoxy_is_desktop_gl ())
    {
      glDisable (GL_MULTISAMPLE);
      gthree_renderer_reset_state (fixture->renderer);
      g_assert_true (glIsEnabled (GL_MULTISAMPLE));
    }
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 1.3, 1, 1, 1);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (plane), 0, 0, 23);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (64, 64);
  gthree_render_target_set_depth_buffer (target, GPOINTER_TO_INT (data) != 0);
  gthree_render_target_set_stencil_buffer (target, GPOINTER_TO_INT (data) == 2);
  for (int samples = 0; samples <= 4; samples += 4)
    {
      gthree_render_target_set_samples (target, samples);
      select_target (fixture->renderer, target);
      GLint actual;
      glGetIntegerv (GL_SAMPLES, &actual);
      g_assert_cmpint (actual, ==,
                       gthree_render_target_get_effective_samples (target, fixture->renderer));
      if (samples)
        g_assert_cmpint (actual, >, 1);
      render (fixture->renderer, scene, camera);
      guint8 pixels[64 * 64 * 4];
      g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                       GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                       sizeof pixels, 0, FALSE, NULL));
      int partial = 0;
      for (int i = 0; i < 64 * 64; i++)
        partial += pixels[i * 4] > 0 && pixels[i * 4] < 255;
      if (samples)
        g_assert_cmpint (partial, >, 40);
      else
        g_assert_cmpint (partial, ==, 0);
    }
}

static void
hdr_mipmaps (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 2, 4, 2, 1);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 32);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  gthree_render_target_set_samples (target, 4);
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  select_target (fixture->renderer, target);
  g_assert_cmpint (gthree_render_target_get_effective_samples (target, fixture->renderer), >, 1);
  render (fixture->renderer, scene, camera);
  float pixel[4];
  read_pixel (fixture->renderer, target, 3, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 4, 0.001);
  g_assert_cmpfloat_with_epsilon (pixel[1], 2, 0.001);
  g_assert_cmpfloat_with_epsilon (pixel[2], 1, 0.001);
  graphene_vec3_t color;
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 8, 4, 2));
  gthree_renderer_clear_color (fixture->renderer);
  gthree_render_target_update_mipmap (target, fixture->renderer);
  read_pixel (fixture->renderer, target, 3, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 8, 0.001);
  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  render (fixture->renderer, scene, camera);
  read_pixel (fixture->renderer, target, 0, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 4, 0.001);
  read_pixel (fixture->renderer, target, 3, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 8, 0.001);
  gthree_render_target_update_mipmap (target, fixture->renderer);
  read_pixel (fixture->renderer, target, 3, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 4, 0.001);
}

static void
clear_and_state (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_samples (target, 4);
  select_target (fixture->renderer, target);
  graphene_vec3_t color;
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 1, 0, 0));
  gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
  GLint draw;
  glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &draw);
  GLuint separate_read;
  glGenFramebuffers (1, &separate_read);
  glBindFramebuffer (GL_READ_FRAMEBUFFER, separate_read);
  gthree_renderer_set_scissor (fixture->renderer, 4, 4, 2, 2);
  gthree_renderer_set_scissor_test (fixture->renderer, TRUE);
  guint8 pixels[8 * 8 * 4];
  g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                   sizeof pixels, 0, FALSE, NULL));
  for (int i = 0; i < 8 * 8; i++)
    g_assert_cmpint (pixels[4 * i], ==, 255);
  GLint value;
  glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &value);
  g_assert_cmpint (value, ==, draw);
  glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &value);
  g_assert_cmpuint (value, ==, separate_read);
  g_assert_true (glIsEnabled (GL_SCISSOR_TEST));
  glDeleteFramebuffers (1, &separate_read);
  gthree_renderer_set_scissor_test (fixture->renderer, FALSE);
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 0, 1, 0));
  gthree_renderer_clear_color (fixture->renderer);
  select_target (fixture->renderer, NULL);
  g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                   sizeof pixels, 0, FALSE, NULL));
  g_assert_cmpint (pixels[0], ==, 0);
  g_assert_cmpint (pixels[1], ==, 255);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
depth_resolve (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_autoptr(GthreeTexture) depth = gthree_texture_new_empty (0, 0, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_set_depth_compare (depth, FALSE);
  gthree_render_target_set_depth_texture (target, depth);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  gthree_render_target_set_samples (target, 4);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 2, 1, 0, 0);
  GthreeUniformsDefinition definition = { "source", GTHREE_UNIFORM_TYPE_TEXTURE, NULL };
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  gthree_uniforms_set_texture (uniforms, "source", depth);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms, NULL,
      "uniform sampler2D source; void main() { gl_FragColor = vec4(vec3(texture2D(source, vec2(0.5)).r), 1.0); }");
  g_autoptr(GthreePass) sample = gthree_shader_pass_new (shader, "unused");
  g_autoptr(GthreeRenderTarget) output = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (output, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  for (int frame = 0; frame < 3; frame++)
    {
      gthree_render_target_set_resolve_depth_buffer (target, frame != 1);
      gthree_object_set_position_xyz (GTHREE_OBJECT (plane), 0, 0, frame ? 1 : 0);
      select_target (fixture->renderer, target);
      render (fixture->renderer, scene, camera);
      gthree_pass_render (sample, fixture->renderer, output, target, 0, FALSE, FALSE);
      float pixel[4];
      read_pixel (fixture->renderer, output, 0, pixel);
      g_assert_cmpfloat_with_epsilon (pixel[0], ((frame == 2 ? 2 : 3) - 0.1) / 9.9, 0.001);
    }
}

static void
stencil_resolve (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_samples (target, 4);
  select_target (fixture->renderer, target);
  GLuint resolved = gthree_render_target_get_gl_framebuffer (target, fixture->renderer);
  glBindFramebuffer (GL_FRAMEBUFFER, resolved);
  glClearStencil (1);
  glClear (GL_STENCIL_BUFFER_BIT);
  gthree_renderer_reset_state (fixture->renderer);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 2, 1, 0, 0);
  for (int frame = 0; frame < 3; frame++)
    {
      gthree_render_target_set_resolve_stencil_buffer (target, frame != 0);
      gthree_render_target_set_resolve_depth_buffer (target, frame != 1);
      glClearStencil (2);
      gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
      g_assert_true (gthree_render_target_resolve (target, fixture->renderer, NULL));
      select_target (fixture->renderer, NULL);
      glBindFramebuffer (GL_FRAMEBUFFER, resolved);
      glClearColor (0, 0, 0, 1);
      glClear (GL_COLOR_BUFFER_BIT);
      glEnable (GL_STENCIL_TEST);
      glStencilFunc (GL_EQUAL, frame == 2 ? 2 : 1, 0xff);
      glStencilOp (GL_KEEP, GL_KEEP, GL_KEEP);
      /* Reuse the resolved stencil attachment on a single-sample draw target. */
      g_autoptr(GthreeRenderTarget) output = gthree_render_target_new (8, 8);
      select_target (fixture->renderer, output);
      GLint stencil;
      glBindFramebuffer (GL_READ_FRAMEBUFFER, resolved);
      glGetFramebufferAttachmentParameteriv (GL_READ_FRAMEBUFFER, GL_STENCIL_ATTACHMENT,
                                             GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &stencil);
      glFramebufferRenderbuffer (GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                                 stencil);
      gthree_renderer_set_autoclear_stencil (fixture->renderer, FALSE);
      render (fixture->renderer, scene, camera);
      guint8 pixel[4];
      glReadPixels (0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 255);
      glDisable (GL_STENCIL_TEST);
      select_target (fixture->renderer, target);
    }
  glClearStencil (0);
}

static void
composer_coverage (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 1.3, 1, 1, 1);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (plane), 0, 0, 23);
  g_autoptr(GthreeEffectComposer) composer = gthree_effect_composer_new ();
  g_autoptr(GthreePass) pass = gthree_render_pass_new (scene, camera, NULL);
  gthree_effect_composer_add_pass (composer, pass);
  gthree_renderer_set_size (fixture->renderer, 64, 64);
  for (int frame = 0; frame < 3; frame++)
    {
      gthree_effect_composer_set_samples (composer, frame == 1 ? 4 : 0);
      gthree_effect_composer_render (composer, fixture->renderer, 0);
      guint8 pixels[64 * 64 * 4];
      glReadPixels (0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
      int partial = 0;
      for (int i = 0; i < 64 * 64; i++)
        partial += pixels[i * 4] > 0 && pixels[i * 4] < 255;
      if (frame == 1)
        g_assert_cmpint (partial, >, 40);
      else
        g_assert_cmpint (partial, ==, 0);
    }
}

static void
retained_depth (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 2, 1, 0, 0);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_samples (target, 4);
  gthree_render_target_set_resolve_depth_buffer (target, FALSE);
  select_target (fixture->renderer, target);
  gthree_object_set_position_xyz (GTHREE_OBJECT (plane), 0, 0, 1);
  render (fixture->renderer, scene, camera);
  gthree_renderer_set_autoclear (fixture->renderer, FALSE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (plane), 0, 0, 0);
  gthree_mesh_basic_material_set_color (
      GTHREE_MESH_BASIC_MATERIAL (gthree_mesh_get_material (plane, 0)), graphene_vec3_y_axis ());
  render (fixture->renderer, scene, camera);
  float pixel[4];
  read_pixel (fixture->renderer, target, 0, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 1, 0.001);
  g_assert_cmpfloat_with_epsilon (pixel[1], 0, 0.001);
  gthree_renderer_clear_depth (fixture->renderer);
  render (fixture->renderer, scene, camera);
  read_pixel (fixture->renderer, target, 0, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 0, 0.001);
  g_assert_cmpfloat_with_epsilon (pixel[1], 1, 0.001);
}

static void
configuration (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (16, 16);
  g_assert_cmpint (gthree_render_target_get_samples (target), ==, 0);
  g_assert_true (gthree_render_target_get_resolve_depth_buffer (target));
  g_assert_true (gthree_render_target_get_resolve_stencil_buffer (target));
  gthree_render_target_set_samples (target, G_MAXINT);
  gthree_render_target_set_resolve_depth_buffer (target, FALSE);
  gthree_render_target_set_resolve_stencil_buffer (target, FALSE);
  g_autoptr(GthreeRenderTarget) clone = gthree_render_target_clone (target);
  g_assert_cmpint (gthree_render_target_get_samples (clone), ==, G_MAXINT);
  g_assert_false (gthree_render_target_get_resolve_depth_buffer (clone));
  g_assert_false (gthree_render_target_get_resolve_stencil_buffer (clone));
  select_target (fixture->renderer, target);
  GLint maximum;
  glGetIntegerv (GL_MAX_SAMPLES, &maximum);
  g_assert_cmpint (gthree_render_target_get_effective_samples (target, fixture->renderer), <=,
                   maximum);
  GLint framebuffer, color, depth;
  glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                         GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &color);
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                         GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &depth);
  select_target (fixture->renderer, NULL);
  gthree_renderer_push_current (fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (target), fixture->renderer);
  gthree_renderer_pop_current (fixture->renderer);
  g_assert_false (glIsFramebuffer (framebuffer));
  g_assert_false (glIsRenderbuffer (color));
  g_assert_false (glIsRenderbuffer (depth));
  for (int frame = 0; frame < 4; frame++)
    {
      gthree_render_target_set_size (target, 8 + frame, 8 + frame);
      gthree_render_target_set_samples (target, frame & 1 ? 0 : 4);
      select_target (fixture->renderer, target);
      g_assert_cmpint (gthree_render_target_get_effective_samples (target, fixture->renderer) > 0,
                       ==, !(frame & 1));
    }
  g_autoptr(GError) error = NULL;
  gthree_render_target_set_samples (target, 4);
  g_assert_false (gthree_renderer_set_render_target (fixture->renderer, target, 0, 1, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER);
  g_clear_error (&error);
  g_autoptr(GthreeRenderTarget) cube = gthree_render_target_new_cube (8);
  gthree_render_target_set_samples (cube, 4);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, cube, 0, 0, &error));
  g_assert_no_error (error);
  g_assert_cmpint (gthree_render_target_get_effective_samples (cube, fixture->renderer), >, 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static GthreeRenderTarget *
new_mip_target (gboolean cube, int width, int height, int levels)
{
  GthreeRenderTarget *target =
      cube ? gthree_render_target_new_cube (width) : gthree_render_target_new (width, height);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_samples (target, 4);
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  gthree_texture_set_mip_levels (texture, levels);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  return target;
}

static void
select_image (GthreeRenderer *renderer, GthreeRenderTarget *target, int face, int level)
{
  gthree_render_target_set_viewport (target, 0, 0,
                                     MAX (1, gthree_render_target_get_width (target) >> level),
                                     MAX (1, gthree_render_target_get_height (target) >> level));
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_set_render_target (renderer, target, face, level, &error));
  g_assert_no_error (error);
}

static void
read_image_pixel (GthreeRenderer *renderer,
                  GthreeRenderTarget *target,
                  int face,
                  int level,
                  float *pixel)
{
  cairo_rectangle_int_t area = { 0, 0, 1, 1 };
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_render_target_read_pixels (
      target, renderer, face, level, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
      (guint8 *) pixel, 4 * sizeof (float), 0, FALSE, &error));
  g_assert_no_error (error);
}

static void
image_isolation (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  gboolean cube = GPOINTER_TO_INT (data);
  int faces = cube ? 6 : 1;
  const int width = 32, height = cube ? 32 : 19, levels = 6;
  g_autoptr(GthreeRenderTarget) target = new_mip_target (cube, width, height, levels);
  GLint framebuffers[6][6], colors[6][6], depths[6][6];
  for (int face = 0; face < faces; face++)
    for (int level = 0; level < levels; level++)
      {
        select_image (fixture->renderer, target, face, level);
        g_assert_cmpint (gthree_render_target_get_effective_samples (target, fixture->renderer), >,
                         1);
        glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &framebuffers[face][level]);
        glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                               GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,
                                               &colors[face][level]);
        glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                               GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,
                                               &depths[face][level]);
        glBindRenderbuffer (GL_RENDERBUFFER, colors[face][level]);
        GLint actual_width, actual_height;
        glGetRenderbufferParameteriv (GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &actual_width);
        glGetRenderbufferParameteriv (GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &actual_height);
        g_assert_cmpint (actual_width, ==, MAX (1, width >> level));
        g_assert_cmpint (actual_height, ==, MAX (1, height >> level));
        glBindRenderbuffer (GL_RENDERBUFFER, 0);
        graphene_vec3_t color;
        gthree_renderer_set_clear_color (
            fixture->renderer,
            graphene_vec3_init (&color, face + 1, level + 1, face + level + 0.25));
        gthree_renderer_set_clear_alpha (fixture->renderer, 0.5);
        gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
      }
  /* Readback of another image must first resolve the pending last image. */
  for (int face = 0; face < faces; face++)
    for (int level = 0; level < levels; level++)
      {
        float pixel[4];
        read_image_pixel (fixture->renderer, target, face, level, pixel);
        g_assert_cmpfloat_with_epsilon (pixel[0], face + 1, 0.001);
        g_assert_cmpfloat_with_epsilon (pixel[1], level + 1, 0.001);
        g_assert_cmpfloat_with_epsilon (pixel[2], face + level + 0.25, 0.001);
        g_assert_cmpfloat_with_epsilon (pixel[3], 0.5, 0.001);
      }
  for (int face = faces - 1; face >= 0; face--)
    for (int level = levels - 1; level >= 0; level--)
      {
        select_image (fixture->renderer, target, face, level);
        GLint framebuffer;
        glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
        g_assert_cmpint (framebuffer, ==, framebuffers[face][level]);
      }
  select_target (fixture->renderer, NULL);
  gthree_renderer_push_current (fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (target), fixture->renderer);
  gthree_renderer_pop_current (fixture->renderer);
  for (int face = 0; face < faces; face++)
    for (int level = 0; level < levels; level++)
      {
        g_assert_false (glIsFramebuffer (framebuffers[face][level]));
        g_assert_false (glIsRenderbuffer (colors[face][level]));
        g_assert_false (glIsRenderbuffer (depths[face][level]));
      }
  gthree_render_target_set_size (target, 8, 8);
  select_image (fixture->renderer, target, faces - 1, 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
image_retained_depth (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  gboolean cube = GPOINTER_TO_INT (data);
  int faces = cube ? 6 : 1;
  g_autoptr(GthreeRenderTarget) target = new_mip_target (cube, 16, 16, 3);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 2, 1, 0, 0);
  gthree_render_target_set_resolve_depth_buffer (target, FALSE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (plane), 0, 0, 1);
  for (int face = 0; face < faces; face++)
    for (int level = 0; level < 3; level++)
      {
        select_image (fixture->renderer, target, face, level);
        render (fixture->renderer, scene, camera);
      }
  gthree_renderer_set_autoclear (fixture->renderer, FALSE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (plane), 0, 0, 0);
  gthree_mesh_basic_material_set_color (
      GTHREE_MESH_BASIC_MATERIAL (gthree_mesh_get_material (plane, 0)), graphene_vec3_y_axis ());
  for (int face = faces - 1; face >= 0; face--)
    for (int level = 2; level >= 0; level--)
      {
        select_image (fixture->renderer, target, face, level);
        render (fixture->renderer, scene, camera);
        float pixel[4];
        read_image_pixel (fixture->renderer, target, face, level, pixel);
        g_assert_cmpfloat_with_epsilon (pixel[0], 1, 0.001);
        g_assert_cmpfloat_with_epsilon (pixel[1], 0, 0.001);
      }
}

static void
mip_coverage (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  gboolean cube = GPOINTER_TO_INT (data);
  int faces = cube ? 6 : 1;
  g_autoptr(GthreeRenderTarget) target = new_mip_target (cube, 256, 256, 3);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_set_mip_levels (gthree_render_target_get_texture (target), 3);
  gthree_texture_set_min_filter (gthree_render_target_get_texture (target),
                                 GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  g_autoptr(GthreeMesh) plane = add_plane (scene, 1.3, 1, 1, 1);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (plane), 0, 0, 23);
  for (int face = 0; face < faces; face++)
    {
      select_image (fixture->renderer, target, face, 2);
      render (fixture->renderer, scene, camera);
      guint8 pixels[64 * 64 * 4];
      g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, face, 2, NULL,
                                                       GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                       sizeof pixels, 0, FALSE, NULL));
      int partial = 0;
      for (int i = 0; i < 64 * 64; i++)
        partial += pixels[i * 4] > 0 && pixels[i * 4] < 255;
      g_assert_cmpint (partial, >, 40);
    }
}

static void
cube_capture (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeRenderTarget) target = new_mip_target (TRUE, 32, 32, 6);
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_mipmaps_auto_update (texture, TRUE);
  g_autoptr(GthreeCubeCamera) camera = gthree_cube_camera_new (0.1, 100, target);
  g_assert_cmpint (gthree_cube_camera_get_active_mipmap_level (camera), ==, 0);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  graphene_vec3_t color;
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 4, 2, 1));
  g_autoptr(GthreeRenderTarget) saved = new_mip_target (TRUE, 32, 32, 3);
  select_image (fixture->renderer, saved, 4, 2);
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_z_axis ());
  gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
  GLint framebuffer;
  glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);
  g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
  g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, 2);
  GLint current;
  glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &current);
  g_assert_cmpint (current, ==, framebuffer);
  float pixel[4];
  read_image_pixel (fixture->renderer, saved, 4, 2, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[2], 1, 0.001);
  for (int face = 0; face < 6; face++)
    for (int level = 0; level < 6; level++)
      {
        read_image_pixel (fixture->renderer, target, face, level, pixel);
        g_assert_cmpfloat_with_epsilon (pixel[0], 4, 0.001);
        g_assert_cmpfloat_with_epsilon (pixel[1], 2, 0.001);
        g_assert_cmpfloat_with_epsilon (pixel[2], 1, 0.001);
      }
  gthree_cube_camera_set_active_mipmap_level (camera, 1);
  g_assert_cmpint (gthree_cube_camera_get_active_mipmap_level (camera), ==, 1);
  gthree_render_target_set_viewport (target, 0, 0, 16, 16);
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 8, 4, 2));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  for (int face = 0; face < 6; face++)
    for (int level = 0; level < 6; level++)
      {
        read_image_pixel (fixture->renderer, target, face, level, pixel);
        g_assert_cmpfloat_with_epsilon (pixel[0], level == 1 ? 8 : 4, 0.001);
      }
  g_assert_true (gthree_texture_get_mipmaps_auto_update (texture));
  gthree_cube_camera_set_active_mipmap_level (camera, 0);
  gthree_render_target_set_viewport (target, 0, 0, 32, 32);
  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 1, 3, 5));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  for (int face = 0; face < 6; face++)
    {
      read_image_pixel (fixture->renderer, target, face, 0, pixel);
      g_assert_cmpfloat_with_epsilon (pixel[0], 1, 0.001);
      read_image_pixel (fixture->renderer, target, face, 1, pixel);
      g_assert_cmpfloat_with_epsilon (pixel[0], 8, 0.001);
    }
  g_assert_false (gthree_texture_get_mipmaps_auto_update (texture));
  gthree_render_target_update_mipmap (target, fixture->renderer);
  for (int face = 0; face < 6; face++)
    {
      read_image_pixel (fixture->renderer, target, face, 5, pixel);
      g_assert_cmpfloat_with_epsilon (pixel[0], 1, 0.001);
      g_assert_cmpfloat_with_epsilon (pixel[1], 3, 0.001);
      g_assert_cmpfloat_with_epsilon (pixel[2], 5, 0.001);
    }
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeTexture) filtered =
      gthree_renderer_generate_pmrem (fixture->renderer, texture, &error);
  g_assert_no_error (error);
  g_assert_nonnull (filtered);
  g_assert_true (gthree_texture_get_is_pmrem (filtered));
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);
  g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
  g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, 2);
  GthreeUniformsDefinition definition = { "source", GTHREE_UNIFORM_TYPE_TEXTURE, NULL };
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  gthree_uniforms_set_texture (uniforms, "source", filtered);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms, NULL,
      "uniform samplerCube source; void main() { gl_FragColor = textureLod(source, vec3(1.0, 0.0, 0.0), 2.0); }");
  g_autoptr(GthreePass) sample = gthree_shader_pass_new (shader, "unused");
  g_autoptr(GthreeRenderTarget) output = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (output, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_pass_render (sample, fixture->renderer, output, target, 0, FALSE, FALSE);
  read_pixel (fixture->renderer, output, 0, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 1, 0.02);
  g_assert_cmpfloat_with_epsilon (pixel[1], 3, 0.02);
  g_assert_cmpfloat_with_epsilon (pixel[2], 5, 0.02);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
multiple_color_attachments (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  GthreeRenderer *renderer = fixture->renderer;
  const GthreeMemoryFormat formats[] = { GTHREE_MEMORY_FORMAT_R8G8B8A8,
                                         GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT };
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new_with_color_attachments (
      8, 8, formats, G_N_ELEMENTS (formats));
  gthree_texture_set_mip_levels (gthree_render_target_get_texture (target), 3);
  GthreeTexture *hdr_texture = gthree_render_target_get_color_texture (target, 1);
  gthree_texture_set_generate_mipmaps (hdr_texture, TRUE);
  gthree_texture_set_min_filter (hdr_texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);

  const char *version =
      epoxy_is_desktop_gl () ? "#version 330 core\n" : "#version 300 es\nprecision highp float;\n";
  g_autofree char *vertex = g_strconcat (
      version, "in vec3 position; void main() { gl_Position = vec4(position, 1.0); }", NULL);
  g_autofree char *fragment =
      g_strconcat (version,
                   "layout(location = 0) out vec4 color;\n"
                   "layout(location = 1) out vec4 hdr;\n"
                   "void main() { color = vec4(1, 0, 0, 1); hdr = vec4(0, 2, 0, 1); }",
                   NULL);
  g_autoptr(GthreeShader) shader = gthree_shader_new (NULL, NULL, vertex, fragment);
  g_autoptr(GthreeRawShaderMaterial) material = gthree_raw_shader_material_new (shader);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));

  int samples = GPOINTER_TO_INT (data);
  gthree_render_target_set_samples (target, samples);
  select_target (renderer, target);
  if (samples > 0)
    g_assert_cmpint (gthree_render_target_get_effective_samples (target, renderer), >, 1);
  render (renderer, scene, camera);

  const cairo_rectangle_int_t area = { 0, 0, 1, 1 };
  float hdr[4];
  for (int level = 0; level <= 2; level += 2)
    {
      g_assert_true (gthree_render_target_read_color_pixels (
          target, renderer, 1, 0, level, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
          (guint8 *) hdr, sizeof hdr, 0, FALSE, NULL));
      g_assert_cmpfloat (hdr[1], ==, 2);
    }

  graphene_vec4_t clear_color;
  gthree_renderer_clear_color_attachment (renderer, 1,
                                          graphene_vec4_init (&clear_color, 0, 0, 3, 1));
  g_assert_true (gthree_render_target_read_color_pixels (
      target, renderer, 1, 0, 0, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, (guint8 *) hdr,
      sizeof hdr, 0, FALSE, NULL));
  g_assert_cmpfloat (hdr[1], ==, 0);
  g_assert_cmpfloat (hdr[2], ==, 3);
  guint8 bytes[4];
  const guint8 red[] = { 255, 0, 0, 255 };
  g_assert_true (gthree_render_target_read_pixels (target, renderer, 0, 0, &area, formats[0], bytes,
                                                   sizeof bytes, 0, FALSE, NULL));
  g_assert_cmpmem (bytes, sizeof bytes, red, sizeof red);

  g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 1, NULL));
  gthree_renderer_clear_color_attachment (renderer, 1,
                                          graphene_vec4_init (&clear_color, 4, 0, 0, 1));
  select_target (renderer, NULL);
  g_assert_true (gthree_render_target_read_color_pixels (
      target, renderer, 1, 0, 1, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, (guint8 *) hdr,
      sizeof hdr, 0, FALSE, NULL));
  g_assert_cmpfloat (hdr[0], ==, 4);
  g_assert_true (gthree_render_target_read_color_pixels (
      target, renderer, 1, 0, 0, &area, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, (guint8 *) hdr,
      sizeof hdr, 0, FALSE, NULL));
  g_assert_cmpfloat (hdr[2], ==, 3);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
multiple_color_configuration (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  GthreeRenderer *renderer = fixture->renderer;
  const GthreeMemoryFormat formats[] = { GTHREE_MEMORY_FORMAT_R8G8B8A8,
                                         GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT };
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new_with_color_attachments (
      8, 8, formats, G_N_ELEMENTS (formats));
  g_autoptr(GthreeRenderTarget) clone = gthree_render_target_clone (target);
  g_assert_cmpuint (gthree_render_target_get_n_color_attachments (clone), ==, 2);
  GthreeTexture *color = gthree_render_target_get_texture (clone);
  g_assert_true (color == gthree_render_target_get_color_texture (clone, 0));
  g_assert_null (gthree_render_target_get_color_texture (clone, 2));
  GthreeTexture *hdr = gthree_render_target_get_color_texture (clone, 1);
  g_assert_true (hdr != gthree_render_target_get_color_texture (target, 1));
  g_assert_cmpint (gthree_texture_get_memory_format (hdr), ==, formats[1]);

  select_target (renderer, clone);
  g_autoptr(GError) error = NULL;
  guint8 bytes[4];
  const cairo_rectangle_int_t area = { 0, 0, 1, 1 };
  g_assert_false (gthree_render_target_read_color_pixels (
      clone, renderer, 2, 0, 0, &area, formats[0], bytes, sizeof bytes, 0, FALSE, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK);
  g_clear_error (&error);

  gthree_render_target_set_color_texture_format (clone, 1, formats[0]);
  gthree_render_target_set_size (clone, 4, 4);
  select_target (renderer, clone);
  GthreeTexture *replacement = gthree_render_target_get_color_texture (clone, 1);
  g_assert_cmpint (gthree_texture_get_memory_format (replacement), ==, formats[0]);
  g_assert_cmpint (gthree_texture_get_width (replacement), ==, 4);
  g_assert_cmpint (gthree_texture_get_width (color), ==, 4);

  GLint max_draw_buffers;
  glGetIntegerv (GL_MAX_DRAW_BUFFERS, &max_draw_buffers);
  guint count = max_draw_buffers + 1;
  g_autofree GthreeMemoryFormat *large_formats = g_new (GthreeMemoryFormat, count);
  for (guint i = 0; i < count; i++)
    large_formats[i] = formats[0];
  g_autoptr(GthreeRenderTarget) too_many =
                gthree_render_target_new_with_color_attachments (8, 8, large_formats, count);
  g_assert_false (gthree_renderer_set_render_target (renderer, too_many, 0, 0, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER);
  g_assert_true (gthree_renderer_get_render_target (renderer) == clone);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/msaa/coverage/color", Fixture, GINT_TO_POINTER (0), setup, coverage, teardown);
  g_test_add ("/msaa/coverage/depth", Fixture, GINT_TO_POINTER (1), setup, coverage, teardown);
  g_test_add ("/msaa/coverage/stencil", Fixture, GINT_TO_POINTER (2), setup, coverage, teardown);
  g_test_add ("/msaa/hdr-mipmaps", Fixture, NULL, setup, hdr_mipmaps, teardown);
  g_test_add ("/msaa/clear-state", Fixture, NULL, setup, clear_and_state, teardown);
  g_test_add ("/msaa/depth", Fixture, NULL, setup, depth_resolve, teardown);
  g_test_add ("/msaa/stencil", Fixture, NULL, setup, stencil_resolve, teardown);
  g_test_add ("/msaa/composer-coverage", Fixture, NULL, setup, composer_coverage, teardown);
  g_test_add ("/msaa/retained-depth", Fixture, NULL, setup, retained_depth, teardown);
  g_test_add ("/msaa/mips/2d-isolation", Fixture, GINT_TO_POINTER (FALSE), setup, image_isolation,
              teardown);
  g_test_add ("/msaa/mips/cube-isolation", Fixture, GINT_TO_POINTER (TRUE), setup, image_isolation,
              teardown);
  g_test_add ("/msaa/mips/2d-depth", Fixture, GINT_TO_POINTER (FALSE), setup, image_retained_depth,
              teardown);
  g_test_add ("/msaa/mips/cube-depth", Fixture, GINT_TO_POINTER (TRUE), setup, image_retained_depth,
              teardown);
  g_test_add ("/msaa/mips/2d-coverage", Fixture, GINT_TO_POINTER (FALSE), setup, mip_coverage,
              teardown);
  g_test_add ("/msaa/mips/cube-coverage", Fixture, GINT_TO_POINTER (TRUE), setup, mip_coverage,
              teardown);
  g_test_add ("/msaa/cube-capture", Fixture, NULL, setup, cube_capture, teardown);
  g_test_add ("/msaa/configuration", Fixture, NULL, setup, configuration, teardown);
  g_test_add ("/mrt/draw", Fixture, GINT_TO_POINTER (0), setup, multiple_color_attachments,
              teardown);
  g_test_add ("/mrt/resolve", Fixture, GINT_TO_POINTER (4), setup, multiple_color_attachments,
              teardown);
  g_test_add ("/mrt/configuration", Fixture, NULL, setup, multiple_color_configuration, teardown);
  return g_test_run ();
}
