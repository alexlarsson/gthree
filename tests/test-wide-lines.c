#include "resource-test-utils.h"
#include <math.h>

static GthreeCamera *
new_camera (gboolean perspective)
{
  GthreeCamera *camera =
      perspective ? GTHREE_CAMERA (gthree_perspective_camera_new (60, 2, 0.1, 100))
                  : GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 5);
  return camera;
}

static void
render_line (Fixture *fixture,
             GthreeScene *scene,
             GthreeCamera *camera,
             GthreeRenderTarget *target,
             guint8 *pixels)
{
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, &error));
  g_assert_no_error (error);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
  g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                   256 * 128 * 4, 0, FALSE, &error));
  g_assert_no_error (error);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static int
column_width (guint8 *pixels, int width, int height, int column)
{
  int count = 0;
  for (int y = 0; y < height; y++)
    count += pixels[(y * width + column) * 4] > 100;
  return count;
}

static void
geometry_data (void)
{
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float points[] = { 10, 20, 30, 13, 24, 30, 13, 24, 42 };
  const float colors[] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  gthree_line_geometry_set_positions (geometry, points, G_N_ELEMENTS (points));
  gthree_line_geometry_set_colors (geometry, colors, G_N_ELEMENTS (colors));
  GthreeGeometry *base = GTHREE_GEOMETRY (geometry);
  g_assert_cmpint (gthree_geometry_get_instance_count (base), ==, 2);
  GthreeAttribute *start = gthree_geometry_get_attribute (base, "instanceStart");
  GthreeAttribute *end = gthree_geometry_get_attribute (base, "instanceEnd");
  g_assert_true (gthree_attribute_get_array (start) == gthree_attribute_get_array (end));
  g_assert_cmpuint (gthree_attribute_get_divisor (start), ==, 1);
  graphene_point3d_t point;
  gthree_attribute_get_point3d (end, 1, &point);
  g_assert_cmpfloat (point.z, ==, 42);
  GthreeAttribute *distance = gthree_geometry_get_attribute (base, "instanceDistanceEnd");
  g_assert_cmpfloat_with_epsilon (*gthree_attribute_peek_float_at (distance, 1), 17, 0.00001);
  graphene_point3d_t min, max;
  graphene_box_get_min (gthree_geometry_get_bounding_box (base), &min);
  graphene_box_get_max (gthree_geometry_get_bounding_box (base), &max);
  g_assert_cmpfloat (min.x, ==, 10);
  g_assert_cmpfloat (max.z, ==, 42);
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  gthree_line_material_set_world_units (material, TRUE);
  gthree_line_material_set_dashed (material, TRUE);
  gthree_line_material_set_line_width (material, 7);
  gthree_material_set_alpha_to_coverage (GTHREE_MATERIAL (material), TRUE);
  g_autoptr(GthreeMaterial) clone = gthree_material_clone (GTHREE_MATERIAL (material));
  g_assert_true (gthree_line_material_get_world_units (GTHREE_LINE_MATERIAL (clone)));
  g_assert_true (gthree_line_material_get_dashed (GTHREE_LINE_MATERIAL (clone)));
  g_assert_true (gthree_material_get_alpha_to_coverage (clone));
  g_assert_cmpfloat (gthree_line_material_get_line_width (GTHREE_LINE_MATERIAL (clone)), ==, 7);
  gthree_line_geometry_set_positions (geometry, NULL, 0);
  g_assert_cmpint (gthree_geometry_get_instance_count (base), ==, 0);
}

static void
width_units (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  gboolean perspective = GPOINTER_TO_INT (data);
  g_autoptr(GthreeCamera) camera = new_camera (perspective);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float points[] = { -0.75, 0, 0, 0.75, 0, 0 };
  gthree_line_geometry_set_positions (geometry, points, G_N_ELEMENTS (points));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  g_autoptr(GthreeLine2) line = gthree_line2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  gthree_line_material_set_line_width (material, 12);
  for (int frame = 0; frame < 2; frame++)
    {
      gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, frame ? 10 : 5);
      render_line (fixture, scene, camera, target, pixels);
      g_assert_cmpint (column_width (pixels, 256, 128, 128), ==, 12);
    }
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 5);
  gthree_line_material_set_world_units (material, TRUE);
  gthree_line_material_set_line_width (material, 0.2);
  render_line (fixture, scene, camera, target, pixels);
  int close_width = column_width (pixels, 256, 128, 128);
  if (perspective)
    {
      g_assert_cmpint (close_width, >=, 4);
      gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 10);
      render_line (fixture, scene, camera, target, pixels);
      g_assert_cmpint (column_width (pixels, 256, 128, 128), <, close_width);
    }
  else
    g_assert_cmpint (close_width, >=, 12);
  gthree_line_material_set_line_width (material, 0);
  render_line (fixture, scene, camera, target, pixels);
  g_assert_cmpint (column_width (pixels, 256, 128, 128), ==, 0);
}

static void
colors_dashes (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeCamera) camera = new_camera (FALSE);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float points[] = { -0.75, 0, 0, 0.75, 0, 0 };
  const float colors[] = { 1, 0, 0, 0, 0, 1 };
  gthree_line_geometry_set_positions (geometry, points, G_N_ELEMENTS (points));
  gthree_line_geometry_set_colors (geometry, colors, G_N_ELEMENTS (colors));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  gthree_material_set_vertex_colors (GTHREE_MATERIAL (material), TRUE);
  gthree_line_material_set_line_width (material, 12);
  g_autoptr(GthreeLine2) line = gthree_line2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  render_line (fixture, scene, camera, target, pixels);
  g_assert_cmpint (pixels[(64 * 256 + 64) * 4], >, pixels[(64 * 256 + 64) * 4 + 2]);
  g_assert_cmpint (pixels[(64 * 256 + 192) * 4 + 2], >, pixels[(64 * 256 + 192) * 4]);
  gthree_material_set_vertex_colors (GTHREE_MATERIAL (material), FALSE);
  gthree_line_material_set_dashed (material, TRUE);
  gthree_line_material_set_dash_size (material, 0.2);
  gthree_line_material_set_gap_size (material, 0.2);
  render_line (fixture, scene, camera, target, pixels);
  int gaps = 0, solid = 0;
  for (int x = 33; x < 223; x++)
    {
      gaps += pixels[(64 * 256 + x) * 4] == 0;
      solid += pixels[(64 * 256 + x) * 4] > 200;
    }
  g_assert_cmpint (gaps, >, 50);
  g_assert_cmpint (solid, >, 50);
}

static void
picking (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeCamera) camera = new_camera (FALSE);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float points[] = { -0.75, 0, 0, 0.75, 0, 0 };
  gthree_line_geometry_set_positions (geometry, points, G_N_ELEMENTS (points));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  gthree_line_material_set_line_width (material, 12);
  g_autoptr(GthreeLine2) line = gthree_line2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  render_line (fixture, scene, camera, target, pixels);
  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  for (int mode = 0; mode < 2; mode++)
    {
      gthree_line_material_set_world_units (material, mode);
      gthree_line_material_set_line_width (material, mode ? 0.2 : 12);
      for (int miss = 0; miss < 2; miss++)
        {
          gthree_raycaster_set_from_camera (raycaster, camera, 0, miss ? 0.3 : 0.04);
          g_autoptr(GPtrArray) hits = gthree_raycaster_intersect_object (
              raycaster, GTHREE_OBJECT (line), FALSE, NULL);
          g_assert_cmpuint (hits->len, ==, miss ? 0 : 1);
        }
    }
}

static void
segments_updates (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera (FALSE);
  g_autoptr(GthreeLineSegmentsGeometry) geometry = gthree_line_segments_geometry_new ();
  const float positions[] = { -0.75, 0.3, 0, 0.75, 0.3, 0, -0.75, -0.3, 0, 0.75, -0.3, 0 };
  gthree_line_segments_geometry_set_positions (geometry, positions, G_N_ELEMENTS (positions));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  gthree_line_material_set_line_width (material, 12);
  g_autoptr(GthreeLineSegments2) line = gthree_line_segments2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  const int counts[] = { 2, 1, 0, 2, 100 };
  for (guint frame = 0; frame < G_N_ELEMENTS (counts); frame++)
    {
      gthree_geometry_set_instance_count (GTHREE_GEOMETRY (geometry), counts[frame]);
      render_line (fixture, scene, camera, target, pixels);
      g_assert_cmpint (column_width (pixels, 256, 128, 128), ==, MIN (2, counts[frame]) * 12);
    }
  gthree_render_target_set_size (target, 128, 128);
  render_line (fixture, scene, camera, target, pixels);
  g_assert_cmpint (column_width (pixels, 128, 128, 64), ==, 24);
  g_assert_cmpfloat (graphene_vec2_get_x (gthree_line_material_get_resolution (material)), ==, 128);
  gthree_line_segments_geometry_set_positions (geometry, NULL, 0);
  render_line (fixture, scene, camera, target, pixels);
  g_assert_cmpint (column_width (pixels, 128, 128, 64), ==, 0);
}

static void
coverage_clipping (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera (FALSE);
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float positions[] = { -0.75, 0, 0, 0.75, 0, 0 };
  gthree_line_geometry_set_positions (geometry, positions, G_N_ELEMENTS (positions));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  gthree_line_material_set_line_width (material, 13);
  g_autoptr(GthreeLine2) line = gthree_line2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  gthree_render_target_set_samples (target, 4);
  gthree_material_set_alpha_to_coverage (GTHREE_MATERIAL (material), TRUE);
  guint8 pixels[256 * 128 * 4];
  render_line (fixture, scene, camera, target, pixels);
  g_assert_true (glIsEnabled (GL_SAMPLE_ALPHA_TO_COVERAGE));
  int partial = 0;
  for (int i = 0; i < 256 * 128; i++)
    partial += pixels[i * 4] > 0 && pixels[i * 4] < 255;
  g_assert_cmpint (partial, >, 20);
  gthree_material_set_alpha_to_coverage (GTHREE_MATERIAL (material), FALSE);
  render_line (fixture, scene, camera, target, pixels);
  g_assert_false (glIsEnabled (GL_SAMPLE_ALPHA_TO_COVERAGE));
  graphene_plane_t plane;
  graphene_plane_init (&plane, graphene_vec3_x_axis (), 0);
  gthree_material_set_clipping_plane (GTHREE_MATERIAL (material), 0, &plane);
  gthree_renderer_set_local_clipping_enabled (fixture->renderer, TRUE);
  render_line (fixture, scene, camera, target, pixels);
  int left = pixels[(64 * 256 + 64) * 4], right = pixels[(64 * 256 + 192) * 4];
  g_assert_cmpint ((left > 100) + (right > 100), ==, 1);
}

static void
camera_crossing (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera (TRUE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 0);
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float positions[] = { -0.2, 0, -2, 0.2, 0, 1 };
  gthree_line_geometry_set_positions (geometry, positions, G_N_ELEMENTS (positions));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  g_autoptr(GthreeLine2) line = gthree_line2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  for (int flags = 0; flags < 8; flags++)
    {
      gthree_line_material_set_world_units (material, flags & 1);
      gthree_line_material_set_dashed (material, flags & 2);
      gthree_material_set_alpha_to_coverage (GTHREE_MATERIAL (material), flags & 4);
      gthree_line_material_set_line_width (material, flags & 1 ? 0.05 : 8);
      render_line (fixture, scene, camera, target, pixels);
      int colored = 0;
      for (int i = 0; i < 256 * 128; i++)
        colored += pixels[i * 4] > 0;
      g_assert_cmpint (colored, >, 0);
      g_assert_cmpint (colored, <, 256 * 40);
    }
}

static void
change_viewport (GthreeObject *object,
                 GthreeRenderer *renderer,
                 GthreeScene *scene,
                 GthreeCamera *camera,
                 gpointer data)
{
  gboolean right = GPOINTER_TO_INT (data);
  gthree_renderer_set_viewport (renderer, right ? 128 : 0, 0, 128, right ? 128 : 64);
}

static void
viewports (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = new_camera (FALSE);
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  const float positions[] = { -0.75, 0, 0, 0.75, 0, 0 };
  gthree_line_geometry_set_positions (geometry, positions, G_N_ELEMENTS (positions));
  g_autoptr(GthreeLineMaterial) material = gthree_line_material_new ();
  gthree_line_material_set_line_width (material, 12);
  for (int right = 0; right < 2; right++)
    {
      g_autoptr(GthreeLine2) line = gthree_line2_new (geometry, material);
      gthree_object_set_before_render_callback (GTHREE_OBJECT (line), change_viewport,
                                                GINT_TO_POINTER (right), NULL);
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
    }
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  render_line (fixture, scene, camera, target, pixels);
  g_assert_cmpint (column_width (pixels, 256, 128, 64), ==, 12);
  g_assert_cmpint (column_width (pixels, 256, 128, 192), ==, 12);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/wide-lines/geometry", geometry_data);
  g_test_add ("/wide-lines/pixels", Fixture, GINT_TO_POINTER (FALSE), setup, width_units, teardown);
  g_test_add ("/wide-lines/world-perspective", Fixture, GINT_TO_POINTER (TRUE), setup, width_units,
              teardown);
  g_test_add ("/wide-lines/colors-dashes", Fixture, NULL, setup, colors_dashes, teardown);
  g_test_add ("/wide-lines/updates", Fixture, NULL, setup, segments_updates, teardown);
  g_test_add ("/wide-lines/coverage-clipping", Fixture, NULL, setup, coverage_clipping, teardown);
  g_test_add ("/wide-lines/camera-crossing", Fixture, NULL, setup, camera_crossing, teardown);
  g_test_add ("/wide-lines/viewports", Fixture, NULL, setup, viewports, teardown);
  g_test_add ("/wide-lines/picking", Fixture, NULL, setup, picking, teardown);
  return g_test_run ();
}
