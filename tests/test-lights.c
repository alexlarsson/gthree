#include "test-common.h"

static void
test_point_light (GthreeScene **scene, GthreeCamera **camera)
{
  *scene = gthree_scene_new ();
  *camera = GTHREE_CAMERA (gthree_perspective_camera_new (45, 4.0 / 3.0, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 0, 3);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (*camera));

  graphene_vec3_t white, red, blue;
  graphene_vec3_init (&white, 1, 1, 1);

  GthreeAmbientLight *ambient =
      gthree_ambient_light_new (graphene_vec3_init (&white, 0.1 * G_PI, 0.1 * G_PI, 0.1 * G_PI));
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (ambient));

  GthreePointLight *light1 = gthree_point_light_new (graphene_vec3_init (&red, 1, 0, 0), G_PI, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light1), 2, 1, 2);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (light1));

  GthreePointLight *light2 = gthree_point_light_new (graphene_vec3_init (&blue, 0, 0, 1), G_PI, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light2), -2, 1, 2);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (light2));

  g_autoptr(GthreeMeshPhongMaterial) mat = gthree_mesh_phong_material_new ();
  graphene_vec3_init (&white, 0.8, 0.8, 0.8);
  gthree_mesh_phong_material_set_color (mat, &white);

  g_autoptr(GthreeGeometry) geom = test_geometry_sphere ();
  GthreeMesh *mesh = gthree_mesh_new (geom, GTHREE_MATERIAL (mat));
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (mesh));
}

static void
test_hemisphere_light (GthreeScene **scene, GthreeCamera **camera)
{
  *scene = gthree_scene_new ();
  *camera = GTHREE_CAMERA (gthree_perspective_camera_new (45, 4.0 / 3.0, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 0, 2.8);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (*camera));

  graphene_vec3_t sky, ground;
  GthreeHemisphereLight *hemi = gthree_hemisphere_light_new (
      graphene_vec3_init (&sky, 0.6, 0.8, 1.0), graphene_vec3_init (&ground, 0.3, 0.2, 0.1), G_PI);
  gthree_object_set_position_xyz (GTHREE_OBJECT (hemi), 0, 1, 0);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (hemi));

  g_autoptr(GthreeMeshLambertMaterial) mat = gthree_mesh_lambert_material_new ();
  graphene_vec3_t white;
  gthree_mesh_lambert_material_set_color (mat, graphene_vec3_init (&white, 0.9, 0.9, 0.9));

  g_autoptr(GthreeGeometry) geom = test_geometry_sphere ();
  GthreeMesh *mesh = gthree_mesh_new (geom, GTHREE_MATERIAL (mat));
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (mesh));
}

static GthreeMesh *
setup_shadow_scene (GthreeScene **scene, GthreeCamera **camera)
{
  *scene = gthree_scene_new ();
  *camera = GTHREE_CAMERA (gthree_perspective_camera_new (45, 4.0 / 3.0, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 2, 5);

  gthree_object_look_at_xyz (GTHREE_OBJECT (*camera), 0, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (*camera));

  graphene_vec3_t white;
  graphene_vec3_init (&white, 1, 1, 1);

  GthreeAmbientLight *ambient = gthree_ambient_light_new (&white);
  gthree_light_set_intensity (GTHREE_LIGHT (ambient), 0.3 * G_PI);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (ambient));

  GthreeDirectionalLight *dir = gthree_directional_light_new (&white, G_PI);
  gthree_object_set_position_xyz (GTHREE_OBJECT (dir), 2, 4, 3);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (dir), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (dir));

  {
    GthreeLightShadow *shadow = gthree_light_get_shadow (GTHREE_LIGHT (dir));
    GthreeCamera *shadow_cam = gthree_light_shadow_get_camera (shadow);
    gthree_orthographic_camera_set_left (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_cam), -10);
    gthree_orthographic_camera_set_right (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_cam), 10);
    gthree_orthographic_camera_set_top (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_cam), 10);
    gthree_orthographic_camera_set_bottom (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_cam), -10);
    gthree_camera_set_near (shadow_cam, 0.1);
    gthree_camera_set_far (shadow_cam, 50);
  }

  g_autoptr(GthreeMeshPhongMaterial) floor_mat = gthree_mesh_phong_material_new ();
  graphene_vec3_t grey;
  gthree_mesh_phong_material_set_color (floor_mat, graphene_vec3_init (&grey, 0.6, 0.6, 0.6));

  g_autoptr(GthreeGeometry) floor_geom = gthree_geometry_new_plane (10, 10, 1, 1);
  GthreeMesh *floor_mesh = gthree_mesh_new (floor_geom, GTHREE_MATERIAL (floor_mat));
  graphene_euler_t euler;
  gthree_object_set_rotation (GTHREE_OBJECT (floor_mesh), graphene_euler_init (&euler, -90, 0, 0));
  gthree_object_set_receive_shadow (GTHREE_OBJECT (floor_mesh), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (floor_mesh));
  return floor_mesh;
}

static void
test_shadow (GthreeScene **scene, GthreeCamera **camera)
{
  setup_shadow_scene (scene, camera);

  g_autoptr(GthreeMeshPhongMaterial) sphere_mat = gthree_mesh_phong_material_new ();
  graphene_vec3_t red;
  gthree_mesh_phong_material_set_color (sphere_mat, graphene_vec3_init (&red, 0.8, 0.2, 0.2));

  g_autoptr(GthreeGeometry) sphere_geom = test_geometry_sphere ();
  GthreeMesh *sphere = gthree_mesh_new (sphere_geom, GTHREE_MATERIAL (sphere_mat));
  gthree_object_set_position_xyz (GTHREE_OBJECT (sphere), 0, 1.2, 0);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (sphere), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (sphere));
}

static void
test_matcap_shadow (GthreeScene **scene, GthreeCamera **camera)
{
  GthreeMesh *floor = setup_shadow_scene (scene, camera);
  g_autoptr(GthreeShadowMaterial) receiver = gthree_shadow_material_new ();
  gthree_material_set_opacity (GTHREE_MATERIAL (receiver), 0.65);
  gthree_mesh_set_material (floor, 0, GTHREE_MATERIAL (receiver));
  graphene_vec3_t background;
  gthree_scene_set_background_color (*scene, graphene_vec3_init (&background, 0.48, 0.56, 0.66));

  static const guint8 colors[] = { 18, 30,  65,  255, 40,  100, 160, 255,
                                   48, 155, 175, 255, 255, 225, 175, 255 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (colors, sizeof colors);
  g_autoptr(GthreeTexture) texture =
                gthree_texture_new_from_bytes (bytes, 2, 2, 8, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  g_autoptr(GthreeMeshMatcapMaterial) matcap = gthree_mesh_matcap_material_new ();
  gthree_mesh_matcap_material_set_matcap (matcap, texture);
  g_autoptr(GthreeGeometry) geometry = test_geometry_torus_knot ();
  g_autoptr(GthreeMesh) knot = gthree_mesh_new (geometry, GTHREE_MATERIAL (matcap));
  gthree_object_set_position_xyz (GTHREE_OBJECT (knot), 0, 0.9, 0);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (knot), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (knot));

  const float vertices[] = { -1.6,  0.01, 1.15, 1.6,   0.01, 1.15, 1.6, 0.01,
                             -1.15, -1.6, 0.01, -1.15, -1.6, 0.01, 1.15 };
  g_autoptr(GthreeGeometry) outline = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_from_float ("position", vertices, 5, 3);
  gthree_geometry_add_attribute (outline, "position", position);
  g_autoptr(GthreeLineDashedMaterial) dashed = gthree_line_dashed_material_new ();
  gthree_line_dashed_material_set_dash_size (dashed, 0.18);
  gthree_line_dashed_material_set_gap_size (dashed, 0.09);
  g_autoptr(GthreeLine) line = gthree_line_new (outline, GTHREE_MATERIAL (dashed));
  gthree_line_compute_line_distances (line);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (line));
}

static void
test_shadow_groups (GthreeScene **scene, GthreeCamera **camera)
{
  setup_shadow_scene (scene, camera);

  const float vertices[] = {
    -1.6f, 0, 0, -0.5f, 0,    0, -1.05f, 1,    0, -0.5f, 0,     0, 0.5f, 0,
    0,     0, 1, 0,     0.5f, 0, 0,      1.6f, 0, 0,     1.05f, 1, 0,
  };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_from_float ("position", vertices, 9, 3);
  gthree_geometry_add_attribute (geometry, "position", position);
  g_autoptr(GthreeMesh) caster = gthree_mesh_new (geometry, NULL);
  for (int i = 0; i < 3; i++)
    {
      g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
      graphene_vec3_t color;
      gthree_mesh_basic_material_set_color (material,
                                            graphene_vec3_init (&color, i == 0, 0.25, i == 2));
      gthree_material_set_is_visible (GTHREE_MATERIAL (material), i != 1);
      gthree_material_set_side (GTHREE_MATERIAL (material), GTHREE_SIDE_DOUBLE);
      gthree_geometry_add_group (geometry, 3 * i, 3, i);
      gthree_mesh_set_material (caster, i, GTHREE_MATERIAL (material));
    }
  gthree_object_set_position_xyz (GTHREE_OBJECT (caster), 0, 0.25, 0);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (caster), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (caster));
}

static void
test_rect_area_lights (GthreeScene **scene, GthreeCamera **camera)
{
  *scene = gthree_scene_new ();
  *camera = GTHREE_CAMERA (gthree_perspective_camera_new (45, 4.0 / 3.0, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 2.2, 6);
  gthree_object_look_at_xyz (GTHREE_OBJECT (*camera), 0, 0.7, 0);

  const float colors[3][3] = { { 1, 0.15, 0.05 }, { 0.1, 1, 0.2 }, { 0.1, 0.3, 1 } };
  graphene_vec3_t color;
  for (int i = 0; i < 3; i++)
    {
      g_autoptr(GthreeRectAreaLight) light = gthree_rect_area_light_new (
          graphene_vec3_init (&color, colors[i][0], colors[i][1], colors[i][2]), 6, 1, 2);
      gthree_object_set_position_xyz (GTHREE_OBJECT (light), (i - 1) * 2.5, 2.5, 2);
      gthree_object_look_at_xyz (GTHREE_OBJECT (light), 0, 0.7, 0);
      gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (light));

      g_autoptr(GthreeMeshPhysicalMaterial) material = gthree_mesh_physical_material_new ();
      gthree_mesh_standard_material_set_metalness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                   i * 0.5);
      gthree_mesh_standard_material_set_roughness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                   0.15 + i * 0.15);
      gthree_mesh_physical_material_set_clearcoat (material, i == 1 ? 1 : 0);
      g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_sphere (0.65, 64, 32);
      g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
      gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), (i - 1) * 1.65, 0.65, 0);
      gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (mesh));
    }

  g_autoptr(GthreeMeshStandardMaterial) floor_material = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_color (floor_material,
                                           graphene_vec3_init (&color, 0.3, 0.3, 0.3));
  gthree_mesh_standard_material_set_roughness (floor_material, 0.65);
  g_autoptr(GthreeGeometry) floor_geometry = gthree_geometry_new_plane (8, 8, 1, 1);
  g_autoptr(GthreeMesh) floor = gthree_mesh_new (floor_geometry, GTHREE_MATERIAL (floor_material));
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (floor));
}

static void
shadow_renderer_setup (GthreeRenderer *renderer)
{
  gthree_renderer_set_shadow_map_enabled (renderer, TRUE);
}

void
register_light_tests (void)
{
  register_test ("point-light", test_point_light);
  register_test ("hemisphere-light", test_hemisphere_light);
  register_test ("rect-area-lights", test_rect_area_lights);
  register_test_full ("matcap-shadow", test_matcap_shadow, shadow_renderer_setup);
  register_test_full ("shadow-groups", test_shadow_groups, shadow_renderer_setup);
  register_test_full ("shadow", test_shadow, shadow_renderer_setup);
}
