#include <math.h>

#include <gthree/gthree.h>
#include <json-glib/json-glib.h>

static JsonParser *
load_fixture (void)
{
  JsonParser *parser = json_parser_new ();
  g_autoptr(GError) error = NULL;
  g_assert_true (json_parser_load_from_file (parser, SRCDIR "/gltf/morph-hierarchy.gltf", &error));
  g_assert_no_error (error);
  return parser;
}

static GthreeLoader *
parse_fixture_with_options (JsonParser *parser, const GthreeLoaderOptions *options)
{
  g_autofree char *json = json_to_string (json_parser_get_root (parser), FALSE);
  g_autoptr(GBytes) bytes = g_bytes_new (json, strlen (json));
  g_autoptr(GError) error = NULL;
  GthreeLoader *loader = gthree_loader_parse_gltf (bytes, NULL, options, &error);
  g_assert_no_error (error);
  g_assert_nonnull (loader);
  return loader;
}

static GthreeLoader *
parse_fixture (JsonParser *parser)
{
  return parse_fixture_with_options (parser, NULL);
}

static void
morph_geometry_json (void)
{
  const char *json =
      "{\"metadata\":{\"type\":\"BufferGeometry\"},\"data\":{"
      "\"index\":{\"type\":\"Uint32Array\",\"array\":[0,1,2]},"
      "\"attributes\":{\"position\":{\"itemSize\":3,\"type\":\"Float32Array\","
      "\"array\":[0,0,0,1,0,0,0,1,0]}},"
      "\"morphTargetsRelative\":true,\"morphAttributes\":{\"position\":["
      "{\"itemSize\":3,\"type\":\"Float32Array\",\"array\":[1,0,0,1,0,0,1,0,0],\"name\":\"slide\"},"
      "{\"itemSize\":3,\"type\":\"Float32Array\",\"array\":[0,1,0,0,1,0,0,1,0]}]}}}";
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeGeometry) geometry = gthree_load_geometry_from_json (json, &error);
  g_assert_no_error (error);
  g_assert_nonnull (geometry);
  g_assert_cmpuint (gthree_attribute_peek_uint32 (gthree_geometry_get_index (geometry))[2], ==, 2);
  g_assert_true (gthree_geometry_get_morph_targets_relative (geometry));
  GPtrArray *targets = gthree_geometry_get_morph_attributes (geometry, "position");
  g_assert_nonnull (targets);
  g_assert_cmpuint (targets->len, ==, 2);
  GthreeAttribute *first = g_ptr_array_index (targets, 0);
  GthreeAttribute *second = g_ptr_array_index (targets, 1);
  g_assert_cmpstr (gthree_attribute_get_name (first), ==, "slide");
  g_assert_cmpstr (gthree_attribute_get_name (second), ==, "1");
  g_assert_cmpfloat (gthree_attribute_peek_float (first)[0], ==, 1);
}

static void
morph_hierarchy (gconstpointer data)
{
  gboolean multiple_primitives = GPOINTER_TO_INT (data);
  g_autoptr(JsonParser) parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  if (multiple_primitives)
    {
      JsonObject *mesh =
          json_array_get_object_element (json_object_get_array_member (root, "meshes"), 0);
      JsonArray *primitives = json_object_get_array_member (mesh, "primitives");
      json_array_add_element (primitives, json_node_copy (json_array_get_element (primitives, 0)));
    }
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  g_assert_cmpint (gthree_loader_get_n_animations (loader), ==, 1);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (clip), ==, multiple_primitives ? 2 : 1);

  g_autoptr(GthreeAnimationMixer) mixer =
                gthree_animation_mixer_new (GTHREE_OBJECT (gthree_loader_get_scene (loader, 0)));
  gthree_animation_action_play (gthree_animation_mixer_clip_action (mixer, clip, NULL));
  gthree_animation_mixer_update (mixer, 0.5);
  g_autoptr(GList) meshes = gthree_object_find_by_type (
      GTHREE_OBJECT (gthree_loader_get_scene (loader, 0)), GTHREE_TYPE_MESH);
  for (GList *l = meshes; l; l = l->next)
    {
      GArray *weights = gthree_mesh_get_morph_targets (l->data);
      gboolean child = g_strcmp0 (gthree_object_get_name (l->data), "child-mesh") == 0;
      g_assert_cmpfloat (g_array_index (weights, float, 0), ==, child ? 0 : 0.5);
    }
}

static void
shared_scene_roots (void)
{
  g_autoptr(JsonParser) parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonArray *scenes = json_object_get_array_member (root, "scenes");
  json_array_add_element (scenes, json_node_copy (json_array_get_element (scenes, 0)));
  JsonObject *mesh =
      json_array_get_object_element (json_object_get_array_member (root, "meshes"), 0);
  json_object_remove_member (mesh, "name");
  JsonArray *primitives = json_object_get_array_member (mesh, "primitives");
  json_array_add_element (primitives, json_node_copy (json_array_get_element (primitives, 0)));

  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  GthreeObject *first = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  GthreeObject *second = GTHREE_OBJECT (gthree_loader_get_scene (loader, 1));
  g_assert_true (gthree_object_get_first_child (first) != gthree_object_get_first_child (second));
  g_autoptr(GList) first_meshes = gthree_object_find_by_type (first, GTHREE_TYPE_MESH);
  g_autoptr(GList) second_meshes = gthree_object_find_by_type (second, GTHREE_TYPE_MESH);
  g_assert_cmpuint (g_list_length (first_meshes), ==, 3);
  g_assert_cmpuint (g_list_length (second_meshes), ==, 3);

  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (second);
  gthree_animation_action_play (gthree_animation_mixer_clip_action (mixer, clip, NULL));
  gthree_animation_mixer_update (mixer, 0.5);
  for (GList *a = first_meshes, *b = second_meshes; a; a = a->next, b = b->next)
    {
      g_assert_true (a->data != b->data);
      g_assert_true (gthree_mesh_get_geometry (a->data) == gthree_mesh_get_geometry (b->data));
      GArray *first_weights = gthree_mesh_get_morph_targets (a->data);
      GArray *second_weights = gthree_mesh_get_morph_targets (b->data);
      gboolean animated = gthree_object_get_name (b->data) == NULL;
      g_assert_cmpfloat (g_array_index (first_weights, float, 0), ==, 0);
      g_assert_cmpfloat (g_array_index (second_weights, float, 0), ==, animated ? 0.5 : 0);
    }
}

static void
default_materials (void)
{
  g_autoptr(JsonParser) parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonArray *materials = json_array_new ();
  json_array_add_object_element (materials, json_object_new ());
  json_object_set_array_member (root, "materials", materials);
  JsonObject *mesh_json =
      json_array_get_object_element (json_object_get_array_member (root, "meshes"), 0);
  JsonArray *primitives = json_object_get_array_member (mesh_json, "primitives");
  json_object_set_int_member (json_array_get_object_element (primitives, 0), "material", 0);

  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  g_autoptr(GList) meshes = gthree_object_find_by_type (scene, GTHREE_TYPE_MESH);
  g_assert_cmpuint (g_list_length (meshes), ==, 2);
  for (GList *l = meshes; l; l = l->next)
    {
      GthreeMesh *mesh = l->data;
      GthreeMaterial *material = gthree_mesh_get_material (mesh, 0);
      g_assert_true (GTHREE_IS_MESH_STANDARD_MATERIAL (material));
      GthreeMeshStandardMaterial *standard = GTHREE_MESH_STANDARD_MATERIAL (material);
      g_assert_cmpfloat (gthree_mesh_standard_material_get_metalness (standard), ==, 1);
      g_assert_cmpfloat (gthree_mesh_standard_material_get_roughness (standard), ==, 1);
      graphene_vec3_t white;
      g_assert_true (graphene_vec3_equal (gthree_mesh_standard_material_get_color (standard),
                                          graphene_vec3_init (&white, 1, 1, 1)));
    }
}

static void
unlit_material (void)
{
  const char json[] =
      "{\"asset\":{\"version\":\"2.0\"},\"extensionsUsed\":[\"KHR_materials_unlit\"],"
      "\"materials\":[{\"extensions\":{\"KHR_materials_unlit\":{}},"
      "\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.25,0.5,1,0.75]},"
      "\"emissiveFactor\":[1,1,1],\"alphaMode\":\"MASK\",\"alphaCutoff\":0.25,"
      "\"doubleSided\":true}],"
      "\"accessors\":[{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"material\":0}]}],"
      "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}";
  g_autoptr(JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, json, -1, NULL));

  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeMaterial *material = gthree_loader_get_material (loader, 0);
  g_assert_true (GTHREE_IS_MESH_BASIC_MATERIAL (material));
  graphene_vec3_t color;
  g_assert_true (graphene_vec3_equal (
      gthree_mesh_basic_material_get_color (GTHREE_MESH_BASIC_MATERIAL (material)),
      graphene_vec3_init (&color, 0.25, 0.5, 1)));
  g_assert_cmpfloat (gthree_material_get_opacity (material), ==, 0.75);
  g_assert_cmpfloat (gthree_material_get_alpha_test (material), ==, 0.25);
  g_assert_cmpint (gthree_material_get_side (material), ==, GTHREE_SIDE_DOUBLE);

  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  g_autoptr(GthreeLoader) fallback = parse_fixture_with_options (parser, options);
  g_assert_true (GTHREE_IS_MESH_STANDARD_MATERIAL (gthree_loader_get_material (fallback, 0)));
}

static void
emissive_strength (void)
{
  const char json[] =
      "{\"asset\":{\"version\":\"2.0\"},"
      "\"extensionsUsed\":[\"KHR_materials_emissive_strength\"],"
      "\"extensionsRequired\":[\"KHR_materials_emissive_strength\"],"
      "\"materials\":[{\"extensions\":{\"KHR_materials_emissive_strength\":{\"emissiveStrength\":16}},"
      "\"emissiveFactor\":[0.25,0.5,1]}],"
      "\"accessors\":[{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"material\":0}]}],"
      "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}";
  g_autoptr(JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, json, -1, NULL));

  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  g_autoptr(GthreeLoader) loader = parse_fixture_with_options (parser, options);
  GthreeMeshStandardMaterial *material =
      GTHREE_MESH_STANDARD_MATERIAL (gthree_loader_get_material (loader, 0));
  g_assert_cmpfloat (gthree_mesh_standard_material_get_emissive_intensity (material), ==, 16);
  graphene_vec3_t color;
  g_assert_true (graphene_vec3_equal (gthree_mesh_standard_material_get_emissive_color (material),
                                      graphene_vec3_init (&color, 0.25, 0.5, 1)));
}

static void
punctual_lights (void)
{
  const char json[] =
      "{\"asset\":{\"version\":\"2.0\"},\"extensionsUsed\":[\"KHR_lights_punctual\"],"
      "\"extensions\":{\"KHR_lights_punctual\":{\"lights\":["
      "{\"type\":\"directional\"},{\"type\":\"point\",\"intensity\":16},"
      "{\"type\":\"spot\",\"color\":[0.25,0.5,1],\"range\":12,"
      "\"spot\":{\"innerConeAngle\":0.25,\"outerConeAngle\":0.5}}]}},"
      "\"nodes\":["
      "{\"rotation\":[0,1,0,0],\"extensions\":{\"KHR_lights_punctual\":{\"light\":0}}},"
      "{\"translation\":[2,0,0],\"extensions\":{\"KHR_lights_punctual\":{\"light\":1}}},"
      "{\"extensions\":{\"KHR_lights_punctual\":{\"light\":1}}},"
      "{\"extensions\":{\"KHR_lights_punctual\":{\"light\":2}}}],"
      "\"scenes\":[{\"nodes\":[0,1,2,3]}]}";
  g_autoptr(JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, json, -1, NULL));
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  gthree_object_update_matrix_world (scene, TRUE);

  g_autoptr(GList) directionals = gthree_object_find_by_type (scene, GTHREE_TYPE_DIRECTIONAL_LIGHT);
  g_assert_cmpuint (g_list_length (directionals), ==, 1);
  GthreeObject *target = gthree_directional_light_get_target (directionals->data);
  g_assert_cmpfloat (graphene_matrix_get_value (gthree_object_get_world_matrix (target), 3, 2), ==,
                     1);
  g_assert_cmpfloat (gthree_light_get_intensity (directionals->data), ==, 1);

  g_autoptr(GList) points = gthree_object_find_by_type (scene, GTHREE_TYPE_POINT_LIGHT);
  g_assert_cmpuint (g_list_length (points), ==, 2);
  g_assert_true (points->data != points->next->data);
  g_assert_cmpfloat (gthree_light_get_intensity (points->data), ==, 16);
  g_assert_cmpfloat (gthree_point_light_get_distance (points->data), ==, 0);
  float x1 = graphene_matrix_get_value (gthree_object_get_world_matrix (points->data), 3, 0);
  float x2 = graphene_matrix_get_value (gthree_object_get_world_matrix (points->next->data), 3, 0);
  g_assert_cmpfloat (fabsf (x1 - x2), ==, 2);

  g_autoptr(GList) spots = gthree_object_find_by_type (scene, GTHREE_TYPE_SPOT_LIGHT);
  g_assert_cmpuint (g_list_length (spots), ==, 1);
  g_assert_cmpfloat (gthree_spot_light_get_distance (spots->data), ==, 12);
  g_assert_cmpfloat (gthree_spot_light_get_angle (spots->data), ==, 0.5);
  g_assert_cmpfloat (gthree_spot_light_get_penumbra (spots->data), ==, 0.5);
  graphene_vec3_t color;
  g_assert_true (graphene_vec3_equal (gthree_light_get_color (spots->data),
                                      graphene_vec3_init (&color, 0.25, 0.5, 1)));

  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  g_autoptr(GthreeLoader) fallback = parse_fixture_with_options (parser, options);
  g_assert_null (gthree_object_find_by_type (GTHREE_OBJECT (gthree_loader_get_scene (fallback, 0)),
                                             GTHREE_TYPE_LIGHT));
}

static void
primitive_modes (void)
{
  static const char json[] =
      "{\"asset\":{\"version\":\"2.0\"},"
      "\"accessors\":[{\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},"
      "{\"componentType\":5126,\"count\":4,\"type\":\"VEC4\"}],"
      "\"materials\":[{\"name\":\"shared\",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.25,"
      "\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.125,0.5,0.75,0.875]}}],"
      "\"meshes\":[{\"primitives\":["
      "{\"attributes\":{\"POSITION\":0,\"COLOR_0\":1},\"mode\":0,\"material\":0},"
      "{\"attributes\":{\"POSITION\":0},\"mode\":1,\"material\":0},"
      "{\"attributes\":{\"POSITION\":0},\"mode\":2,\"material\":0},"
      "{\"attributes\":{\"POSITION\":0},\"mode\":3,\"material\":0}]}],"
      "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}";
  g_autoptr(GBytes) bytes = g_bytes_new_static (json, sizeof json - 1);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  g_autoptr(GList) meshes = gthree_object_find_by_type (scene, GTHREE_TYPE_MESH);
  const GthreeDrawMode modes[] = { GTHREE_DRAW_MODE_POINTS, GTHREE_DRAW_MODE_LINES,
                                   GTHREE_DRAW_MODE_LINE_LOOP, GTHREE_DRAW_MODE_LINE_STRIP };
  g_assert_cmpuint (g_list_length (meshes), ==, G_N_ELEMENTS (modes));
  g_assert_cmpint (gthree_loader_get_n_materials (loader), ==, 2);
  guint seen = 0;
  GthreeMaterial *cached_line = NULL;
  for (GList *l = meshes; l; l = l->next)
    {
      GthreeMesh *mesh = l->data;
      GthreeMaterial *material = gthree_mesh_get_material (mesh, 0);
      GthreeDrawMode mode = gthree_mesh_get_draw_mode (mesh);
      const graphene_vec3_t *color;
      if (mode == GTHREE_DRAW_MODE_POINTS)
        {
          g_assert_true (GTHREE_IS_POINTS_MATERIAL (material));
          GthreePointsMaterial *points = GTHREE_POINTS_MATERIAL (material);
          g_assert_false (gthree_points_material_get_size_attenuation (points));
          g_assert_cmpfloat (gthree_points_material_get_size (points), ==, 1);
          g_assert_true (gthree_material_get_vertex_colors (material));
          color = gthree_points_material_get_color (points);
        }
      else
        {
          g_assert_true (GTHREE_IS_LINE_BASIC_MATERIAL (material));
          if (!cached_line)
            cached_line = material;
          g_assert_true (material == cached_line);
          g_assert_false (gthree_material_get_vertex_colors (material));
          color = gthree_line_basic_material_get_color (GTHREE_LINE_BASIC_MATERIAL (material));
        }
      g_assert_cmpstr (gthree_material_get_name (material), ==, "shared");
      g_assert_cmpfloat (graphene_vec3_get_y (color), ==, 0.5);
      g_assert_cmpfloat (gthree_material_get_opacity (material), ==, 0.875);
      g_assert_cmpfloat (gthree_material_get_alpha_test (material), ==, 0.25);
      for (guint i = 0; i < G_N_ELEMENTS (modes); i++)
        if (mode == modes[i])
          seen |= 1U << i;
    }

  g_assert_cmpuint (seen, ==, (1U << G_N_ELEMENTS (modes)) - 1);

  gthree_object_update_matrix_world (scene, TRUE);
  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  graphene_point3d_t origin = { 0, 0, 2 };
  graphene_vec3_t direction;
  graphene_ray_t ray;
  graphene_ray_init (&ray, &origin, graphene_vec3_init (&direction, 0, 0, -1));
  gthree_raycaster_set_ray (raycaster, &ray);
  g_autoptr(GPtrArray) hits = gthree_raycaster_intersect_object (raycaster, scene, TRUE, NULL);
  guint counts[G_N_ELEMENTS (modes)] = { 0 };
  for (guint i = 0; i < hits->len; i++)
    {
      GthreeRayIntersection *hit = g_ptr_array_index (hits, i);
      g_assert_cmpfloat_with_epsilon (hit->distance, 2, 0.00001);
      for (guint j = 0; j < G_N_ELEMENTS (modes); j++)
        if (gthree_mesh_get_draw_mode (GTHREE_MESH (hit->object)) == modes[j])
          counts[j]++;
    }
  g_assert_cmpuint (counts[0], ==, 4);
  g_assert_cmpuint (counts[1], ==, 2);
  g_assert_cmpuint (counts[2], ==, 4);
  g_assert_cmpuint (counts[3], ==, 3);
}

static void
camera_projections (void)
{
  static const char json[] =
      "{\"asset\":{\"version\":\"2.0\"},"
      "\"cameras\":[{\"type\":\"orthographic\",\"orthographic\":"
      "{\"xmag\":2,\"ymag\":3,\"znear\":0.1,\"zfar\":100}},"
      "{\"type\":\"perspective\",\"perspective\":{\"yfov\":1,\"znear\":0.1}}],"
      "\"nodes\":[{\"camera\":0},{\"camera\":1}],\"scenes\":[{\"nodes\":[0,1]}]}";
  g_autoptr(GBytes) bytes = g_bytes_new_static (json, sizeof json - 1);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  g_autoptr(GList) ortho = gthree_object_find_by_type (scene, GTHREE_TYPE_ORTHOGRAPHIC_CAMERA);
  const graphene_matrix_t *projection =
      gthree_camera_get_projection_matrix (GTHREE_CAMERA (ortho->data));
  g_assert_cmpfloat_with_epsilon (graphene_matrix_get_value (projection, 0, 0), 0.5, 0.00001);
  g_assert_cmpfloat_with_epsilon (graphene_matrix_get_value (projection, 1, 1), 1.0 / 3, 0.00001);
  g_autoptr(GList) perspective = gthree_object_find_by_type (scene, GTHREE_TYPE_PERSPECTIVE_CAMERA);
  GthreeCamera *camera = GTHREE_CAMERA (perspective->data);
  g_assert_cmpfloat (gthree_camera_get_far (camera), ==, INFINITY);
  projection = gthree_camera_get_projection_matrix (camera);
  g_assert_cmpfloat (graphene_matrix_get_value (projection, 2, 2), ==, -1);
  g_assert_cmpfloat_with_epsilon (graphene_matrix_get_value (projection, 3, 2), -0.2, 0.00001);
}

static JsonParser *
ior_fixture (void)
{
  JsonParser *parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonArray *materials = json_array_new ();
  JsonObject *material = json_object_new ();
  JsonObject *extensions = json_object_new ();
  JsonObject *ior = json_object_new ();
  json_object_set_double_member (ior, "ior", 0);
  json_object_set_object_member (extensions, "KHR_materials_ior", ior);
  json_object_set_object_member (material, "extensions", extensions);
  json_object_set_object_member (material, "pbrMetallicRoughness", json_object_new ());
  json_array_add_object_element (materials, material);
  json_object_set_array_member (root, "materials", materials);
  JsonArray *meshes = json_object_get_array_member (root, "meshes");
  for (guint i = 0; i < json_array_get_length (meshes); i++)
    {
      JsonArray *primitives =
          json_object_get_array_member (json_array_get_object_element (meshes, i), "primitives");
      json_object_set_int_member (json_array_get_object_element (primitives, 0), "material", 0);
    }
  return parser;
}

static void
zero_ior (void)
{
  g_autoptr(JsonParser) parser = ior_fixture ();
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeMaterial *loaded = gthree_loader_get_material (loader, 0);
  g_assert_true (GTHREE_IS_MESH_PHYSICAL_MATERIAL (loaded));
  g_assert_cmpfloat (gthree_mesh_physical_material_get_ior (GTHREE_MESH_PHYSICAL_MATERIAL (loaded)),
                     ==, 1000);
}

static void
extension_options (void)
{
  g_autoptr(JsonParser) parser = ior_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonObject *asset = json_object_get_object_member (root, "asset");
  json_object_set_string_member (asset, "generator", "Gthree loader test");
  json_object_set_string_member (asset, "copyright", "Test fixture");
  json_object_set_int_member (root, "scene", 0);

  JsonArray *used = json_array_new ();
  json_array_add_string_element (used, "KHR_materials_ior");
  json_array_add_string_element (used, "VENDOR_optional");
  json_object_set_array_member (root, "extensionsUsed", used);

  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  g_assert_false (gthree_loader_options_get_ignore_optional_extensions (options));
  g_autoptr(GthreeLoader) defaults = parse_fixture_with_options (parser, options);
  g_assert_true (GTHREE_IS_MESH_PHYSICAL_MATERIAL (gthree_loader_get_material (defaults, 0)));

  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  g_autoptr(GthreeLoaderOptions) copy = gthree_loader_options_copy (options);
  g_assert_true (gthree_loader_options_get_ignore_optional_extensions (copy));
  g_autoptr(GthreeLoader) core = parse_fixture_with_options (parser, copy);
  g_assert_true (GTHREE_IS_MESH_STANDARD_MATERIAL (gthree_loader_get_material (core, 0)));
  g_assert_false (GTHREE_IS_MESH_PHYSICAL_MATERIAL (gthree_loader_get_material (core, 0)));
  g_assert_cmpstr (gthree_loader_get_asset_version (core), ==, "2.0");
  g_assert_cmpstr (gthree_loader_get_asset_generator (core), ==, "Gthree loader test");
  g_assert_cmpstr (gthree_loader_get_asset_copyright (core), ==, "Test fixture");
  g_assert_cmpint (gthree_loader_get_default_scene_index (core), ==, 0);
  g_assert_cmpstr (gthree_loader_get_extensions_used (core)[0], ==, "KHR_materials_ior");
  g_assert_cmpstr (gthree_loader_get_extensions_used (core)[1], ==, "VENDOR_optional");
  g_assert_null (gthree_loader_get_extensions_used (core)[2]);
  g_assert_null (gthree_loader_get_extensions_required (core)[0]);

  JsonArray *required = json_array_new ();
  json_array_add_string_element (required, "KHR_materials_ior");
  json_object_set_array_member (root, "extensionsRequired", required);
  g_autoptr(GthreeLoader) extended = parse_fixture_with_options (parser, options);
  g_assert_true (GTHREE_IS_MESH_PHYSICAL_MATERIAL (gthree_loader_get_material (extended, 0)));
  g_assert_cmpstr (gthree_loader_get_extensions_required (extended)[0], ==, "KHR_materials_ior");
  g_assert_null (gthree_loader_get_extensions_required (extended)[1]);
}

static void
add_pointer_channel (JsonObject *root, const char *path, int sampler)
{
  JsonArray *used = json_array_new ();
  json_array_add_string_element (used, "KHR_animation_pointer");
  json_object_set_array_member (root, "extensionsUsed", used);

  JsonArray *animations = json_object_get_array_member (root, "animations");
  JsonObject *animation = json_array_get_object_element (animations, 0);
  JsonArray *channels = json_object_get_array_member (animation, "channels");
  JsonObject *channel = json_object_new ();
  JsonObject *target = json_object_new ();
  JsonObject *extensions = json_object_new ();
  JsonObject *pointer = json_object_new ();
  json_object_set_string_member (pointer, "pointer", path);
  json_object_set_object_member (extensions, "KHR_animation_pointer", pointer);
  json_object_set_object_member (target, "extensions", extensions);
  json_object_set_string_member (target, "path", "pointer");
  json_object_set_object_member (channel, "target", target);
  json_object_set_int_member (channel, "sampler", sampler);
  json_array_add_object_element (channels, channel);
}

static void
optional_animation_pointer (void)
{
  g_autoptr(JsonParser) parser = load_fixture ();
  add_pointer_channel (json_node_get_object (json_parser_get_root (parser)), "/extras/unsupported",
                       0);

  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "*Unsupported KHR_animation_pointer target /extras/unsupported*");
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  g_test_assert_expected_messages ();
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (gthree_loader_get_animation (loader, 0)), ==,
                   1);
}

static char *
resolve_gain_pointer (const char *pointer, gpointer user_data)
{
  g_assert_false (*(gboolean *) user_data);
  return g_str_equal (pointer, "/extras/sound~1gain") ? g_strdup ("sound gain") : NULL;
}

static void
notify_resolver_destroyed (gpointer user_data)
{
  *(gboolean *) user_data = TRUE;
}

static void
custom_animation_pointer (void)
{
  gboolean destroyed = FALSE;
  g_autoptr(JsonParser) parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  add_pointer_channel (root, "/extras/sound~1gain", 0);
  JsonObject *extras = json_object_new ();
  json_object_set_double_member (extras, "sound/gain", 1.0);
  json_object_set_object_member (root, "extras", extras);

  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_animation_pointer_resolver (options, resolve_gain_pointer, &destroyed,
                                                        notify_resolver_destroyed);
  g_autoptr(GthreeLoaderOptions) copy = gthree_loader_options_copy (options);
  g_clear_pointer (&options, gthree_loader_options_free);
  g_autoptr(GthreeLoader) loader = parse_fixture_with_options (parser, copy);
  g_clear_pointer (&copy, gthree_loader_options_free);
  g_assert_true (destroyed);

  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (clip), ==, 2);
  g_assert_cmpstr (gthree_keyframe_track_get_name (gthree_animation_clip_get_track (clip, 1)), ==,
                   "sound gain");
  g_autoptr(GthreeAnimationMixer) mixer =
                gthree_animation_mixer_new (GTHREE_OBJECT (gthree_loader_get_scene (loader, 0)));
  g_autoptr(GthreeMeshBasicMaterial) gain = gthree_mesh_basic_material_new ();
  GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_cmpfloat (gthree_material_get_opacity (GTHREE_MATERIAL (gain)), ==, 1);
  gthree_animation_mixer_uncache_action (mixer, clip, NULL);
  g_assert_true (gthree_animation_mixer_bind_property (mixer, NULL, "sound gain", G_OBJECT (gain),
                                                       "opacity", NULL));
  action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_cmpfloat (gthree_material_get_opacity (GTHREE_MATERIAL (gain)), ==, 0.5f);
}

static void
scene_animation_pointers (void)
{
  g_autoptr(JsonParser) parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  g_autoptr(JsonParser) definitions = json_parser_new ();
  g_assert_true (json_parser_load_from_data (
      definitions,
      "{\"cameras\":[{\"type\":\"perspective\",\"perspective\":{\"yfov\":1,\"znear\":0.1}}],"
      "\"extensions\":{\"KHR_lights_punctual\":{\"lights\":[{\"type\":\"point\",\"intensity\":2}]}},"
      "\"nodeExtensions\":{\"KHR_lights_punctual\":{\"light\":0}}}",
      -1, NULL));
  JsonObject *parts = json_node_get_object (json_parser_get_root (definitions));
  json_object_set_member (root, "cameras",
                          json_node_copy (json_object_get_member (parts, "cameras")));
  json_object_set_member (root, "extensions",
                          json_node_copy (json_object_get_member (parts, "extensions")));

  JsonArray *nodes = json_object_get_array_member (root, "nodes");
  for (guint i = 0; i < 2; i++)
    {
      JsonObject *node = json_array_get_object_element (nodes, i);
      json_object_set_int_member (node, "camera", 0);
      json_object_set_member (node, "extensions",
                              json_node_copy (json_object_get_member (parts, "nodeExtensions")));
    }
  JsonObject *animation =
      json_array_get_object_element (json_object_get_array_member (root, "animations"), 0);
  json_array_remove_element (json_object_get_array_member (animation, "channels"), 0);
  add_pointer_channel (root, "/nodes/1/weights/0", 0);
  add_pointer_channel (root, "/cameras/0/perspective/yfov", 0);
  add_pointer_channel (root, "/extensions/KHR_lights_punctual/lights/0/intensity", 0);

  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (clip), ==, 5);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  GthreeObject *parent = gthree_object_get_first_child (scene);
  GthreeObject *child = gthree_object_get_first_child (parent);
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (child);
  gthree_animation_action_play (gthree_animation_mixer_clip_action (mixer, clip, NULL));
  gthree_animation_mixer_update (mixer, 0.5f);

  g_autoptr(GList) cameras = gthree_object_find_by_type (parent, GTHREE_TYPE_PERSPECTIVE_CAMERA);
  g_autoptr(GList) lights = gthree_object_find_by_type (parent, GTHREE_TYPE_POINT_LIGHT);
  g_assert_cmpuint (g_list_length (cameras), ==, 2);
  g_assert_cmpuint (g_list_length (lights), ==, 2);
  for (GList *camera = cameras, *light = lights; camera; camera = camera->next, light = light->next)
    {
      gboolean inside = gthree_object_get_parent (camera->data) == child;
      g_assert_cmpfloat_with_epsilon (gthree_perspective_camera_get_fov (camera->data),
                                      (inside ? 0.5 : 1) * 180 / G_PI, 0.00001);
      g_assert_cmpfloat (gthree_light_get_intensity (light->data), ==,
                         gthree_object_get_parent (light->data) == child ? 0.5f : 2);
    }
  g_autoptr(GList) mesh = gthree_object_find_by_type (child, GTHREE_TYPE_MESH);
  g_assert_nonnull (mesh);
  g_assert_cmpfloat (g_array_index (gthree_mesh_get_morph_targets (mesh->data), float, 0), ==,
                     0.5f);
  gthree_animation_mixer_stop_all_action (mixer);
  g_assert_cmpfloat (g_array_index (gthree_mesh_get_morph_targets (mesh->data), float, 0), ==, 0);
}

static void
animated_base_color (gconstpointer data)
{
  gboolean cubic = GPOINTER_TO_INT (data);
  g_autoptr(JsonParser) parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  g_autoptr(JsonParser) additions = json_parser_new ();
  g_assert_true (json_parser_load_from_data (
      additions,
      "{"
      "\"materials\":[{\"alphaMode\":\"BLEND\",\"pbrMetallicRoughness\":{"
      "\"baseColorFactor\":[1,0,0,1]}}],"
      "\"extensionsUsed\":[\"KHR_animation_pointer\"],"
      "\"extensionsRequired\":[\"KHR_animation_pointer\"],"
      "\"channel\":{\"sampler\":1,\"target\":{\"path\":\"pointer\",\"extensions\":{"
      "\"KHR_animation_pointer\":{"
      "\"pointer\":\"/materials/0/pbrMetallicRoughness/baseColorFactor\"}}}}"
      "}",
      -1, NULL));
  JsonObject *parts = json_node_get_object (json_parser_get_root (additions));
  json_object_set_member (root, "materials",
                          json_node_copy (json_object_get_member (parts, "materials")));
  json_object_set_member (root, "extensionsUsed",
                          json_node_copy (json_object_get_member (parts, "extensionsUsed")));
  if (cubic)
    json_object_set_member (root, "extensionsRequired",
                            json_node_copy (json_object_get_member (parts, "extensionsRequired")));

  JsonArray *meshes = json_object_get_array_member (root, "meshes");
  for (guint i = 0; i < 2; i++)
    {
      JsonObject *mesh = json_array_get_object_element (meshes, i);
      JsonArray *primitives = json_object_get_array_member (mesh, "primitives");
      JsonObject *primitive = json_array_get_object_element (primitives, 0);
      json_object_set_int_member (primitive, "material", 0);
      if (i == 1)
        {
          json_object_remove_member (primitive, "targets");
          json_object_remove_member (mesh, "weights");
        }
    }

  const float linear_values[][4] = { { 1, 0, 0, 1 }, { 0, 1, 0, 0.5f } };
  const float cubic_values[][4] = { { 0, 0, 0, 0 },      { 1, 0, 0, 1 },    { -1, 1, 0, -0.5f },
                                    { -1, 1, 0, -0.5f }, { 0, 1, 0, 0.5f }, { 0, 0, 0, 0 } };
  gsize size = cubic ? sizeof cubic_values : sizeof linear_values;
  g_autofree char *encoded = g_base64_encode (
      cubic ? (const guchar *) cubic_values : (const guchar *) linear_values, size);
  g_autofree char *uri = g_strconcat ("data:application/octet-stream;base64,", encoded, NULL);
  JsonObject *buffer = json_object_new ();
  json_object_set_int_member (buffer, "byteLength", size);
  json_object_set_string_member (buffer, "uri", uri);
  json_array_add_object_element (json_object_get_array_member (root, "buffers"), buffer);
  JsonObject *view = json_object_new ();
  json_object_set_int_member (view, "buffer", 1);
  json_object_set_int_member (view, "byteLength", size);
  json_array_add_object_element (json_object_get_array_member (root, "bufferViews"), view);
  JsonObject *accessor = json_object_new ();
  json_object_set_int_member (accessor, "bufferView", 4);
  json_object_set_int_member (accessor, "count", cubic ? 6 : 2);
  json_object_set_int_member (accessor, "componentType", 5126);
  json_object_set_string_member (accessor, "type", "VEC4");
  json_array_add_object_element (json_object_get_array_member (root, "accessors"), accessor);

  JsonObject *animation =
      json_array_get_object_element (json_object_get_array_member (root, "animations"), 0);
  JsonObject *sampler = json_object_new ();
  json_object_set_int_member (sampler, "input", 2);
  json_object_set_int_member (sampler, "output", 4);
  if (cubic)
    json_object_set_string_member (sampler, "interpolation", "CUBICSPLINE");
  json_array_add_object_element (json_object_get_array_member (animation, "samplers"), sampler);
  json_array_add_element (json_object_get_array_member (animation, "channels"),
                          json_node_copy (json_object_get_member (parts, "channel")));

  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (clip), ==, 5);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  g_autoptr(GList) objects = gthree_object_find_by_type (scene, GTHREE_TYPE_MESH);
  GthreeMaterial *a = gthree_mesh_get_material (objects->data, 0);
  GthreeMaterial *b = gthree_mesh_get_material (objects->next->data, 0);
  g_assert_true (a != b);
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (scene);
  GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 0.5f);
  for (GList *l = objects; l; l = l->next)
    {
      GthreeMaterial *material = gthree_mesh_get_material (l->data, 0);
      const graphene_vec3_t *rgb =
          gthree_mesh_standard_material_get_color (GTHREE_MESH_STANDARD_MATERIAL (material));
      g_assert_cmpfloat (graphene_vec3_get_x (rgb), ==, 0.5f);
      g_assert_cmpfloat (graphene_vec3_get_y (rgb), ==, 0.5f);
      g_assert_cmpfloat (gthree_material_get_opacity (material), ==, 0.75f);
    }
  gthree_animation_action_stop (action);
  g_assert_cmpfloat (gthree_material_get_opacity (a), ==, 1);
  g_assert_cmpfloat (gthree_material_get_opacity (b), ==, 1);

  g_autoptr(GthreeAnimationClip) delta = gthree_animation_clip_new_additive (clip, NULL, 0, NULL);
  g_assert_nonnull (delta);
  GthreeAnimationAction *overlay = gthree_animation_mixer_clip_action (mixer, delta, NULL);
  gthree_animation_action_play (overlay);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_cmpfloat_with_epsilon (gthree_material_get_opacity (a), 0.75f, 0.00001f);
  g_assert_cmpfloat_with_epsilon (gthree_material_get_opacity (b), 0.75f, 0.00001f);

  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  g_autoptr(GthreeLoader) core = parse_fixture_with_options (parser, options);
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (gthree_loader_get_animation (core, 0)), ==,
                   cubic ? 5 : 1);
}

static void
append_asset_buffer (GString *json, const void *data, gsize size)
{
  g_autofree char *base64 = g_base64_encode (data, size);
  g_string_append_printf (json,
                          "\"asset\":{\"version\":\"2.0\"},"
                          "\"buffers\":[{\"byteLength\":%" G_GSIZE_FORMAT
                          ",\"uri\":\"data:application/octet-stream;base64,%s\"}],",
                          size, base64);
}

static void
sparse_accessor (gconstpointer data)
{
  int index_type = GPOINTER_TO_INT (data);
  int index_size = index_type == 5121 ? 1 : index_type == 5123 ? 2 : 4;
  guint8 payload[51] = {
    1,   2,   3,  0,   4,   5,          6,   0,   7,   8,   9,   0,   [12] = 1, [20] = 20,
    21,  22,  30, 31,  32,  [28] = 101, 102, 103, 0,   104, 105, 106, 0,        107,
    108, 109, 0,  111, 112, 113,        0,   114, 115, 116, 0,   117, 118,      119,
  };
  payload[12 + index_size] = 2;
  static const char sparse_format[] =
      "\"sparse\":{\"count\":2,\"indices\":{\"bufferView\":1,\"componentType\":%d},"
      "\"values\":{\"bufferView\":%d}}";
  g_autofree char *vectors = g_strdup_printf (sparse_format, index_type, 2);
  g_autofree char *matrices = g_strdup_printf (sparse_format, index_type, 3);
  for (int bad_index = 0; bad_index < 3; bad_index++)
    {
      if (bad_index != 0)
        payload[12 + index_size] = bad_index == 1 ? 1 : 3;
      g_autoptr(GString) json = g_string_new ("{");
      append_asset_buffer (json, payload, sizeof payload);
      g_string_append_printf (
          json,
          "\"bufferViews\":[{\"buffer\":0,\"byteLength\":12,\"byteStride\":4},"
          "{\"buffer\":0,\"byteOffset\":12,\"byteLength\":8},"
          "{\"buffer\":0,\"byteOffset\":20,\"byteLength\":6},"
          "{\"buffer\":0,\"byteOffset\":28,\"byteLength\":23}],"
          "\"accessors\":[{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
          "{\"bufferView\":0,\"componentType\":5121,\"count\":3,\"type\":\"VEC3\"},"
          "{\"bufferView\":0,\"componentType\":5121,\"count\":3,\"type\":\"VEC3\",%s},"
          "{\"componentType\":5121,\"count\":3,\"type\":\"VEC3\",%s},"
          "{\"componentType\":5121,\"count\":3,\"type\":\"MAT3\",%s}],"
          "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,"
          "\"_BASE\":1,\"_PATCHED\":2,\"_ZERO\":3,\"_MATRIX\":4}}]}],"
          "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}",
          vectors, vectors, matrices);

      g_autoptr(GBytes) bytes = g_bytes_new (json->str, json->len);
      g_autoptr(GError) error = NULL;
      g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
      if (bad_index)
        {
          g_assert_null (loader);
          g_assert_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA);
          continue;
        }

      g_assert_no_error (error);
      g_assert_nonnull (loader);
      GthreeScene *scene = gthree_loader_get_scene (loader, 0);
      g_autoptr(GList) meshes =
                    gthree_object_find_by_type (GTHREE_OBJECT (scene), GTHREE_TYPE_MESH);
      g_assert_nonnull (meshes);
      GthreeGeometry *geometry = gthree_mesh_get_geometry (meshes->data);
      GthreeAttribute *base = gthree_geometry_get_attribute (geometry, "_BASE");
      GthreeAttribute *patched = gthree_geometry_get_attribute (geometry, "_PATCHED");
      GthreeAttribute *zero = gthree_geometry_get_attribute (geometry, "_ZERO");
      GthreeAttribute *matrix = gthree_geometry_get_attribute (geometry, "_MATRIX");
      g_assert_cmpmem (gthree_attribute_peek_uint8_at (base, 1), 3, payload + 4, 3);
      g_assert_cmpmem (gthree_attribute_peek_uint8_at (patched, 0), 3, payload, 3);
      g_assert_cmpmem (gthree_attribute_peek_uint8_at (patched, 1), 3, payload + 20, 3);
      static const guint8 empty[3] = { 0 };
      g_assert_cmpmem (gthree_attribute_peek_uint8_at (zero, 0), 3, empty, 3);
      g_assert_cmpmem (gthree_attribute_peek_uint8_at (zero, 2), 3, payload + 23, 3);
      static const guint8 expected_matrix[9] = { 111, 112, 113, 114, 115, 116, 117, 118, 119 };
      g_assert_cmpmem (gthree_attribute_peek_uint8_at (matrix, 2), 9, expected_matrix, 9);
    }
}

static void
quantized_mesh (void)
{
  const guint8 payload[] = {
    100, 0, 56,  255, 0, 0, 0,   0,   200, 0,   0, 0, 0, 0, 0,   0, 100, 0, 100,
    0,   0, 0,   0,   0, 0, 0,   127, 0,   128, 0, 0, 0, 0, 127, 0, 0,   0, 255,
    0,   0, 128, 0,   0, 0, 255, 255, 0,   0,   1, 0, 0, 0, 246, 2, 0,
  };
  g_autoptr(GString) json = g_string_new ("{");
  append_asset_buffer (json, payload, sizeof payload);
  g_string_append (
      json,
      "\"extensionsUsed\":[\"KHR_mesh_quantization\"],"
      "\"extensionsRequired\":[\"KHR_mesh_quantization\"],"
      "\"bufferViews\":[{\"buffer\":0,\"byteLength\":24,\"byteStride\":8},"
      "{\"buffer\":0,\"byteOffset\":24,\"byteLength\":12,\"byteStride\":4},"
      "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":12,\"byteStride\":4},"
      "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":1},"
      "{\"buffer\":0,\"byteOffset\":52,\"byteLength\":3}],"
      "\"accessors\":[{\"bufferView\":0,\"componentType\":5122,\"count\":3,\"type\":\"VEC3\"},"
      "{\"bufferView\":1,\"componentType\":5120,\"normalized\":true,\"count\":3,\"type\":\"VEC3\"},"
      "{\"bufferView\":2,\"componentType\":5121,\"normalized\":true,\"count\":3,\"type\":\"VEC2\"},"
      "{\"componentType\":5120,\"count\":3,\"type\":\"VEC3\",\"sparse\":{\"count\":1,"
      "\"indices\":{\"bufferView\":3,\"componentType\":5121},\"values\":{\"bufferView\":4}}}],"
      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},"
      "\"targets\":[{\"POSITION\":3}]}]}],"
      "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}");

  g_autoptr(JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, json->str, json->len, NULL));
  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  g_autoptr(GthreeLoader) loader = parse_fixture_with_options (parser, options);
  g_autoptr(GList) meshes = gthree_object_find_by_type (
      GTHREE_OBJECT (gthree_loader_get_scene (loader, 0)), GTHREE_TYPE_MESH);
  g_assert_nonnull (meshes);
  GthreeGeometry *geometry = gthree_mesh_get_geometry (meshes->data);
  GthreeAttribute *position = gthree_geometry_get_position (geometry);
  GthreeAttribute *normal = gthree_geometry_get_normal (geometry);
  GthreeAttribute *uv = gthree_geometry_get_attribute (geometry, "uv");

  g_assert_cmpint (gthree_attribute_get_attribute_type (position), ==, GTHREE_ATTRIBUTE_TYPE_INT16);
  g_assert_false (gthree_attribute_get_normalized (position));
  g_assert_cmpint (gthree_attribute_get_stride (position), ==, 4);
  g_assert_cmpint (gthree_attribute_peek_int16_at (position, 0)[1], ==, -200);
  g_assert_cmpint (gthree_attribute_get_attribute_type (normal), ==, GTHREE_ATTRIBUTE_TYPE_INT8);
  g_assert_true (gthree_attribute_get_normalized (normal));
  g_assert_cmpint (gthree_attribute_peek_int8_at (normal, 1)[0], ==, -128);
  graphene_vec3_t n;
  gthree_attribute_get_vec3 (normal, 1, &n);
  g_assert_cmpfloat (graphene_vec3_get_x (&n), ==, -1);
  g_assert_cmpint (gthree_attribute_get_attribute_type (uv), ==, GTHREE_ATTRIBUTE_TYPE_UINT8);
  g_assert_true (gthree_attribute_get_normalized (uv));
  graphene_vec2_t coords;
  gthree_attribute_get_vec2 (uv, 1, &coords);
  g_assert_cmpfloat_with_epsilon (graphene_vec2_get_x (&coords), 128.f / 255, 0.000001);

  GPtrArray *morphs = gthree_geometry_get_morph_attributes (geometry, "position");
  g_assert_true (gthree_geometry_get_morph_targets_relative (geometry));
  GthreeAttribute *delta = g_ptr_array_index (morphs, 0);
  g_assert_cmpint (gthree_attribute_get_attribute_type (delta), ==, GTHREE_ATTRIBUTE_TYPE_INT8);
  g_assert_false (gthree_attribute_get_normalized (delta));
  const gint8 expected[] = { -10, 2, 0 };
  g_assert_cmpmem (gthree_attribute_peek_int8_at (delta, 1), sizeof expected, expected,
                   sizeof expected);

  const graphene_box_t *bounds = gthree_geometry_get_bounding_box (geometry);
  graphene_point3d_t min, max;
  graphene_box_get_min (bounds, &min);
  graphene_box_get_max (bounds, &max);
  g_assert_cmpfloat (min.x, ==, 100);
  g_assert_cmpfloat (min.y, ==, -200);
  g_assert_cmpfloat (max.x, ==, 200);
  g_assert_cmpfloat (max.y, ==, 100);
}

static void
interleaved_slice (void)
{
  const gint8 data[] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 3, 0, 127, 0, 0, 0,
    4, 5, 6, 0, 0, 127, 0, 0,
    7, 8, 9, 0, 0, 0, 127,
  };
  g_autoptr(GString) json = g_string_new ("{");
  append_asset_buffer (json, data, sizeof data);
  g_string_append (
      json,
      "\"extensionsUsed\":[\"KHR_mesh_quantization\"],"
      "\"extensionsRequired\":[\"KHR_mesh_quantization\"],"
      "\"bufferViews\":[{\"buffer\":0,\"byteLength\":31,\"byteStride\":8}],"
      "\"accessors\":[{\"bufferView\":0,\"byteOffset\":8,\"componentType\":5120,"
      "\"count\":3,\"type\":\"VEC3\"},{\"bufferView\":0,\"byteOffset\":12,"
      "\"componentType\":5120,\"normalized\":true,\"count\":3,\"type\":\"VEC3\"}],"
      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1}}]}],"
      "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}");

  g_autoptr(GBytes) bytes = g_bytes_new (json->str, json->len);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr(GList) meshes = gthree_object_find_by_type (
      GTHREE_OBJECT (gthree_loader_get_scene (loader, 0)), GTHREE_TYPE_MESH);
  g_assert_nonnull (meshes);
  GthreeGeometry *geometry = gthree_mesh_get_geometry (meshes->data);
  GthreeAttribute *position = gthree_geometry_get_position (geometry);
  GthreeAttribute *normal = gthree_geometry_get_normal (geometry);
  GthreeAttributeArray *array = gthree_attribute_get_array (position);
  g_assert_true (array == gthree_attribute_get_array (normal));
  g_assert_cmpint (gthree_attribute_array_get_len (array), ==, 24);
  g_assert_cmpint (gthree_attribute_get_item_offset (position), ==, 0);
  g_assert_cmpint (gthree_attribute_get_item_offset (normal), ==, 4);
  g_assert_cmpmem (gthree_attribute_peek_int8_at (position, 0), 3, data + 8, 3);
  g_assert_cmpmem (gthree_attribute_peek_int8_at (normal, 2), 3, data + 28, 3);
}

static void
animated_morph_cube (void)
{
  g_autoptr(GFile) file = g_file_new_for_path (SRCDIR "/../examples/models/AnimatedMorphCube.glb");
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = g_file_load_bytes (file, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  g_autoptr(GList) meshes = gthree_object_find_by_type (scene, GTHREE_TYPE_MESH);
  g_assert_cmpuint (g_list_length (meshes), ==, 1);
  GthreeMesh *mesh = meshes->data;
  GthreeGeometry *geometry = gthree_mesh_get_geometry (mesh);
  g_assert_true (gthree_geometry_get_morph_targets_relative (geometry));
  g_assert_cmpint (gthree_attribute_get_attribute_type (gthree_geometry_get_position (geometry)),
                   ==, GTHREE_ATTRIBUTE_TYPE_UINT16);
  GthreeAttributeArray *vertices =
                gthree_attribute_get_array (gthree_geometry_get_position (geometry));
  GthreeAttributeArray *base_normals =
                gthree_attribute_get_array (gthree_geometry_get_normal (geometry));
  g_assert_cmpint (gthree_attribute_array_get_count (vertices), ==, 24);
  g_assert_cmpint (gthree_attribute_array_get_count (base_normals), ==, 24);
  GPtrArray *positions = gthree_geometry_get_morph_attributes (geometry, "position");
  GPtrArray *normals = gthree_geometry_get_morph_attributes (geometry, "normal");
  g_assert_cmpuint (positions->len, ==, 2);
  g_assert_cmpuint (normals->len, ==, 2);
  for (int i = 0; i < 2; i++)
    {
      GthreeAttribute *position = g_ptr_array_index (positions, i);
      GthreeAttribute *normal = g_ptr_array_index (normals, i);
      g_assert_cmpint (gthree_attribute_get_attribute_type (position), ==,
                       GTHREE_ATTRIBUTE_TYPE_INT16);
      g_assert_false (gthree_attribute_get_normalized (position));
      g_assert_cmpint (gthree_attribute_get_attribute_type (normal), ==,
                       GTHREE_ATTRIBUTE_TYPE_INT8);
      g_assert_true (gthree_attribute_get_normalized (normal));
    }

  graphene_vec3_t delta;
  gthree_attribute_get_vec3 (g_ptr_array_index (normals, 1), 12, &delta);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_y (&delta), 37.f / 127, 0.00001);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_z (&delta), -90.f / 127, 0.00001);

  g_assert_cmpint (gthree_loader_get_n_animations (loader), ==, 1);
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (scene);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  gthree_animation_action_play (gthree_animation_mixer_clip_action (mixer, clip, NULL));
  GArray *weights = gthree_mesh_get_morph_targets (mesh);
  g_assert_cmpuint (weights->len, ==, 2);

  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  graphene_point3d_t origin = { 0.25, 0.5, 3 };
  graphene_vec3_t direction;
  graphene_ray_t ray;
  graphene_ray_init (&ray, &origin, graphene_vec3_init (&direction, 0, 0, -1));
  gthree_raycaster_set_ray (raycaster, &ray);

  const struct {
    float time, thin, angle, hit_z;
  } poses[] = {
    { 0, 0, 0, 1 },
    { 1.6, 1, 0, -0.8931 },
    { 2.4, 128.f / 255, 128.f / 255, -0.6991 },
    { 3.4, 0, 1, -0.4918 },
  };
  for (guint i = 0; i < G_N_ELEMENTS (poses); i++)
    {
      gthree_animation_mixer_set_time (mixer, poses[i].time);
      gthree_object_update_matrix_world (scene, TRUE);
      g_assert_cmpfloat_with_epsilon (g_array_index (weights, float, 0), poses[i].thin, 0.00001);
      g_assert_cmpfloat_with_epsilon (g_array_index (weights, float, 1), poses[i].angle, 0.00001);
      g_autoptr(GPtrArray) hits = gthree_raycaster_intersect_object (raycaster, scene, TRUE, NULL);
      g_assert_cmpuint (hits->len, ==, 1);
      GthreeRayIntersection *hit = g_ptr_array_index (hits, 0);
      g_assert_cmpfloat_with_epsilon (hit->point.z, poses[i].hit_z, 0.001);
    }
}

static void
gltf_morph_tangents_and_weights (void)
{
  static const float values[] = {
    0, 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, -1, 1, 0, 0, -1, 1, 0, 0, -1, -1, 1, 0, -1, 1, 0, -1, 1, 0,
  };
  guint32 payload[G_N_ELEMENTS (values)];
  for (guint i = 0; i < G_N_ELEMENTS (values); i++)
    {
      guint32 word;
      memcpy (&word, &values[i], sizeof word);
      payload[i] = GUINT32_TO_LE (word);
    }

  g_autoptr(GString) json = g_string_new ("{");
  append_asset_buffer (json, payload, sizeof payload);
  g_string_append (json, "\"bufferViews\":[{\"buffer\":0,\"byteLength\":36},"
                         "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":48},"
                         "{\"buffer\":0,\"byteOffset\":84,\"byteLength\":36}],"
                         "\"accessors\":[{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                         "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                         "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
                         "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
                         "\"meshes\":[{\"weights\":[0.25,0],\"primitives\":["
                         "{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TANGENT\":2},"
                         "\"targets\":[{\"TANGENT\":3},{\"NORMAL\":0}]}]}],"
                         "\"nodes\":[{\"mesh\":0,\"name\":\"override\",\"weights\":[1.25,0.5]},"
                         "{\"mesh\":0,\"name\":\"default\"}],\"scenes\":[{\"nodes\":[0,1]}]}");
  g_autoptr(GBytes) bytes = g_bytes_new (json->str, json->len);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);

  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  GthreeMesh *override = GTHREE_MESH (
      gthree_object_get_first_child (gthree_object_find_first_by_name (scene, "override")));
  GthreeMesh *defaults = GTHREE_MESH (
      gthree_object_get_first_child (gthree_object_find_first_by_name (scene, "default")));
  GArray *weights = gthree_mesh_get_morph_targets (override);
  g_assert_cmpfloat (g_array_index (weights, float, 0), ==, 1.25);
  g_assert_cmpfloat (g_array_index (weights, float, 1), ==, 0.5);
  weights = gthree_mesh_get_morph_targets (defaults);
  g_assert_cmpfloat (g_array_index (weights, float, 0), ==, 0.25);
  g_assert_cmpfloat (g_array_index (weights, float, 1), ==, 0);
  GthreeGeometry *geometry = gthree_mesh_get_geometry (override);
  GPtrArray *tangents = gthree_geometry_get_morph_attributes (geometry, "tangent");
  g_assert_cmpuint (tangents->len, ==, 2);
  g_assert_true (gthree_geometry_get_morph_targets_relative (geometry));
  g_assert_cmpint (gthree_attribute_get_item_size (tangents->pdata[0]), ==, 3);
  const float changed[] = { -1, 1, 0 }, unchanged[] = { 0, 0, 0 };
  g_assert_cmpmem (gthree_attribute_peek_float_at (tangents->pdata[0], 0), sizeof changed, changed,
                   sizeof changed);
  g_assert_cmpmem (gthree_attribute_peek_float_at (tangents->pdata[1], 0), sizeof unchanged,
                   unchanged, sizeof unchanged);
}

static void
gltf_repeated_animation_times (void)
{
  const float samples[] = {
    0, 0, 1, 1, 2, 2, 1, 0, 0, 2, 0, 0, 3, 0, 0, 4, 0, 0, 5, 0, 0, 6, 0, 0,
  };
  guint32 payload[G_N_ELEMENTS (samples)];
  for (guint i = 0; i < G_N_ELEMENTS (samples); i++)
    {
      guint32 word;
      memcpy (&word, &samples[i], sizeof word);
      payload[i] = GUINT32_TO_LE (word);
    }

  g_autoptr(GString) json = g_string_new ("{");
  append_asset_buffer (json, payload, sizeof payload);
  g_string_append (
      json,
      "\"bufferViews\":[{\"buffer\":0,\"byteLength\":24},"
      "{\"buffer\":0,\"byteOffset\":24,\"byteLength\":72}],"
      "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":6,\"type\":\"SCALAR\"},"
      "{\"bufferView\":1,\"componentType\":5126,\"count\":6,\"type\":\"VEC3\"}],"
      "\"nodes\":[{}],\"scenes\":[{\"nodes\":[0]}],"
      "\"animations\":[{\"samplers\":[{\"input\":0,\"output\":1}],"
      "\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"translation\"}}]}]}");
  g_autoptr(GBytes) bytes = g_bytes_new (json->str, json->len);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  GthreeKeyframeTrack *track = gthree_animation_clip_get_track (clip, 0);
  GthreeAttributeArray *times = gthree_keyframe_track_get_times (track);
  g_assert_cmpint (gthree_attribute_array_get_count (times), ==, 3);
  for (int i = 0; i < 3; i++)
    g_assert_cmpfloat (gthree_attribute_array_get_float_at (times, i, 0), ==, i);

  g_autoptr(GthreeInterpolant) interpolant = gthree_keyframe_track_create_interpolant (track);
  const float test_times[] = { 0, 0.5, 1, 2 };
  const float expected[] = { 2, 3, 4, 6 };
  for (guint i = 0; i < G_N_ELEMENTS (test_times); i++)
    g_assert_cmpfloat (gthree_attribute_array_get_float_at (
                           gthree_interpolant_evaluate (interpolant, test_times[i]), 0, 0),
                       ==, expected[i]);
}

static void
gltf_cubic_spline (void)
{
  static const float samples[] = {
    1,  3, 6, 0, 0, 0, 2, 0, 0, 4, 0, 0, 2, 0, 0, 6, 0, 0, 3, 0, 0,    1,    0, 0,
    10, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0.5f, 0.5f, 0, 0,
  };
  static const gint8 rotations[][4] = {
    { 0, 0, 0, 0 },  { 0, 0, 0, 127 }, { 0, 0, 0, 0 },   { 0, 0, 0, 0 }, { 0, 0, 127, 0 },
    { 64, 0, 0, 0 }, { 0, 0, 0, 0 },   { 0, 127, 0, 0 }, { 0, 0, 0, 0 },
  };
  guint8 payload[sizeof samples + sizeof rotations];
  for (guint i = 0; i < G_N_ELEMENTS (samples); i++)
    {
      guint32 word;
      memcpy (&word, &samples[i], sizeof word);
      word = GUINT32_TO_LE (word);
      memcpy (payload + i * sizeof word, &word, sizeof word);
    }
  memcpy (payload + sizeof samples, rotations, sizeof rotations);

  g_autoptr(GString) json = g_string_new ("{");
  append_asset_buffer (json, payload, sizeof payload);
  g_string_append (
      json,
      "\"bufferViews\":[{\"buffer\":0,\"byteLength\":12},"
      "{\"buffer\":0,\"byteOffset\":12,\"byteLength\":108},"
      "{\"buffer\":0,\"byteOffset\":120,\"byteLength\":72},"
      "{\"buffer\":0,\"byteOffset\":192,\"byteLength\":36}],"
      "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"SCALAR\"},"
      "{\"bufferView\":1,\"componentType\":5126,\"count\":9,\"type\":\"VEC3\"},"
      "{\"bufferView\":2,\"componentType\":5126,\"count\":18,\"type\":\"SCALAR\"},"
      "{\"bufferView\":3,\"componentType\":5120,\"normalized\":true,\"count\":9,\"type\":\"VEC4\"},"
      "{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":4},"
      "\"targets\":[{\"POSITION\":4},{\"POSITION\":4}]}]}],"
      "\"nodes\":[{\"mesh\":0,\"name\":\"animated\"}],\"scenes\":[{\"nodes\":[0]}],"
      "\"animations\":[{\"samplers\":["
      "{\"input\":0,\"output\":1,\"interpolation\":\"CUBICSPLINE\"},"
      "{\"input\":0,\"output\":3,\"interpolation\":\"CUBICSPLINE\"},"
      "{\"input\":0,\"output\":2,\"interpolation\":\"CUBICSPLINE\"}],"
      "\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"translation\"}},"
      "{\"sampler\":1,\"target\":{\"node\":0,\"path\":\"rotation\"}},"
      "{\"sampler\":2,\"target\":{\"node\":0,\"path\":\"weights\"}}]}]}");
  g_autoptr(GBytes) bytes = g_bytes_new (json->str, json->len);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (loader);
  GthreeScene *scene = gthree_loader_get_scene (loader, 0);
  GthreeAnimationClip *clip = gthree_loader_get_animation (loader, 0);
  g_assert_cmpint (gthree_animation_clip_get_n_tracks (clip), ==, 3);

  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (GTHREE_OBJECT (scene));
  gthree_animation_action_play (gthree_animation_mixer_clip_action (mixer, clip, NULL));
  gthree_animation_mixer_update (mixer, 2);
  GthreeObject *node = gthree_object_find_first_by_name (GTHREE_OBJECT (scene), "animated");
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (gthree_object_get_position (node)), 4.5f,
                                  0.0001f);
  graphene_vec4_t rotation;
  graphene_quaternion_to_vec4 (gthree_object_get_quaternion (node), &rotation);
  g_assert_cmpfloat_with_epsilon (graphene_vec4_get_z (&rotation), 0.707107f, 0.0001f);
  g_assert_cmpfloat_with_epsilon (graphene_vec4_get_w (&rotation), 0.707107f, 0.0001f);
  g_autoptr(GList) meshes = gthree_object_find_by_type (GTHREE_OBJECT (scene), GTHREE_TYPE_MESH);
  GArray *weights = gthree_mesh_get_morph_targets (meshes->data);
  g_assert_cmpfloat_with_epsilon (g_array_index (weights, float, 0), 0.75f, 0.0001f);
  g_assert_cmpfloat_with_epsilon (g_array_index (weights, float, 1), 0.25f, 0.0001f);

  graphene_quaternion_t inverse_reference, delta_rotation, base_rotation, expected;
  graphene_quaternion_invert (gthree_object_get_quaternion (node), &inverse_reference);
  gthree_animation_mixer_set_time (mixer, 4);
  graphene_quaternion_multiply (&inverse_reference, gthree_object_get_quaternion (node),
                                &delta_rotation);
  gthree_animation_mixer_stop_all_action (mixer);

  g_autoptr(GthreeAnimationClip) delta = gthree_animation_clip_new_additive (clip, NULL, 2, &error);
  g_assert_no_error (error);
  g_assert_nonnull (delta);
  graphene_quaternion_init_from_angle_vec3 (&base_rotation, 45, graphene_vec3_x_axis ());
  gthree_object_set_quaternion (node, &base_rotation);
  GthreeAnimationAction *overlay = gthree_animation_mixer_clip_action (mixer, delta, NULL);
  gthree_animation_action_play (overlay);
  gthree_animation_action_set_time (overlay, 4);
  gthree_animation_mixer_update (mixer, 0);
  graphene_quaternion_multiply (&base_rotation, &delta_rotation, &expected);
  g_assert_cmpfloat_with_epsilon (
      fabsf (graphene_quaternion_dot (&expected, gthree_object_get_quaternion (node))), 1,
      0.00001f);

  graphene_quaternion_t identity;
  graphene_quaternion_init_identity (&identity);
  graphene_quaternion_slerp (&identity, &delta_rotation, 0.5f, &delta_rotation);
  graphene_quaternion_multiply (&base_rotation, &delta_rotation, &expected);
  gthree_animation_action_set_effective_weight (overlay, 0.5f);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_cmpfloat_with_epsilon (
      fabsf (graphene_quaternion_dot (&expected, gthree_object_get_quaternion (node))), 1,
      0.00001f);
  gthree_animation_action_stop (overlay);

  GthreeKeyframeTrack *track = gthree_animation_clip_get_track (clip, 0);
  g_autoptr(GthreeInterpolant) spline = gthree_keyframe_track_create_interpolant (track);
  g_assert_cmpfloat (
      gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (spline, 0), 0, 0), ==, 2);
  g_assert_cmpfloat (
      gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (spline, 6), 0, 0), ==, 10);
  g_assert_cmpfloat (
      gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (spline, 8), 0, 0), ==, 10);

  gthree_keyframe_track_scale (track, 2);
  g_autoptr(GthreeInterpolant) scaled = gthree_keyframe_track_create_interpolant (track);
  g_assert_cmpfloat_with_epsilon (
      gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (scaled, 4), 0, 0), 4.5f,
      0.0001f);
  gthree_keyframe_track_trim (track, 5, 12);
  g_autoptr(GthreeInterpolant) trimmed = gthree_keyframe_track_create_interpolant (track);
  g_assert_cmpfloat_with_epsilon (
      gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (trimmed, 9), 0, 0), 8.75f,
      0.0001f);
}

static void
external_resource_uris (void)
{
  static const char json[] = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":["
                             "{\"byteLength\":1,\"uri\":\"raw data.bin\"},"
                             "{\"byteLength\":1,\"uri\":\"encoded%20data.bin\"},"
                             "{\"byteLength\":1,\"uri\":\"literal%2520data.bin\"}]}";
  static const char *names[] = { "raw data.bin", "encoded data.bin", "literal%20data.bin" };
  g_autoptr(GError) error = NULL;
  g_autofree char *path = g_dir_make_tmp ("gthree loader-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr(GFile) directory = g_file_new_for_path (path);

  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_autoptr(GFile) file = g_file_get_child (directory, names[i]);
      g_assert_true (g_file_replace_contents (file, "a", 1, NULL, FALSE, G_FILE_CREATE_NONE, NULL,
                                              NULL, &error));
      g_assert_no_error (error);
    }

  g_autoptr(GBytes) bytes = g_bytes_new_static (json, sizeof json - 1);
  g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, directory, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (loader);

  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_autoptr(GFile) file = g_file_get_child (directory, names[i]);
      g_assert_true (g_file_delete (file, NULL, &error));
      g_assert_no_error (error);
    }
  g_assert_true (g_file_delete (directory, NULL, &error));
  g_assert_no_error (error);
}

static void
gltf_errors (void)
{
  static const struct {
    const char *json;
    GthreeLoaderError code;
  } cases[] = {
    { "{", GTHREE_LOADER_ERROR_INVALID_JSON },
    { "null", GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":2}}", GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"1.0\"}}", GTHREE_LOADER_ERROR_UNSUPPORTED_VERSION },
    { "{\"asset\":{\"version\":\"2.0\"},\"extensionsRequired\":[42]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"extensionsRequired\":[\"VENDOR_required\"]}",
      GTHREE_LOADER_ERROR_UNSUPPORTED_EXTENSION },
    { "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[false]}", GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"children\":[0]}]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"scenes\":[{\"nodes\":[-1]}]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":2,\"uri\":\"data:,a\"}]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":1,\"uri\":\"data:text/plain,%GG\"}]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":1,\"uri\":\"data:,a\"}],"
      "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":2,\"byteLength\":1}]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":1,\"uri\":\"data:,a\"}],"
      "\"bufferViews\":[{\"buffer\":0,\"byteLength\":1}],\"accessors\":[{\"bufferView\":0,"
      "\"componentType\":5121,\"count\":2,\"type\":\"SCALAR\"}]}",
      GTHREE_LOADER_ERROR_INVALID_DATA },
    { "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":1,\"uri\":\"absent-buffer.bin\"}]}",
      GTHREE_LOADER_ERROR_RESOURCE },
  };
  g_autoptr(GFile) base = g_file_new_for_path (SRCDIR "/gltf");
  g_autoptr(GthreeLoaderOptions) options = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (options, TRUE);
  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autoptr(GBytes) bytes = g_bytes_new_static (cases[i].json, strlen (cases[i].json));
      g_autoptr(GError) error = NULL;
      g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, base, options, &error);
      g_assert_null (loader);
      g_assert_error (error, GTHREE_LOADER_ERROR, (int) cases[i].code);
    }
}

static void
glb_chunks (void)
{
  static const char header[] = "glTF\002\0\0\0\064\0\0\0\034\0\0\0JSON";
  static const char json[] = "{\"asset\":{\"version\":\"2.0\"}} ";
  static const char unknown[] = "\0\0\0\0TEST";
  g_autoptr(GByteArray) image = g_byte_array_new ();
  g_byte_array_append (image, (const guint8 *) header, sizeof header - 1);
  g_byte_array_append (image, (const guint8 *) json, sizeof json - 1);
  g_byte_array_append (image, (const guint8 *) unknown, sizeof unknown - 1);
  image->data[8] = image->len;
  image->data[12] = sizeof json - 1;

  for (guint i = 0; i < 4; i++)
    {
      if (i == 2)
        memset (image->data + 12, 0xff, 4);
      if (i == 3)
        image->data[4] = 1;
      g_autoptr(GBytes) bytes = g_bytes_new (image->data, i == 1 ? 4 : image->len);
      g_autoptr(GError) error = NULL;
      g_autoptr(GthreeLoader) loader = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
      if (i == 0)
        {
          g_assert_no_error (error);
          g_assert_nonnull (loader);
          g_assert_cmpint (gthree_loader_get_default_scene_index (loader), ==, -1);
        }
      else
        {
          g_assert_null (loader);
          g_assert_error (error, GTHREE_LOADER_ERROR,
                          (int) (i == 3 ? GTHREE_LOADER_ERROR_UNSUPPORTED_VERSION
                                        : GTHREE_LOADER_ERROR_INVALID_GLB));
        }
    }
}

static JsonParser *
texture_fixture (const char *materials_json)
{
  JsonParser *parser = load_fixture ();
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  g_autoptr(GdkPixbuf) image = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 2, 2);
  g_autofree char *png = NULL;
  gsize size;
  g_autoptr(GError) error = NULL;
  gdk_pixbuf_fill (image, 0x808080ff);
  g_assert_true (gdk_pixbuf_save_to_buffer (image, &png, &size, "png", &error, NULL));
  g_assert_no_error (error);
  g_autofree char *encoded = g_base64_encode ((guchar *) png, size);
  g_autofree char *uri = g_strconcat ("data:image/png;base64,", encoded, NULL);
  JsonArray *images = json_array_new ();
  JsonObject *image_json = json_object_new ();
  json_object_set_string_member (image_json, "uri", uri);
  json_array_add_object_element (images, image_json);
  json_object_set_array_member (root, "images", images);
  JsonArray *textures = json_array_new ();
  JsonObject *texture = json_object_new ();
  json_object_set_int_member (texture, "source", 0);
  json_array_add_object_element (textures, texture);
  json_object_set_array_member (root, "textures", textures);
  g_autoptr(JsonParser) materials_parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (materials_parser, materials_json, -1, &error));
  g_assert_no_error (error);
  JsonArray *materials = json_node_dup_array (json_parser_get_root (materials_parser));
  json_object_set_array_member (root, "materials", materials);
  JsonObject *mesh =
      json_array_get_object_element (json_object_get_array_member (root, "meshes"), 0);
  JsonArray *primitives = json_object_get_array_member (mesh, "primitives");
  g_autofree char *primitive = json_to_string (json_array_get_element (primitives, 0), FALSE);
  for (guint i = 0; i < json_array_get_length (materials); i++)
    {
      JsonNode *copy = json_from_string (primitive, &error);
      g_assert_no_error (error);
      json_object_set_int_member (json_node_get_object (copy), "material", i);
      if (i == 0)
        json_array_remove_element (primitives, 0);
      json_array_add_element (primitives, copy);
    }
  return parser;
}

static GthreeMeshStandardMaterial *
named_material (GthreeLoader *loader, const char *name)
{
  for (int i = 0; i < gthree_loader_get_n_materials (loader); i++)
    {
      GthreeMaterial *material = gthree_loader_get_material (loader, i);
      if (g_strcmp0 (gthree_material_get_name (material), name) == 0)
        return GTHREE_MESH_STANDARD_MATERIAL (material);
    }
  g_assert_not_reached ();
}

static void
animated_texture_transform (void)
{
  const char *materials =
      "[{\"name\":\"animated\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,"
      "\"extensions\":{\"KHR_texture_transform\":{\"rotation\":0}}}}},"
      "{\"name\":\"static\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,"
      "\"extensions\":{\"KHR_texture_transform\":{\"rotation\":0}}}}}]";
  g_autoptr(JsonParser) parser = texture_fixture (materials);
  add_pointer_channel (
      json_node_get_object (json_parser_get_root (parser)),
      "/materials/0/pbrMetallicRoughness/baseColorTexture/extensions/KHR_texture_transform/rotation",
      0);

  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeMeshStandardMaterial *animated_material = named_material (loader, "animated");
  GthreeMeshStandardMaterial *static_material = named_material (loader, "static");
  GthreeTexture *animated_texture = gthree_mesh_standard_material_get_map (animated_material);
  GthreeTexture *static_texture = gthree_mesh_standard_material_get_map (static_material);
  g_assert_true (animated_texture != static_texture);
  GthreeObject *scene = GTHREE_OBJECT (gthree_loader_get_scene (loader, 0));
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (scene);
  GthreeAnimationAction *action =
      gthree_animation_mixer_clip_action (mixer, gthree_loader_get_animation (loader, 0), NULL);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_cmpfloat (gthree_texture_get_rotation (animated_texture), ==, 0.5f);
  g_assert_cmpfloat (gthree_texture_get_rotation (static_texture), ==, 0);
  gthree_animation_action_stop (action);
  g_assert_cmpfloat (gthree_texture_get_rotation (animated_texture), ==, 0);
}

static void
webp_texture (void)
{
  const char *materials =
      "[{\"name\":\"webp\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}]";
  g_autoptr(JsonParser) parser = texture_fixture (materials);
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonArray *used = json_array_new ();
  json_array_add_string_element (used, "EXT_texture_webp");
  json_object_set_array_member (root, "extensionsUsed", used);

  JsonObject *webp_image = json_object_new ();
  json_object_set_string_member (
      webp_image, "uri", "data:image/webp;base64,UklGRhwAAABXRUJQVlA4TA8AAAAvAAAAEAcQ/Y8CBiKi/wEA");
  json_array_add_object_element (json_object_get_array_member (root, "images"), webp_image);

  JsonObject *texture =
      json_array_get_object_element (json_object_get_array_member (root, "textures"), 0);
  JsonObject *extensions = json_object_new ();
  JsonObject *webp = json_object_new ();
  json_object_set_int_member (webp, "source", 1);
  json_object_set_object_member (extensions, "EXT_texture_webp", webp);
  json_object_set_object_member (texture, "extensions", extensions);

  GdkPixbufFormat *format = NULL;
  g_autoptr(GSList) formats = gdk_pixbuf_get_formats ();
  for (GSList *l = formats; l; l = l->next)
    {
      g_auto (GStrv) types = gdk_pixbuf_format_get_mime_types (l->data);
      if (!gdk_pixbuf_format_is_disabled (l->data) &&
          g_strv_contains ((const char *const *) types, "image/webp"))
        {
          format = l->data;
          break;
        }
    }

  g_autoptr(GthreeLoaderOptions) core = gthree_loader_options_new ();
  gthree_loader_options_set_ignore_optional_extensions (core, TRUE);
  if (format)
    {
      g_autoptr(GthreeLoader) optional = parse_fixture (parser);
      GthreeTexture *map =
          gthree_mesh_standard_material_get_map (named_material (optional, "webp"));
      g_assert_cmpint (gthree_texture_get_width (map), ==, 1);
      g_assert_cmpint (gthree_texture_get_memory_format (map), ==, GTHREE_MEMORY_FORMAT_R8G8B8A8);

      json_object_set_array_member (root, "extensionsRequired", json_array_ref (used));
      json_object_remove_member (texture, "source");
      g_autoptr(GthreeLoader) required = parse_fixture_with_options (parser, core);
      map = gthree_mesh_standard_material_get_map (named_material (required, "webp"));
      g_assert_cmpint (gthree_texture_get_width (map), ==, 1);
      json_object_remove_member (root, "extensionsRequired");
      json_object_set_int_member (texture, "source", 0);
    }

  json_object_set_string_member (webp_image, "uri", "unused-alternative.webp");
  g_autoptr(GthreeLoader) ignored = parse_fixture_with_options (parser, core);
  GthreeTexture *map = gthree_mesh_standard_material_get_map (named_material (ignored, "webp"));
  g_assert_cmpint (gthree_texture_get_width (map), ==, 2);

  if (format)
    gdk_pixbuf_format_set_disabled (format, TRUE);
  g_autoptr(GthreeLoader) fallback = parse_fixture (parser);
  map = gthree_mesh_standard_material_get_map (named_material (fallback, "webp"));
  g_assert_cmpint (gthree_texture_get_width (map), ==, 2);

  json_object_set_array_member (root, "extensionsRequired", json_array_ref (used));
  g_autofree char *json = json_to_string (json_parser_get_root (parser), FALSE);
  g_autoptr(GBytes) bytes = g_bytes_new (json, strlen (json));
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLoader) unsupported = gthree_loader_parse_gltf (bytes, NULL, NULL, &error);
  if (format)
    gdk_pixbuf_format_set_disabled (format, FALSE);
  g_assert_null (unsupported);
  g_assert_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_EXTENSION);
}

static void
texture_names (void)
{
  const char *materials =
      "[{\"name\":\"material\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}]";
  g_autoptr(JsonParser) parser = texture_fixture (materials);
  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonObject *texture =
      json_array_get_object_element (json_object_get_array_member (root, "textures"), 0);
  JsonObject *image =
      json_array_get_object_element (json_object_get_array_member (root, "images"), 0);
  g_autoptr(GFile) file = g_file_new_for_path (SRCDIR "/textures/checkerboard.png");
  g_autofree char *uri = g_file_get_uri (file);
  const struct {
    const char *texture_name;
    const char *image_name;
    const char *uri;
    const char *expected;
  } cases[] = {
    { "", "", NULL, "textures[0]" },
    { "", "Albedo image", NULL, "Albedo image" },
    { "Albedo texture", "Albedo image", NULL, "Albedo texture" },
    { "", "", uri, "checkerboard.png" },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      json_object_set_string_member (texture, "name", cases[i].texture_name);
      json_object_set_string_member (image, "name", cases[i].image_name);
      if (cases[i].uri)
        json_object_set_string_member (image, "uri", cases[i].uri);
      g_autoptr(GthreeLoader) loader = parse_fixture (parser);
      GthreeMeshStandardMaterial *material = named_material (loader, "material");
      GthreeTexture *map = gthree_mesh_standard_material_get_map (material);
      g_assert_cmpstr (gthree_texture_get_name (map), ==, cases[i].expected);
    }
}

static void
texture_variants (void)
{
  const char *materials =
      "[{\"name\":\"first\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0},"
      "\"metallicRoughnessTexture\":{\"index\":0}},\"normalTexture\":{\"index\":0,\"texCoord\":1},"
      "\"occlusionTexture\":{\"index\":0},\"emissiveTexture\":{\"index\":0}},"
      "{\"name\":\"second\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,"
      "\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0.25,0.5],\"scale\":[2,3]}}}}},"
      "{\"name\":\"third\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}]";
  g_autoptr(JsonParser) parser = texture_fixture (materials);
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeMeshStandardMaterial *first = named_material (loader, "first");
  GthreeTexture *color = gthree_mesh_standard_material_get_map (first);
  GthreeTexture *data = gthree_mesh_standard_material_get_roughness_map (first);
  GthreeTexture *normal = gthree_mesh_standard_material_get_normal_map (first);
  GthreeTexture *transformed =
      gthree_mesh_standard_material_get_map (named_material (loader, "second"));
  g_assert_true (color != data && data != normal && color != transformed);
  g_assert_true (color == gthree_mesh_standard_material_get_emissive_map (first));
  g_assert_true (data == gthree_mesh_standard_material_get_metalness_map (first));
  g_assert_true (data == gthree_mesh_standard_material_get_ao_map (first));
  g_assert_true (color == gthree_mesh_standard_material_get_map (named_material (loader, "third")));
  g_assert_cmpint (gthree_texture_get_encoding (color), ==, GTHREE_ENCODING_FORMAT_SRGB);
  g_assert_cmpint (gthree_texture_get_encoding (data), ==, GTHREE_ENCODING_FORMAT_LINEAR);
  g_assert_cmpint (gthree_texture_get_channel (normal), ==, 1);
  g_assert_cmpint (gthree_texture_get_channel (data), ==, 0);
  g_assert_cmpfloat (graphene_vec2_get_x (gthree_texture_get_offset (color)), ==, 0);
  g_assert_cmpfloat (graphene_vec2_get_x (gthree_texture_get_repeat (color)), ==, 1);
  g_assert_cmpfloat (graphene_vec2_get_x (gthree_texture_get_offset (transformed)), ==, 0.25);
  g_assert_cmpfloat (graphene_vec2_get_y (gthree_texture_get_repeat (transformed)), ==, 3);
  g_assert_cmpint (gthree_texture_get_wrap_s (transformed), ==, GTHREE_WRAPPING_REPEAT);
  g_assert_cmpint (gthree_texture_get_width (transformed), ==, 2);
}

static void
texture_transform (void)
{
  const char *materials =
      "[{\"name\":\"rotated\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,\"texCoord\":2,"
      "\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0.5,0.8],\"scale\":[2,3],\"rotation\":1.5707963267948966,\"texCoord\":1}}}}},"
      "{\"name\":\"scaled\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,\"texCoord\":1,"
      "\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0.5,0.8],\"scale\":[2,3]}}}}},"
      "{\"name\":\"override\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,\"texCoord\":1,"
      "\"extensions\":{\"KHR_texture_transform\":{\"texCoord\":0}}}}},"
      "{\"name\":\"default\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}]";
  g_autoptr(JsonParser) parser = texture_fixture (materials);
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeTexture *rotated =
      gthree_mesh_standard_material_get_map (named_material (loader, "rotated"));
  GthreeTexture *scaled = gthree_mesh_standard_material_get_map (named_material (loader, "scaled"));
  GthreeTexture *override =
      gthree_mesh_standard_material_get_map (named_material (loader, "override"));
  GthreeTexture *plain = gthree_mesh_standard_material_get_map (named_material (loader, "default"));
  g_assert_true (rotated != scaled);
  g_assert_true (override == plain);
  g_assert_cmpint (gthree_texture_get_channel (rotated), ==, 1);
  g_assert_cmpfloat_with_epsilon (gthree_texture_get_rotation (rotated), G_PI_2, 0.000001);
  graphene_matrix_t matrix;
  graphene_vec3_t uv, transformed;
  graphene_vec3_init (&uv, 0.2, 0.1, 1);
  gthree_texture_get_uv_transform (rotated, &matrix);
  graphene_matrix_transform_vec3 (&matrix, &uv, &transformed);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&transformed), 0.8, 0.000001);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_y (&transformed), 0.4, 0.000001);
  gthree_texture_get_uv_transform (plain, &matrix);
  graphene_matrix_transform_vec3 (&matrix, &uv, &transformed);
  g_assert_true (graphene_vec3_near (&uv, &transformed, 0.000001));
  g_autoptr(GthreeTexture) copy = gthree_texture_new_empty (2, 2, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_copy_settings (copy, rotated);
  g_assert_cmpfloat (gthree_texture_get_rotation (copy), ==, gthree_texture_get_rotation (rotated));
}

static void
hdr_decode (void)
{
  static const char legacy[] = "#?RGBE\r\nFORMAT=32-bit_rle_rgbe\r\n\r\n-X 3 +Y 2\r\n"
                               "\200\000\000\202\001\001\001\001"
                               "\000\200\000\200\000\000\200\200"
                               "\000\000\000\000\001\001\001\001";
  g_autoptr(GBytes) bytes = g_bytes_new_static (legacy, sizeof legacy - 1);
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeTexture) texture = gthree_loader_parse_hdr (bytes, &error);
  g_assert_no_error (error);
  g_assert_nonnull (texture);
  g_assert_cmpint (gthree_texture_get_width (texture), ==, 3);
  g_assert_cmpint (gthree_texture_get_height (texture), ==, 2);
  g_assert_cmpint (gthree_texture_get_memory_format (texture), ==,
                   GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  g_assert_cmpint (gthree_texture_get_encoding (texture), ==, GTHREE_ENCODING_FORMAT_LINEAR);
  g_assert_cmpint (gthree_texture_get_mapping (texture), ==, GTHREE_MAPPING_UV);
  g_assert_cmpint (gthree_texture_get_min_filter (texture), ==, GTHREE_FILTER_LINEAR);
  g_assert_false (gthree_texture_get_generate_mipmaps (texture));
}

static void
hdr_invalid (void)
{
  static const char header[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 8\n";
  static const guint8 invalid[][8] = {
    { 2, 2, 0, 7, 136, 128, 136, 0 }, { 2, 2, 0, 8, 137, 128, 136, 0 },
    { 2, 2, 0, 8, 8, 128, 128, 128 }, { 2, 2, 0, 8, 136, 128, 136, 0 },
    { 1, 1, 1, 8, 0, 0, 0, 0 },
  };
  for (guint i = 0; i < G_N_ELEMENTS (invalid); i++)
    {
      g_autoptr(GByteArray) image = g_byte_array_new ();
      g_byte_array_append (image, (const guint8 *) header, sizeof header - 1);
      g_byte_array_append (image, invalid[i], sizeof invalid[i]);
      g_autoptr(GBytes) bytes = g_byte_array_free_to_bytes (g_steal_pointer (&image));
      g_autoptr(GError) error = NULL;
      g_autoptr(GthreeTexture) texture = gthree_loader_parse_hdr (bytes, &error);
      g_assert_null (texture);
      g_assert_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL);
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/loader/shared-scene-roots", shared_scene_roots);
  g_test_add_func ("/loader/default-materials", default_materials);
  g_test_add_func ("/loader/unlit-material", unlit_material);
  g_test_add_func ("/loader/emissive-strength", emissive_strength);
  g_test_add_func ("/loader/punctual-lights", punctual_lights);
  g_test_add_func ("/loader/quantized-mesh", quantized_mesh);
  g_test_add_func ("/loader/interleaved-slice", interleaved_slice);
  g_test_add_func ("/loader/animated-morph-cube", animated_morph_cube);
  g_test_add_func ("/loader/primitive-modes", primitive_modes);
  g_test_add_func ("/loader/camera-projections", camera_projections);
  g_test_add_func ("/loader/zero-ior", zero_ior);
  g_test_add_func ("/loader/extension-options", extension_options);
  g_test_add_func ("/loader/optional-animation-pointer", optional_animation_pointer);
  g_test_add_func ("/loader/animation-pointer/custom", custom_animation_pointer);
  g_test_add_func ("/loader/animation-pointer/scene-targets", scene_animation_pointers);
  g_test_add_func ("/loader/animation-pointer/texture-transform", animated_texture_transform);
  g_test_add_data_func ("/loader/animation-pointer/base-color-linear", GINT_TO_POINTER (FALSE),
                        animated_base_color);
  g_test_add_data_func ("/loader/animation-pointer/base-color-cubic", GINT_TO_POINTER (TRUE),
                        animated_base_color);
  g_test_add_data_func ("/loader/sparse/uint8", GINT_TO_POINTER (5121), sparse_accessor);
  g_test_add_data_func ("/loader/sparse/uint16", GINT_TO_POINTER (5123), sparse_accessor);
  g_test_add_data_func ("/loader/sparse/uint32", GINT_TO_POINTER (5125), sparse_accessor);
  g_test_add_func ("/loader/cubic-spline", gltf_cubic_spline);
  g_test_add_func ("/loader/repeated-animation-times", gltf_repeated_animation_times);
  g_test_add_func ("/loader/morph-tangents-and-weights", gltf_morph_tangents_and_weights);
  g_test_add_func ("/loader/external-resource-uris", external_resource_uris);
  g_test_add_func ("/loader/gltf-errors", gltf_errors);
  g_test_add_func ("/loader/glb-chunks", glb_chunks);
  g_test_add_func ("/loader/texture-variants", texture_variants);
  g_test_add_func ("/loader/texture-names", texture_names);
  g_test_add_func ("/loader/webp-texture", webp_texture);
  g_test_add_func ("/loader/texture-transform", texture_transform);
  g_test_add_func ("/loader/morph-geometry-json", morph_geometry_json);
  g_test_add_func ("/loader/hdr/decode", hdr_decode);
  g_test_add_func ("/loader/hdr/invalid", hdr_invalid);
  g_test_add_data_func ("/loader/morph-hierarchy", GINT_TO_POINTER (FALSE), morph_hierarchy);
  g_test_add_data_func ("/loader/morph-hierarchy-multiple-primitives", GINT_TO_POINTER (TRUE),
                        morph_hierarchy);
  return g_test_run ();
}
