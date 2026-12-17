#include <stdlib.h>
#include <gtk/gtk.h>

#include <epoxy/gl.h>

#include "config.h"
#include <gthree/gthree.h>
#include "utils.h"
#include "orbitcontrols.h"

static GPtrArray *env_maps;
static GPtrArray *model_paths;
static GtkWidget *window;
static GtkWidget *models_combo;
static GtkWidget *animations_combo;
static GtkWidget *morph_scale;

static int current_env_map;
static int current_model;
static float aspect = 1.0;
static GthreeToneMapping tone_mapping = GTHREE_TONE_MAPPING_ACES_FILMIC;

static GthreeOrbitControls *orbit;
static gboolean auto_rotate;
static gboolean fade_animations;

static GthreeScene *scene;
static GthreeAnimationMixer *mixer;
static GthreeAnimationAction *active_action;
static GthreeLoader *loader;
static float scene_radius;
static graphene_point3d_t scene_center;

static GthreePerspectiveCamera *camera;

enum {
  COL_NAME,
  COL_TYPE,
  COL_OBJECT,
  N_COLUMNS
};

static GtkTreeStore *tree_store;
static GtkWidget *tree_view;
static GthreeOutlinePass *outline_pass;

// Temporary Work around bug in graphene (not addin in min to center)
static graphene_sphere_t *
box_get_bounding_sphere (const graphene_box_t *box, graphene_sphere_t *sphere)
{
  graphene_vec3_t size;
  graphene_vec3_t center;
  float radius;
  graphene_point3d_t min;

  graphene_box_get_size (box, &size);
  radius = graphene_vec3_length (&size) * 0.5f;

  graphene_vec3_scale (&size, 0.5f, &center);

  graphene_box_get_min (box, &min);
  min.x += graphene_vec3_get_x (&center);
  min.y += graphene_vec3_get_y (&center);
  min.z += graphene_vec3_get_z (&center);

  return graphene_sphere_init (sphere, &min, radius);
}

static void
destroy_window (GtkWidget *widget)
{
#ifdef USE_GTK4
  gtk_window_destroy (GTK_WINDOW (widget));
#else
  gtk_widget_destroy (widget);
#endif
}

static GtkWidget *
show_error (const char *message, const GError *error)
{
  GtkWidget *dialog = gtk_message_dialog_new (GTK_WINDOW (window),
                                              GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                              GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
                                              "%s", message);
  gtk_message_dialog_format_secondary_text (GTK_MESSAGE_DIALOG (dialog), "%s", error->message);
  g_signal_connect_swapped (dialog, "response", G_CALLBACK (destroy_window), dialog);
  gtk_window_present (GTK_WINDOW (dialog));
  return dialog;
}

static GthreeLoader *
load_scene (const char *path, GError **error)
{
  if (g_str_has_prefix (path, "/") || g_str_has_prefix (path, "file://"))
    {
      g_autoptr(GFile) file = g_file_new_for_commandline_arg (path);
      g_autoptr(GFile) parent = g_file_get_parent (file);
      g_autoptr(GBytes) bytes = g_file_load_bytes (file, NULL, NULL, error);
      if (bytes == NULL)
        return NULL;

      return gthree_loader_parse_gltf (bytes, parent, NULL, error);
    }

  return examples_load_gltl (path, error);
}

static void
get_scene_size (void)
{
  graphene_box_t bounding_box;
  graphene_sphere_t bounding_sphere;

  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), TRUE);

  gthree_object_get_mesh_extents (GTHREE_OBJECT (scene), &bounding_box);

  box_get_bounding_sphere (&bounding_box, &bounding_sphere);

  graphene_sphere_get_center (&bounding_sphere, &scene_center);
  scene_radius = graphene_sphere_get_radius (&bounding_sphere);
}

static void
add_camera (GthreeArea *area)
{
  graphene_vec3_t target;

  /* Generate default camera */
  camera = gthree_perspective_camera_new (37, aspect, scene_radius / 1000, scene_radius * 1000);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (camera));

  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), scene_center.x, scene_center.y,
                                  scene_center.z + scene_radius * 3);

  orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), GTK_WIDGET (area));
  graphene_vec3_init (&target, scene_center.x, scene_center.y, scene_center.z);
  gthree_orbit_controls_set_target (orbit, &target);
  gthree_orbit_controls_update (orbit);
  gthree_orbit_controls_set_auto_rotate (orbit, auto_rotate);
}

static void
apply_env_map (void)
{
  GthreeTexture *texture = g_ptr_array_index (env_maps, current_env_map);

  gthree_scene_set_background_texture (scene, texture);
  gthree_scene_set_environment (scene, texture);
}

static const char *
get_object_type_name (GthreeObject *object)
{
  const char *name = G_OBJECT_TYPE_NAME (object);
  if (g_str_has_prefix (name, "Gthree"))
    return name + 6;
  return name;
}

static void
populate_tree_recursive (GthreeObject *object, GtkTreeIter *parent)
{
  GtkTreeIter iter;
  GthreeObjectIter obj_iter;
  GthreeObject *child;
  const char *name = gthree_object_get_name (object);
  const char *type = get_object_type_name (object);

  gtk_tree_store_append (tree_store, &iter, parent);
  gtk_tree_store_set (tree_store, &iter, COL_NAME, name && *name ? name : type, COL_TYPE, type,
                      COL_OBJECT, object, -1);

  gthree_object_iter_init (&obj_iter, object);
  while (gthree_object_iter_next (&obj_iter, &child))
    populate_tree_recursive (child, &iter);
}

static void
populate_tree (void)
{
  gtk_tree_store_clear (tree_store);
  if (scene)
    populate_tree_recursive (GTHREE_OBJECT (scene), NULL);
  gtk_tree_view_expand_all (GTK_TREE_VIEW (tree_view));
  gtk_tree_selection_unselect_all (gtk_tree_view_get_selection (GTK_TREE_VIEW (tree_view)));
}

static void
tree_selection_changed (GtkTreeSelection *selection, gpointer user_data)
{
  GtkTreeModel *model;
  GtkTreeIter iter;
  GthreeObject *object = NULL;

  if (!outline_pass)
    return;

  if (gtk_tree_selection_get_selected (selection, &model, &iter))
    gtk_tree_model_get (model, &iter, COL_OBJECT, &object, -1);

  gthree_outline_pass_clear_selection (outline_pass);
  if (object)
    gthree_outline_pass_add_selected_object (outline_pass, object);
  gthree_pass_set_enabled (GTHREE_PASS (outline_pass), object != NULL);
}

static gboolean
find_object_in_tree (GtkTreeModel *model,
                     GtkTreeIter *result,
                     GtkTreeIter *parent,
                     GthreeObject *target)
{
  GtkTreeIter iter;

  if (!gtk_tree_model_iter_children (model, &iter, parent))
    return FALSE;

  do
    {
      GthreeObject *obj;
      gtk_tree_model_get (model, &iter, COL_OBJECT, &obj, -1);
      if (obj == target)
        {
          *result = iter;
          return TRUE;
        }
      if (find_object_in_tree (model, result, &iter, target))
        return TRUE;
  } while (gtk_tree_model_iter_next (model, &iter));

  return FALSE;
}

static gboolean
select_object_in_tree (GthreeObject *target)
{
  GtkTreeIter iter;
  GtkTreeModel *model = GTK_TREE_MODEL (tree_store);
  GtkTreeSelection *selection;
  GtkTreePath *path;

  if (!find_object_in_tree (model, &iter, NULL, target))
    return FALSE;

  selection = gtk_tree_view_get_selection (GTK_TREE_VIEW (tree_view));
  path = gtk_tree_model_get_path (model, &iter);
  gtk_tree_view_expand_to_path (GTK_TREE_VIEW (tree_view), path);
  gtk_tree_selection_select_iter (selection, &iter);
  gtk_tree_view_scroll_to_cell (GTK_TREE_VIEW (tree_view), path, NULL, FALSE, 0, 0);
  gtk_tree_path_free (path);
  return TRUE;
}

#ifdef USE_GTK4
static void
area_click_pressed (GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data)
{
  GdkModifierType state;
  GtkWidget *widget;
  float ndc_x, ndc_y;
  g_autoptr(GthreeRaycaster) raycaster = NULL;
  g_autoptr(GPtrArray) intersections = NULL;
  guint i;

  state = gtk_event_controller_get_current_event_state (GTK_EVENT_CONTROLLER (gesture));
  if (!(state & GDK_CONTROL_MASK))
    return;

  widget = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));
  ndc_x = ((float) x / gtk_widget_get_width (widget)) * 2 - 1;
  ndc_y = -((float) y / gtk_widget_get_height (widget)) * 2 + 1;

  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), TRUE);

  raycaster = gthree_raycaster_new ();
  gthree_raycaster_set_from_camera (raycaster, GTHREE_CAMERA (camera), ndc_x, ndc_y);
  intersections = gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (scene), TRUE, NULL);

  for (i = 0; i < intersections->len; i++)
    {
      GthreeRayIntersection *hit = g_ptr_array_index (intersections, i);
      if (!select_object_in_tree (hit->object))
        continue;
      gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
      return;
    }

  gtk_tree_selection_unselect_all (gtk_tree_view_get_selection (GTK_TREE_VIEW (tree_view)));
  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}
#else
static gboolean
area_button_press (GtkWidget *widget, GdkEventButton *event, gpointer user_data)
{
  float ndc_x, ndc_y;
  g_autoptr(GthreeRaycaster) raycaster = NULL;
  g_autoptr(GPtrArray) intersections = NULL;
  guint i;

  if (event->button != 1 || !(event->state & GDK_CONTROL_MASK))
    return FALSE;

  ndc_x = ((float) event->x / gtk_widget_get_width (widget)) * 2 - 1;
  ndc_y = -((float) event->y / gtk_widget_get_height (widget)) * 2 + 1;

  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), TRUE);

  raycaster = gthree_raycaster_new ();
  gthree_raycaster_set_from_camera (raycaster, GTHREE_CAMERA (camera), ndc_x, ndc_y);
  intersections = gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (scene), TRUE, NULL);

  for (i = 0; i < intersections->len; i++)
    {
      GthreeRayIntersection *hit = g_ptr_array_index (intersections, i);
      if (!select_object_in_tree (hit->object))
        continue;
      return TRUE;
    }

  gtk_tree_selection_unselect_all (gtk_tree_view_get_selection (GTK_TREE_VIEW (tree_view)));
  return TRUE;
}
#endif

static gboolean
tick (GtkWidget *widget, GdkFrameClock *frame_clock, gpointer user_data)
{
  static gint64 last_frame_time_i = 0;
  gint64 frame_time_i;

  frame_time_i = gdk_frame_clock_get_frame_time (frame_clock);
  if (last_frame_time_i != 0)
    {
      float delta_time_sec = (frame_time_i - last_frame_time_i) / (float) G_USEC_PER_SEC;
      gthree_animation_mixer_update (mixer, delta_time_sec);
    }
  last_frame_time_i = frame_time_i;

  gtk_widget_queue_draw (widget);

  return G_SOURCE_CONTINUE;
}

static void
resize_area (GthreeArea *area, gint width, gint height)
{
  aspect = (float) MAX (1, width) / MAX (1, height);
  gthree_perspective_camera_set_aspect (GTHREE_PERSPECTIVE_CAMERA (camera), aspect);
}

static void
renderer_changed (GthreeArea *area)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (area);
  if (!renderer)
    return;

  gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
  gthree_renderer_set_tone_mapping (renderer, tone_mapping);
  g_autoptr(GPtrArray) effects = g_ptr_array_new ();
  if (outline_pass)
    g_ptr_array_add (effects, outline_pass);
  gthree_renderer_set_effects (renderer, effects);
}

static gboolean
update_scene (GthreeArea *area, int model, GError **error)
{
  const char *path = g_ptr_array_index (model_paths, model);
  g_autoptr(GthreeLoader) new_loader = load_scene (path, error);
  int i;

  if (new_loader == NULL)
    return FALSE;

  if (gthree_loader_get_n_scenes (new_loader) == 0)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "The model contains no scenes");
      return FALSE;
    }

  active_action = NULL;
  g_clear_object (&outline_pass);
  g_clear_object (&mixer);
  g_clear_object (&scene);
  g_clear_object (&loader);
  g_clear_object (&orbit);

  loader = g_steal_pointer (&new_loader);
  scene = g_object_ref (gthree_loader_get_scene (loader, 0));
  current_model = model;
  get_scene_size ();
  populate_tree ();
  add_camera (area);
  apply_env_map ();

  outline_pass = GTHREE_OUTLINE_PASS (gthree_outline_pass_new (scene, GTHREE_CAMERA (camera)));
  gthree_outline_pass_set_visible_edge_color (outline_pass, orange ());
  gthree_pass_set_enabled (GTHREE_PASS (outline_pass), FALSE);

  mixer = gthree_animation_mixer_new (GTHREE_OBJECT (scene));

  int n_animations = gthree_loader_get_n_animations (loader);
  gtk_combo_box_text_remove_all (GTK_COMBO_BOX_TEXT (animations_combo));
  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (animations_combo), "No animation");

  for (i = 0; i < n_animations; i++)
    {
      GthreeAnimationClip *clip = gthree_loader_get_animation (loader, i);
      gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (animations_combo),
                                      gthree_animation_clip_get_name (clip));
    }

  gthree_area_set_scene (area, scene);
  gthree_area_set_camera (area, GTHREE_CAMERA (camera));
  renderer_changed (area);
  gtk_combo_box_set_active (GTK_COMBO_BOX (animations_combo), n_animations > 0 ? 1 : 0);
  return TRUE;
}

static void
animations_combo_changed (GtkComboBox *combo)
{
  int index = gtk_combo_box_get_active (combo);
  GthreeAnimationClip *clip;
  float fade_time = 0.4;

  if (index <= 0)
    {
      // No animation
      clip = NULL;
    }
  else
    clip = gthree_loader_get_animation (loader, index - 1);

  if (active_action != NULL && !fade_animations)
    gthree_animation_action_set_enabled (active_action, FALSE);

  if (clip != NULL)
    {
      GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);

      gthree_animation_action_set_loop_mode (action, GTHREE_LOOP_MODE_REPEAT, -1);
      gthree_animation_action_set_enabled (action, TRUE);

      if (fade_animations)
        {
          if (active_action)
            gthree_animation_action_cross_fade_to (active_action, action, fade_time, FALSE);
          else
            gthree_animation_action_fade_in (action, fade_time);
        }

      gthree_animation_action_play (action);

      active_action = action;
    }
  else if (active_action != NULL)
    {
      if (fade_animations)
        gthree_animation_action_fade_out (active_action, fade_time);
      active_action = NULL;
    }
}

static void
fade_animations_toggled (GtkWidget *toggle_button)
{
#ifdef USE_GTK4
  fade_animations = gtk_check_button_get_active (GTK_CHECK_BUTTON (toggle_button));
#else
  fade_animations = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (toggle_button));
#endif
}

static void
model_combo_changed (GtkComboBox *combo, GthreeArea *area)
{
  int model = gtk_combo_box_get_active (combo);
  g_autoptr(GError) error = NULL;

  if (model < 0 || model == current_model)
    return;

  if (!update_scene (area, model, &error))
    {
      const char *path = g_ptr_array_index (model_paths, model);
      g_autofree char *message = g_strdup_printf ("Failed to load model “%s”", path);
      gtk_combo_box_set_active (combo, current_model);
      show_error (message, error);
    }
}

static void
env_map_combo_changed (GtkComboBox *combo)
{
  current_env_map = gtk_combo_box_get_active (combo);
  apply_env_map ();
}

static void
tone_mapping_combo_changed (GtkComboBox *combo, GthreeArea *area)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (area);
  tone_mapping = (GthreeToneMapping) gtk_combo_box_get_active (combo);
  if (renderer)
    gthree_renderer_set_tone_mapping (renderer, tone_mapping);
}

static void
auto_rotate_toggled (GtkWidget *toggle_button)
{
#ifdef USE_GTK4
  auto_rotate = gtk_check_button_get_active (GTK_CHECK_BUTTON (toggle_button));
#else
  auto_rotate = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (toggle_button));
#endif
  gthree_orbit_controls_set_auto_rotate (orbit, auto_rotate);
}

static void
add_custom_model (const char *url)
{
  g_autoptr(GFile) file = g_file_new_for_commandline_arg (url);
  g_autofree char *basename = g_path_get_basename (url);
  int index;

  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (models_combo), basename);
  index = model_paths->len;
  g_ptr_array_add (model_paths, g_file_get_uri (file));

  gtk_combo_box_set_active (GTK_COMBO_BOX (models_combo), index);
}

static void
open_response_cb (GtkNativeDialog *dialog, gint response_id, gpointer user_data)
{
  GtkFileChooserNative *native = user_data;
  GFile *file;
  g_autofree char *uri = NULL;

  if (response_id == GTK_RESPONSE_ACCEPT)
    {
      file = gtk_file_chooser_get_file (GTK_FILE_CHOOSER (native));
      uri = g_file_get_uri (file);
      add_custom_model (uri);
    }

  gtk_native_dialog_destroy (GTK_NATIVE_DIALOG (native));
  g_object_unref (native);
}

static void
open_model (GtkButton *button)
{
  GtkFileChooserNative *native;

  native = gtk_file_chooser_native_new ("Open GLTF model", NULL, GTK_FILE_CHOOSER_ACTION_OPEN,
                                        "_Open", "_Cancel");
  g_signal_connect (native, "response", G_CALLBACK (open_response_cb), native);
  gtk_native_dialog_show (GTK_NATIVE_DIALOG (native));
}

static void
morph_scale_changed (GtkRange *range)
{
  g_autoptr(GList) meshes = gthree_object_find_by_type (GTHREE_OBJECT (scene), GTHREE_TYPE_MESH);
  gdouble v = gtk_range_get_value (range);
  GList *l;

  for (l = meshes; l != NULL; l = l->next)
    {
      GthreeMesh *mesh = l->data;
      GArray *morph_targets = gthree_mesh_get_morph_targets (mesh);
      if (morph_targets != NULL && morph_targets->len > 0)
        g_array_index (morph_targets, float, 0) = (float) v;
    }
}

int
main (int argc, char *argv[])
{
  GtkWidget *box, *hbox, *button, *area, *combo, *check, *scale, *dialog;
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = NULL;
  int i;
  struct {
    char *path;
    char *name;
  } cubes[] = {
    { "cube/Park2", "Park" },
    { "cube/Bridge2", "Bridge" },
    { "cube/SwedishRoyalCastle", "Castle" },
  };
  gboolean done = FALSE;

  struct {
    char *path;
    char *name;
  } models[] = {
    { "WaterBottle.glb", "WaterBottle" },
    { "Soldier.glb", "Soldier" },
    { "RobotExpressive.glb", "Robot" },
    { "AnimatedMorphCube.glb", "Animated Morph Cube" },
    { "ClearCoatCarPaint.glb", "Clear Coat Car Paint" },
    { "LeePerrySmith/LeePerrySmith.glb", "LeePerrySmith" },
    { "DamagedHelmet.glb", "Damaged Helmet" },
    { "LittlestTokyo.glb", "Littlest Tokyo" },
  };

  window = examples_init ("Models", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 1200, 700);

  env_maps = g_ptr_array_new_with_free_func (g_object_unref);
  for (i = 0; i < G_N_ELEMENTS (cubes); i++)
    {
      GthreeCubeTexture *cube_texture;

      cube_texture = examples_load_cube_texture (cubes[i].path, &error);
      if (cube_texture == NULL)
        goto startup_error;
      gthree_texture_set_encoding (GTHREE_TEXTURE (cube_texture), GTHREE_ENCODING_FORMAT_SRGB);

      g_ptr_array_add (env_maps, cube_texture);
    }

  bytes = g_resources_lookup_data (
      "/org/gnome/gthree-examples/textures/equirectangular/venice_sunset_1k.hdr", 0, &error);
  if (!bytes)
    goto startup_error;
  GthreeTexture *hdr = gthree_loader_parse_hdr (bytes, &error);
  if (!hdr)
    goto startup_error;
  gthree_texture_set_mapping (hdr, GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION);
  gthree_texture_set_wrap_s (hdr, GTHREE_WRAPPING_REPEAT);
  current_env_map = env_maps->len;
  g_ptr_array_add (env_maps, hdr);

  {
    GtkWidget *paned, *scrolled;
    GtkCellRenderer *cell;
    GtkTreeViewColumn *column;
    GtkTreeSelection *selection;

    paned = gtk_paned_new (GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_hexpand (paned, TRUE);
    gtk_widget_set_vexpand (paned, TRUE);
    gtk_box_append (GTK_BOX (box), paned);

    tree_store = gtk_tree_store_new (N_COLUMNS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_POINTER);
    tree_view = gtk_tree_view_new_with_model (GTK_TREE_MODEL (tree_store));
    g_object_unref (tree_store);

    cell = gtk_cell_renderer_text_new ();
    column = gtk_tree_view_column_new_with_attributes ("Name", cell, "text", COL_NAME, NULL);
    gtk_tree_view_append_column (GTK_TREE_VIEW (tree_view), column);

    cell = gtk_cell_renderer_text_new ();
    column = gtk_tree_view_column_new_with_attributes ("Type", cell, "text", COL_TYPE, NULL);
    gtk_tree_view_append_column (GTK_TREE_VIEW (tree_view), column);

#ifdef USE_GTK4
    scrolled = gtk_scrolled_window_new ();
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), tree_view);
#else
    scrolled = gtk_scrolled_window_new (NULL, NULL);
    gtk_container_add (GTK_CONTAINER (scrolled), tree_view);
#endif
    gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled), GTK_POLICY_AUTOMATIC,
                                    GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request (scrolled, 250, -1);

    area = gthree_area_new (NULL, NULL);
    g_signal_connect (area, "resize", G_CALLBACK (resize_area), NULL);
    g_signal_connect (area, "notify::renderer", G_CALLBACK (renderer_changed), NULL);

#ifdef USE_GTK4
    gtk_widget_set_focusable (area, TRUE);
    gtk_paned_set_start_child (GTK_PANED (paned), area);
    gtk_paned_set_end_child (GTK_PANED (paned), scrolled);
    gtk_paned_set_resize_end_child (GTK_PANED (paned), FALSE);
    gtk_paned_set_shrink_end_child (GTK_PANED (paned), FALSE);
#else
    gtk_widget_set_can_focus (area, TRUE);
    gtk_paned_pack1 (GTK_PANED (paned), area, TRUE, FALSE);
    gtk_paned_pack2 (GTK_PANED (paned), scrolled, FALSE, FALSE);
#endif

    selection = gtk_tree_view_get_selection (GTK_TREE_VIEW (tree_view));
    gtk_tree_selection_set_mode (selection, GTK_SELECTION_SINGLE);
    g_signal_connect (selection, "changed", G_CALLBACK (tree_selection_changed), NULL);

#ifdef USE_GTK4
    {
      GtkGesture *click = gtk_gesture_click_new ();
      g_signal_connect (click, "pressed", G_CALLBACK (area_click_pressed), NULL);
      gtk_widget_add_controller (area, GTK_EVENT_CONTROLLER (click));
    }
#else
    g_signal_connect (area, "button-press-event", G_CALLBACK (area_button_press), NULL);
#endif
  }
  /* Need a tick for the animations */
  gtk_widget_add_tick_callback (GTK_WIDGET (area), tick, area, NULL);

  hbox = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, FALSE);
  gtk_box_set_spacing (GTK_BOX (hbox), 6);
  gtk_box_append (GTK_BOX (box), hbox);

  model_paths = g_ptr_array_new_with_free_func (g_free);
  combo = gtk_combo_box_text_new ();
  for (i = 0; i < G_N_ELEMENTS (models); i++)
    {
      gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), models[i].name);
      g_ptr_array_add (model_paths, g_strdup (models[i].path));
    }
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), current_model);
  models_combo = combo;

  g_signal_connect (combo, "changed", G_CALLBACK (model_combo_changed), area);

  gtk_box_append (GTK_BOX (hbox), combo);

  button = gtk_button_new_with_label ("Open");
  gtk_box_append (GTK_BOX (hbox), button);
  g_signal_connect (button, "clicked", G_CALLBACK (open_model), NULL);

  combo = gtk_combo_box_text_new ();
  for (i = 0; i < G_N_ELEMENTS (cubes); i++)
    gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), cubes[i].name);
  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), "Venice Sunset (HDR)");
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), current_env_map);
  g_signal_connect (combo, "changed", G_CALLBACK (env_map_combo_changed), NULL);

  gtk_box_append (GTK_BOX (hbox), combo);

  combo = gtk_combo_box_text_new ();
  {
    const char *tone_mappings[] = { "No Tone Mapping", "Linear", "Reinhard", "Cineon",
                                    "ACES Filmic",     "AgX",    "Neutral" };
    for (i = 0; i < G_N_ELEMENTS (tone_mappings); i++)
      gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), tone_mappings[i]);
  }
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), tone_mapping);
  g_signal_connect (combo, "changed", G_CALLBACK (tone_mapping_combo_changed), area);
  gtk_box_append (GTK_BOX (hbox), combo);

  check = gtk_check_button_new_with_label ("Auto rotate");
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), FALSE);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), FALSE);
#endif
  gtk_box_append (GTK_BOX (hbox), check);
  g_signal_connect (check, "toggled", G_CALLBACK (auto_rotate_toggled), NULL);

  combo = gtk_combo_box_text_new ();
  animations_combo = combo;
  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), "No animation");
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), 0);
  g_signal_connect (combo, "changed", G_CALLBACK (animations_combo_changed), NULL);

  gtk_box_append (GTK_BOX (hbox), combo);

  check = gtk_check_button_new_with_label ("Fade animations");
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), FALSE);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), FALSE);
#endif
  gtk_box_append (GTK_BOX (hbox), check);
  g_signal_connect (check, "toggled", G_CALLBACK (fade_animations_toggled), NULL);

  morph_scale = scale = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, 0, 1.0, 0.01);
  gtk_widget_set_size_request (scale, 100, -1);
  gtk_box_append (GTK_BOX (hbox), scale);
  g_signal_connect (morph_scale, "value-changed", G_CALLBACK (morph_scale_changed), NULL);

  if (!update_scene (GTHREE_AREA (area), current_model, &error))
    goto startup_error;
  gtk_window_set_focus (GTK_WINDOW (window), area);
  gtk_window_present (GTK_WINDOW (window));

  for (i = 1; i < argc; i++)
    add_custom_model (argv[i]);

  while (!done)
    g_main_context_iteration (NULL, TRUE);

  return EXIT_SUCCESS;

startup_error:
  dialog = show_error ("Unable to open the model viewer", error);
  g_signal_connect_swapped (dialog, "destroy", G_CALLBACK (destroy_window), window);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  return EXIT_FAILURE;
}
