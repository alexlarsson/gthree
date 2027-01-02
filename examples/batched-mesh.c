#include <stdlib.h>
#include <gtk/gtk.h>
#include <gthree/gthree.h>
#include "orbitcontrols.h"
#include "utils.h"

#define MAX_OBJECTS 20000

static const guint palette[] = {
  0x43d6b7, 0x68a6ff, 0xffc568, 0xff8277, 0xcb91ff, 0xb5e778, 0x59d0ee, 0xf2a6ca,
};

typedef struct {
  graphene_point3d_t position;
  float rotation[3];
  float speed[3];
  float scale;
  guint color;
  int id;
  GthreeMesh *mesh;
} Instance;

typedef struct {
  GthreeScene *scene;
  GthreeGeometry *geometries[3];
  GthreeObject *objects;
  GthreeBatchedMesh *batch;
  GthreeMeshPhongMaterial *batch_material;
  GPtrArray *materials;
  graphene_vec3_t colors[G_N_ELEMENTS (palette)];
  Instance *instances;
  int count;
  gint64 last_frame;
  GtkSpinButton *object_count;
  GtkSpinButton *animated_count;
  GtkWidget *method;
  GtkWidget *transparent;
  GtkWidget *culling;
  GtkWidget *sorting;
} Demo;

static gboolean
check_active (GtkWidget *check)
{
#ifdef USE_GTK4
  return gtk_check_button_get_active (GTK_CHECK_BUTTON (check));
#else
  return gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (check));
#endif
}

static void
set_check_active (GtkWidget *check, gboolean active)
{
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), active);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), active);
#endif
}

static void
init_instances (Instance *instances)
{
  g_autoptr(GRand) random = g_rand_new_with_seed (42);
  for (int i = 0; i < MAX_OBJECTS; i++)
    {
      Instance *instance = &instances[i];
      instance->position.x = g_rand_double_range (random, -19, 19);
      instance->position.y = g_rand_double_range (random, -15, 15);
      instance->position.z = g_rand_double_range (random, -19, 19);
      instance->scale = g_rand_double_range (random, 0.55, 1.15);
      instance->color = g_rand_int_range (random, 0, G_N_ELEMENTS (palette));
      for (int axis = 0; axis < 3; axis++)
        {
          instance->rotation[axis] = g_rand_double_range (random, 0, 360);
          instance->speed[axis] = g_rand_double_range (random, -75, 75);
        }
    }
}

static void
update_transform (GthreeBatchedMesh *batch, Instance *instance)
{
  graphene_euler_t euler;
  graphene_euler_init (&euler, instance->rotation[0], instance->rotation[1], instance->rotation[2]);
  if (batch)
    {
      graphene_quaternion_t rotation;
      graphene_quaternion_init_from_euler (&rotation, &euler);

      graphene_matrix_t matrix;
      float scale = instance->scale;
      graphene_matrix_init_scale (&matrix, scale, scale, scale);
      graphene_matrix_rotate_quaternion (&matrix, &rotation);
      graphene_matrix_translate (&matrix, &instance->position);
      gthree_batched_mesh_set_matrix_at (batch, instance->id, &matrix);
    }
  else
    gthree_object_set_rotation (GTHREE_OBJECT (instance->mesh), &euler);
}

static void
set_opacity (GthreeMaterial *material, gboolean transparent)
{
  gthree_material_set_is_transparent (material, transparent);
  gthree_material_set_depth_write (material, !transparent);
  gthree_material_set_opacity (material, transparent ? 0.58 : 1.0);
}

static void
options_changed (GtkWidget *widget, Demo *demo)
{
  gboolean transparent = check_active (demo->transparent);
  gboolean cull = check_active (demo->culling);
  set_opacity (GTHREE_MATERIAL (demo->batch_material), transparent);
  for (guint i = 0; i < demo->materials->len; i++)
    set_opacity (g_ptr_array_index (demo->materials, i), transparent);

  gtk_widget_set_sensitive (demo->sorting, demo->batch != NULL);
  if (demo->batch)
    {
      gthree_batched_mesh_set_per_object_frustum_culled (demo->batch, cull);
      gthree_batched_mesh_set_sort_objects (demo->batch, check_active (demo->sorting));
    }
  else
    for (int i = 0; i < demo->count; i++)
      gthree_object_set_is_frustum_culled (GTHREE_OBJECT (demo->instances[i].mesh), cull);
}

static GthreeBatchedMesh *
new_batch (Demo *demo, int *geometry_ids)
{
  int vertices = 0, indices = 0;
  for (guint i = 0; i < G_N_ELEMENTS (demo->geometries); i++)
    {
      vertices += gthree_geometry_get_position_count (demo->geometries[i]);
      indices += gthree_attribute_get_count (gthree_geometry_get_index (demo->geometries[i]));
    }
  GthreeBatchedMesh *batch = gthree_batched_mesh_new (demo->count, vertices, indices,
                                                      GTHREE_MATERIAL (demo->batch_material));
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (batch), FALSE);
  for (guint i = 0; i < G_N_ELEMENTS (demo->geometries); i++)
    {
      g_autoptr(GError) error = NULL;
      geometry_ids[i] =
          gthree_batched_mesh_add_geometry (batch, demo->geometries[i], -1, -1, &error);
      if (geometry_ids[i] < 0)
        g_error ("Cannot add batch geometry: %s", error->message);
    }
  return batch;
}

static void
rebuild (Demo *demo)
{
  demo->count = gtk_spin_button_get_value_as_int (demo->object_count);
  gtk_spin_button_set_range (demo->animated_count, 0, demo->count);

  int geometry_ids[G_N_ELEMENTS (demo->geometries)];
  g_autoptr(GthreeObject) objects = NULL;
#ifdef USE_GTK4
  gboolean batched = gtk_drop_down_get_selected (GTK_DROP_DOWN (demo->method)) == 0;
#else
  gboolean batched = gtk_combo_box_get_active (GTK_COMBO_BOX (demo->method)) == 0;
#endif
  if (batched)
    {
      demo->batch = new_batch (demo, geometry_ids);
      objects = GTHREE_OBJECT (demo->batch);
    }
  else
    {
      demo->batch = NULL;
      objects = GTHREE_OBJECT (gthree_group_new ());
    }

  for (int i = 0; i < demo->count; i++)
    {
      Instance *instance = &demo->instances[i];
      guint geometry = i % G_N_ELEMENTS (demo->geometries);
      if (demo->batch)
        {
          g_autoptr(GError) error = NULL;
          instance->id =
              gthree_batched_mesh_add_instance (demo->batch, geometry_ids[geometry], &error);
          if (instance->id < 0)
            g_error ("Cannot add batch instance: %s", error->message);
          gthree_batched_mesh_set_color_at (demo->batch, instance->id,
                                            &demo->colors[instance->color]);
        }
      else
        {
          GthreeMaterial *material = g_ptr_array_index (demo->materials, instance->color);
          g_autoptr(GthreeMesh) mesh = gthree_mesh_new (demo->geometries[geometry], material);
          gthree_object_set_position_point3d (GTHREE_OBJECT (mesh), &instance->position);
          gthree_object_set_scale_uniform (GTHREE_OBJECT (mesh), instance->scale);
          gthree_object_add_child (objects, GTHREE_OBJECT (mesh));
          instance->mesh = mesh;
        }
      update_transform (demo->batch, instance);
    }

  if (demo->objects)
    gthree_object_remove_child (GTHREE_OBJECT (demo->scene), demo->objects);
  gthree_object_add_child (GTHREE_OBJECT (demo->scene), objects);
  demo->objects = objects;
  options_changed (NULL, demo);
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
  Demo *demo = user_data;
  gint64 now = gdk_frame_clock_get_frame_time (clock);
  float elapsed =
      demo->last_frame ? MIN (0.1, (now - demo->last_frame) / (double) G_USEC_PER_SEC) : 0;
  demo->last_frame = now;
  int animated = gtk_spin_button_get_value_as_int (demo->animated_count);
  for (int i = 0; i < animated; i++)
    {
      Instance *instance = &demo->instances[i];
      for (int axis = 0; axis < 3; axis++)
        instance->rotation[axis] += elapsed * instance->speed[axis];
      update_transform (demo->batch, instance);
    }
  gtk_gl_area_queue_render (GTK_GL_AREA (widget));
  return G_SOURCE_CONTINUE;
}

static void
resize (GtkGLArea *area, int width, int height, GthreePerspectiveCamera *camera)
{
  if (width > 0 && height > 0)
    gthree_perspective_camera_set_aspect (camera, (float) width / height);
}

static GtkSpinButton *
add_count (GtkGrid *grid, int row, const char *label, int min, int max, int value)
{
  GtkWidget *caption = gtk_label_new_with_mnemonic (label);
  GtkWidget *spin = gtk_spin_button_new_with_range (min, max, 1);
  gtk_label_set_xalign (GTK_LABEL (caption), 0);
  gtk_label_set_mnemonic_widget (GTK_LABEL (caption), spin);
  gtk_spin_button_set_value (GTK_SPIN_BUTTON (spin), value);
  gtk_grid_attach (grid, caption, 0, row, 1, 1);
  gtk_grid_attach (grid, spin, 1, row, 1, 1);
  return GTK_SPIN_BUTTON (spin);
}

static GtkWidget *
add_check (GtkWidget *box, const char *label, gboolean active)
{
  GtkWidget *check = gtk_check_button_new_with_mnemonic (label);
  set_check_active (check, active);
  gtk_box_append (GTK_BOX (box), check);
  return check;
}

static void
add_controls (GtkWidget *content, Demo *demo)
{
  GtkWidget *controls = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_box_append (GTK_BOX (content), controls);

  GtkGrid *settings = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_row_spacing (settings, 6);
  gtk_grid_set_column_spacing (settings, 10);
  gtk_box_append (GTK_BOX (controls), GTK_WIDGET (settings));

  const char *methods[] = { "Batched", "Naive", NULL };
#ifdef USE_GTK4
  demo->method = gtk_drop_down_new_from_strings (methods);
#else
  demo->method = gtk_combo_box_text_new ();
  for (int i = 0; methods[i]; i++)
    gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (demo->method), methods[i]);
  gtk_combo_box_set_active (GTK_COMBO_BOX (demo->method), 0);
#endif
  GtkWidget *label = gtk_label_new_with_mnemonic ("_Method");
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_mnemonic_widget (GTK_LABEL (label), demo->method);
  gtk_grid_attach (settings, label, 0, 0, 1, 1);
  gtk_grid_attach (settings, demo->method, 1, 0, 1, 1);
  demo->object_count = add_count (settings, 1, "_Objects", 1, MAX_OBJECTS, 256);
  demo->animated_count = add_count (settings, 2, "_Animated", 0, 256, 16);

  demo->transparent = add_check (controls, "_Transparency", FALSE);
  demo->culling = add_check (controls, "Per-object _culling", TRUE);
  demo->sorting = add_check (controls, "_Sort instances", TRUE);

#ifdef USE_GTK4
  g_signal_connect_swapped (demo->method, "notify::selected", G_CALLBACK (rebuild), demo);
#else
  g_signal_connect_swapped (demo->method, "changed", G_CALLBACK (rebuild), demo);
#endif
  g_signal_connect_swapped (demo->object_count, "value-changed", G_CALLBACK (rebuild), demo);
  g_signal_connect (demo->transparent, "toggled", G_CALLBACK (options_changed), demo);
  g_signal_connect (demo->culling, "toggled", G_CALLBACK (options_changed), demo);
  g_signal_connect (demo->sorting, "toggled", G_CALLBACK (options_changed), demo);
}

static void
add_lights (GthreeScene *scene)
{
  graphene_vec3_t color;
  gthree_color_from_srgb_hex (0x151e2f, &color);
  gthree_scene_set_background_color (scene, &color);

  g_autoptr(GthreeAmbientLight) ambient =
                gthree_ambient_light_new (graphene_vec3_init (&color, 0.28, 0.30, 0.38));
  g_autoptr(GthreeDirectionalLight) key =
                gthree_directional_light_new (graphene_vec3_init (&color, 1, 0.93, 0.82), 2);
  g_autoptr(GthreeDirectionalLight) fill =
                gthree_directional_light_new (graphene_vec3_init (&color, 0.46, 0.69, 1), 0.9);
  gthree_object_set_position_xyz (GTHREE_OBJECT (key), 1, 2, 2);
  gthree_object_set_position_xyz (GTHREE_OBJECT (fill), -2, 1, -1);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (key));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (fill));
}

int
main (int argc, char *argv[])
{
  gboolean done = FALSE;
  GtkWidget *box;
  GtkWidget *window = examples_init ("Batched meshes", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 940, 660);

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) cone =
                gthree_geometry_new_cone_full (1, 2.5, 16, 1, FALSE, 0, 2 * G_PI);
  g_autoptr(GthreeGeometry) box_geometry = gthree_geometry_new_box (1.7, 1.7, 1.7, 1, 1, 1);
  g_autoptr(GthreeGeometry) sphere = gthree_geometry_new_sphere (1, 16, 8);
  g_autoptr(GthreeMeshPhongMaterial) batch_material = gthree_mesh_phong_material_new ();
  g_autoptr(GPtrArray) materials = g_ptr_array_new_with_free_func (g_object_unref);
  g_autofree Instance *instances = g_new (Instance, MAX_OBJECTS);
  Demo demo = { .scene = scene,
                .geometries = { cone, box_geometry, sphere },
                .batch_material = batch_material,
                .materials = materials,
                .instances = instances };
  init_instances (demo.instances);
  add_lights (scene);
  for (guint i = 0; i < G_N_ELEMENTS (palette); i++)
    {
      GthreeMeshPhongMaterial *material = gthree_mesh_phong_material_new ();
      gthree_color_from_srgb_hex (palette[i], &demo.colors[i]);
      gthree_mesh_phong_material_set_color (material, &demo.colors[i]);
      g_ptr_array_add (materials, material);
    }

  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (54, 1, 0.1, 150);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 6, 8, 39);
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_vexpand (content, TRUE);
  gtk_box_append (GTK_BOX (box), content);

  GtkWidget *area = examples_area_new (scene, GTHREE_CAMERA (camera));
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
  gtk_box_append (GTK_BOX (content), area);
  gthree_area_set_show_fps (GTHREE_AREA (area), TRUE);
  g_signal_connect (area, "resize", G_CALLBACK (resize), camera);

  g_autoptr(GthreeOrbitControls) orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), area);
  gthree_orbit_controls_set_min_distance (orbit, 8);
  gthree_orbit_controls_set_max_distance (orbit, 100);
  gthree_orbit_controls_set_auto_rotate (orbit, TRUE);
  gthree_orbit_controls_set_auto_rotate_speed (orbit, 0.6);

  add_controls (content, &demo);
  rebuild (&demo);
  gtk_widget_add_tick_callback (area, tick, &demo, NULL);

  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  return EXIT_SUCCESS;
}
