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
parse_fixture (JsonParser *parser)
{
  g_autofree char *json = json_to_string (json_parser_get_root (parser), FALSE);
  g_autoptr(GBytes) bytes = g_bytes_new (json, strlen (json));
  g_autoptr(GError) error = NULL;
  GthreeLoader *loader = gthree_loader_parse_gltf (bytes, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (loader);
  return loader;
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
zero_ior (void)
{
  g_autoptr(JsonParser) parser = load_fixture ();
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
  g_autoptr(GthreeLoader) loader = parse_fixture (parser);
  GthreeMaterial *loaded = gthree_loader_get_material (loader, 0);
  g_assert_true (GTHREE_IS_MESH_PHYSICAL_MATERIAL (loaded));
  g_assert_cmpfloat (gthree_mesh_physical_material_get_ior (GTHREE_MESH_PHYSICAL_MATERIAL (loaded)),
                     ==, 1000);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/loader/zero-ior", zero_ior);
  g_test_add_data_func ("/loader/morph-hierarchy", GINT_TO_POINTER (FALSE), morph_hierarchy);
  g_test_add_data_func ("/loader/morph-hierarchy-multiple-primitives", GINT_TO_POINTER (TRUE),
                        morph_hierarchy);
  return g_test_run ();
}
