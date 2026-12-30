#include <math.h>

#include "utils.h"
#include "orbitcontrols.h"

typedef struct {
  GtkWidget *area;
  GthreeOrthographicCamera *camera;
  GthreeObject *items[8];
  int columns;
  int rows;
  int count;
  guint tick_id;
  gint64 last_frame;
  float angle;
} Gallery;

typedef struct {
  Gallery gallery;
  GthreeShape *smiley;
  GthreeMesh *extruded;
  GtkRange *depth;
  GtkWidget *bevel;
} ShapeDemo;

typedef struct {
  GtkWidget *area;
  GthreeMesh *surface;
  GthreeMesh *wireframe;
  GtkWidget *closed;
  GtkRange *radial_segments;
} TubeDemo;

static gboolean
check_active (GtkWidget *check)
{
#ifdef USE_GTK4
  return gtk_check_button_get_active (GTK_CHECK_BUTTON (check));
#else
  return gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (check));
#endif
}

static GtkWidget *
add_check (GtkWidget *box, const char *label, gboolean active)
{
  GtkWidget *check = gtk_check_button_new_with_label (label);
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), active);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), active);
#endif
  gtk_box_append (GTK_BOX (box), check);
  return check;
}

static GtkRange *
add_scale (GtkWidget *box, const char *name, double min, double max, double step, double value)
{
  GtkWidget *label = gtk_label_new_with_mnemonic (name);
  GtkWidget *scale = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, min, max, step);
  gtk_label_set_mnemonic_widget (GTK_LABEL (label), scale);
  gtk_scale_set_draw_value (GTK_SCALE (scale), TRUE);
  gtk_range_set_value (GTK_RANGE (scale), value);
  gtk_widget_set_size_request (scale, 150, -1);
  gtk_box_append (GTK_BOX (box), label);
  gtk_box_append (GTK_BOX (box), scale);
  return GTK_RANGE (scale);
}

static GtkWidget *
add_page (GtkNotebook *notebook, const char *name, GtkWidget **controls)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  *controls = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_margin_top (*controls, 6);
  gtk_widget_set_margin_start (*controls, 12);
  gtk_widget_set_margin_end (*controls, 12);
  gtk_box_append (GTK_BOX (page), *controls);
  gtk_notebook_append_page (notebook, page, gtk_label_new (name));
  return page;
}

static GthreeScene *
new_scene (void)
{
  GthreeScene *scene = gthree_scene_new ();
  graphene_vec3_t background;
  gthree_color_from_srgb_hex (0x182331, &background);
  gthree_scene_set_background_color (scene, &background);

  g_autoptr(GthreeAmbientLight) ambient = gthree_ambient_light_new (white ());
  gthree_light_set_intensity (GTHREE_LIGHT (ambient), 0.6);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient));

  g_autoptr(GthreeDirectionalLight) key = gthree_directional_light_new (white (), 2.5);
  gthree_object_set_position_xyz (GTHREE_OBJECT (key), -3, 5, 6);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (key));

  g_autoptr(GthreeDirectionalLight) fill = gthree_directional_light_new (white (), 0.8);
  gthree_object_set_position_xyz (GTHREE_OBJECT (fill), 4, -2, 1);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (fill));

  return scene;
}

static GthreeMeshStandardMaterial *
new_surface (guint32 color)
{
  GthreeMeshStandardMaterial *material = gthree_mesh_standard_material_new ();
  graphene_vec3_t rgb;
  gthree_color_from_srgb_hex (color, &rgb);
  gthree_mesh_standard_material_set_color (material, &rgb);
  gthree_mesh_standard_material_set_roughness (material, 0.42);
  gthree_material_set_side (GTHREE_MATERIAL (material), GTHREE_SIDE_DOUBLE);
  return material;
}

static void
gallery_resize (GthreeArea *area, int width, int height, Gallery *gallery)
{
  float aspect = (float) MAX (width, 1) / MAX (height, 1);
  float half_height = MAX (1.7f * gallery->columns / aspect, 1.8f * gallery->rows);
  float half_width = half_height * aspect;
  GthreeOrthographicCamera *camera = gallery->camera;
  gthree_orthographic_camera_set_left (camera, -half_width);
  gthree_orthographic_camera_set_right (camera, half_width);
  gthree_orthographic_camera_set_top (camera, half_height);
  gthree_orthographic_camera_set_bottom (camera, -half_height);

  for (int i = 0; i < gallery->count; i++)
    {
      int column = i % gallery->columns;
      int row = i / gallery->columns;
      float x = half_width * ((2.f * column + 1) / gallery->columns - 1);
      float y = half_height * (1 - (2.f * row + 1) / gallery->rows);
      gthree_object_set_position_xyz (gallery->items[i], x, y + 0.15, 0);
    }
}

static void
gallery_init (Gallery *gallery,
              GtkWidget *page,
              GthreeScene *scene,
              int columns,
              int count,
              const char *const *labels)
{
  g_autoptr(GthreeOrthographicCamera) camera =
                gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 50);
  gallery->camera = camera;
  gallery->columns = columns;
  gallery->rows = (count + columns - 1) / columns;
  gallery->count = count;
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 12);
  gallery->area = examples_area_new (scene, GTHREE_CAMERA (camera));

  GtkWidget *overlay = gtk_overlay_new ();
  GtkWidget *grid = gtk_grid_new ();
  gtk_grid_set_column_homogeneous (GTK_GRID (grid), TRUE);
  gtk_grid_set_row_homogeneous (GTK_GRID (grid), TRUE);
  gtk_widget_set_hexpand (overlay, TRUE);
  gtk_widget_set_vexpand (overlay, TRUE);
  gtk_widget_set_size_request (gallery->area, 480, 320);
#ifdef USE_GTK4
  gtk_overlay_set_child (GTK_OVERLAY (overlay), gallery->area);
  gtk_widget_set_can_target (grid, FALSE);
#else
  gtk_container_add (GTK_CONTAINER (overlay), gallery->area);
#endif
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), grid);
#ifndef USE_GTK4
  gtk_overlay_set_overlay_pass_through (GTK_OVERLAY (overlay), grid, TRUE);
#endif
  gtk_box_append (GTK_BOX (page), overlay);

  for (int i = 0; i < count; i++)
    {
      GtkWidget *label = gtk_label_new (NULL);
      g_autofree char *markup = g_markup_printf_escaped (
          "<span foreground='#d3e2ef' weight='semibold'>%s</span>", labels[i]);
      gtk_label_set_markup (GTK_LABEL (label), markup);
      gtk_widget_set_hexpand (label, TRUE);
      gtk_widget_set_vexpand (label, TRUE);
      gtk_widget_set_valign (label, GTK_ALIGN_END);
      gtk_widget_set_margin_bottom (label, 16);
      gtk_grid_attach (GTK_GRID (grid), label, i % columns, i / columns, 1, 1);
    }

  g_signal_connect (gallery->area, "resize", G_CALLBACK (gallery_resize), gallery);
}

static gboolean
rotate_gallery (GtkWidget *area, GdkFrameClock *clock, gpointer data)
{
  Gallery *gallery = data;
  gint64 now = gdk_frame_clock_get_frame_time (clock);
  if (gallery->last_frame)
    gallery->angle =
        fmodf (gallery->angle + 24 * MIN (0.05, (now - gallery->last_frame) / 1e6), 360);
  gallery->last_frame = now;

  for (int i = 0; i < gallery->count; i++)
    gthree_object_set_rotation_xyz (gallery->items[i], 20, gallery->angle - 27, 8);

  gtk_widget_queue_draw (area);
  return G_SOURCE_CONTINUE;
}

static void
rotation_toggled (GtkWidget *check, Gallery *gallery)
{
  if (check_active (check))
    gallery->tick_id = gtk_widget_add_tick_callback (gallery->area, rotate_gallery, gallery, NULL);
  else
    {
      gtk_widget_remove_tick_callback (gallery->area, gallery->tick_id);
      gallery->last_frame = 0;
    }
}

static void
build_primitives_page (GtkNotebook *notebook, Gallery *gallery)
{
  static const char *const labels[] = {
    "Cone", "Capsule", "Ring", "Lathe", "Polyhedron", "Source mesh", "Edges", "Wireframe",
  };
  static const guint32 colors[] = { 0xf3b65e, 0x64c9c4, 0xf58fa4, 0x91aaf5, 0x9bd786, 0xa2b9d1 };
  const graphene_point_t profile[] = {
    { 0, -1.05 },    { 0.68, -1.05 }, { 0.79, -0.88 }, { 0.84, -0.57 },
    { 0.72, -0.22 }, { 0.48, 0.11 },  { 0.35, 0.41 },  { 0.38, 0.80 },
    { 0.50, 0.95 },  { 0.50, 1.05 },  { 0.36, 1.05 },  { 0.26, 0.86 },
    { 0.25, 0.41 },  { 0.56, -0.36 }, { 0.60, -0.84 }, { 0, -0.86 },
  };
  const float vertices[] = {
    -1, -1, -1, 1, -1, -1, 1, 1, -1, -1, 1, -1, -1, -1, 1, 1, -1, 1, 1, 1, 1, -1, 1, 1,
  };
  const int faces[] = {
    0, 3, 2, 0, 2, 1, 4, 5, 6, 4, 6, 7, 0, 4, 7, 0, 7, 3,
    1, 2, 6, 1, 6, 5, 0, 1, 5, 0, 5, 4, 3, 7, 6, 3, 6, 2,
  };

  g_autoptr(GthreeScene) scene = new_scene ();
  g_autoptr(GthreeGeometry) cone =
                gthree_geometry_new_cone_full (0.9, 2.15, 40, 4, FALSE, 0.28, 1.8 * G_PI);
  g_autoptr(GthreeGeometry) capsule = gthree_geometry_new_capsule (0.58, 1.12, 12, 40);
  g_autoptr(GthreeGeometry) ring =
                gthree_geometry_new_ring_full (0.52, 1.08, 48, 3, 0.3, 1.65 * G_PI);
  g_autoptr(GthreeGeometry) lathe =
                gthree_geometry_new_lathe (profile, G_N_ELEMENTS (profile), 56, 0, 2 * G_PI);
  g_autoptr(GthreeGeometry) polyhedron = gthree_geometry_new_polyhedron (
      vertices, G_N_ELEMENTS (vertices), faces, G_N_ELEMENTS (faces), 1.13, 1);
  g_autoptr(GthreeGeometry) box = gthree_geometry_new_box (1.38, 1.38, 1.38, 2, 2, 2);
  GthreeGeometry *solids[] = { cone, capsule, ring, lathe, polyhedron, box };

  for (guint i = 0; i < G_N_ELEMENTS (solids); i++)
    {
      g_autoptr(GthreeMeshStandardMaterial) material = new_surface (colors[i]);
      g_autoptr(GthreeMesh) mesh = gthree_mesh_new (solids[i], GTHREE_MATERIAL (material));
      gallery->items[i] = GTHREE_OBJECT (mesh);
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
    }

  g_autoptr(GthreeGeometry) edges = gthree_geometry_new_edges (box, 1);
  g_autoptr(GthreeGeometry) wire = gthree_geometry_new_wireframe (box);
  g_autoptr(GthreeLineBasicMaterial) line_material = gthree_line_basic_material_new ();
  graphene_vec3_t line_color;
  gthree_color_from_srgb_hex (0xaee9f2, &line_color);
  gthree_line_basic_material_set_color (line_material, &line_color);
  g_autoptr(GthreeLineSegments) edge_lines =
                gthree_line_segments_new (edges, GTHREE_MATERIAL (line_material));
  g_autoptr(GthreeLineSegments) wire_lines =
                gthree_line_segments_new (wire, GTHREE_MATERIAL (line_material));
  gallery->items[6] = GTHREE_OBJECT (edge_lines);
  gallery->items[7] = GTHREE_OBJECT (wire_lines);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (edge_lines));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (wire_lines));

  GtkWidget *controls;
  GtkWidget *page = add_page (notebook, "Primitives", &controls);
  GtkWidget *rotate = add_check (controls, "Rotate", TRUE);
  gallery_init (gallery, page, scene, 4, G_N_ELEMENTS (labels), labels);
  g_signal_connect (rotate, "toggled", G_CALLBACK (rotation_toggled), gallery);
  rotation_toggled (rotate, gallery);
}

static float
catmull_rom (float a, float b, float c, float d, float t)
{
  return b + 0.5f * t * ((c - a) + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

static void
sample_path (const graphene_point3d_t *controls,
             int count,
             gboolean closed,
             graphene_point3d_t *points,
             int segments)
{
  int spans = closed ? count : count - 1;
  for (int i = 0; i < segments; i++)
    {
      float position = (float) (i * spans) / segments;
      int j = (int) position;
      const graphene_point3d_t *a = &controls[closed ? (j + count - 1) % count : MAX (0, j - 1)];
      const graphene_point3d_t *b = &controls[j];
      const graphene_point3d_t *c = &controls[(j + 1) % count];
      const graphene_point3d_t *d = &controls[closed ? (j + 2) % count : MIN (count - 1, j + 2)];
      float t = position - j;
      graphene_point3d_init (&points[i], catmull_rom (a->x, b->x, c->x, d->x, t),
                             catmull_rom (a->y, b->y, c->y, d->y, t),
                             catmull_rom (a->z, b->z, c->z, d->z, t));
    }
  points[segments] = controls[closed ? 0 : count - 1];
}

static void
sample_circle (graphene_point_t *points, int count, float x, float y, float radius)
{
  for (int i = 0; i < count; i++)
    {
      double angle = 2 * G_PI * i / count;
      graphene_point_init (&points[i], x + radius * cos (angle), y + radius * sin (angle));
    }
}

static GthreeShape *
new_smiley (void)
{
  enum {
    ARC_SEGMENTS = 24,
    CAP_SEGMENTS = 8
  };
  graphene_point_t outer[96], eye[24], mouth[2 * (ARC_SEGMENTS + CAP_SEGMENTS)];
  sample_circle (outer, G_N_ELEMENTS (outer), 0, 0, 1.0);
  GthreeShape *shape = gthree_shape_new (outer, G_N_ELEMENTS (outer));
  sample_circle (eye, G_N_ELEMENTS (eye), -0.36, 0.32, 0.145);
  gthree_shape_add_hole (shape, eye, G_N_ELEMENTS (eye));
  sample_circle (eye, G_N_ELEMENTS (eye), 0.36, 0.32, 0.145);
  gthree_shape_add_hole (shape, eye, G_N_ELEMENTS (eye));

  const double start = 1.25 * G_PI, end = 1.75 * G_PI;
  const float center_y = 0.08, radius = 0.61, half_width = 0.125;
  graphene_point_t *point = mouth;
  for (int i = 0; i <= ARC_SEGMENTS; i++)
    {
      double angle = start + (end - start) * i / ARC_SEGMENTS;
      graphene_point_init (point++, (radius + half_width) * cos (angle),
                           center_y + (radius + half_width) * sin (angle));
    }
  for (int i = 1; i < CAP_SEGMENTS; i++)
    {
      double angle = end + G_PI * i / CAP_SEGMENTS;
      graphene_point_init (point++, radius * cos (end) + half_width * cos (angle),
                           center_y + radius * sin (end) + half_width * sin (angle));
    }
  for (int i = ARC_SEGMENTS; i >= 0; i--)
    {
      double angle = start + (end - start) * i / ARC_SEGMENTS;
      graphene_point_init (point++, (radius - half_width) * cos (angle),
                           center_y + (radius - half_width) * sin (angle));
    }
  for (int i = 1; i < CAP_SEGMENTS; i++)
    {
      double angle = start + G_PI + G_PI * i / CAP_SEGMENTS;
      graphene_point_init (point++, radius * cos (start) + half_width * cos (angle),
                           center_y + radius * sin (start) + half_width * sin (angle));
    }
  gthree_shape_add_hole (shape, mouth, G_N_ELEMENTS (mouth));
  return shape;
}

static GthreeGeometry *
smiley_extrusion (ShapeDemo *demo)
{
  GthreeExtrudeOptions options;
  gthree_extrude_options_init (&options);
  options.depth = gtk_range_get_value (demo->depth);
  options.bevel_segments = check_active (demo->bevel) ? 4 : 0;
  options.bevel_size = 0.06;
  options.bevel_thickness = 0.07;
  return gthree_geometry_new_extrude (demo->smiley, &options);
}

static void
update_extrusion (GtkWidget *control, ShapeDemo *demo)
{
  g_autoptr(GthreeGeometry) geometry = smiley_extrusion (demo);
  gthree_mesh_set_geometry (demo->extruded, geometry);
  gtk_widget_queue_draw (demo->gallery.area);
}

static void
build_shapes_page (GtkNotebook *notebook, ShapeDemo *demo)
{
  static const char *const labels[] = { "Flat shape", "Straight extrusion", "Path extrusion" };
  GtkWidget *controls;
  GtkWidget *page = add_page (notebook, "Shapes and Bevels", &controls);
  demo->depth = add_scale (controls, "_Depth", 0.1, 1.2, 0.05, 0.55);
  demo->bevel = add_check (controls, "Bevel", TRUE);
  demo->smiley = new_smiley ();

  g_autoptr(GthreeScene) scene = new_scene ();
  g_autoptr(GthreeGeometry) flat = gthree_geometry_new_shape (demo->smiley);
  g_autoptr(GthreeGeometry) solid = smiley_extrusion (demo);
  g_autoptr(GthreeMeshStandardMaterial) face = new_surface (0xffcc66);
  g_autoptr(GthreeMeshStandardMaterial) side = new_surface (0xd87a36);
  g_autoptr(GthreeMesh) flat_mesh = gthree_mesh_new (flat, GTHREE_MATERIAL (face));
  g_autoptr(GthreeMesh) solid_mesh = gthree_mesh_new (solid, GTHREE_MATERIAL (face));
  gthree_mesh_add_material (solid_mesh, GTHREE_MATERIAL (side));
  demo->extruded = solid_mesh;

  graphene_point_t star[10];
  for (int i = 0; i < 10; i++)
    {
      double angle = G_PI_2 + i * G_PI / 5;
      float radius = i % 2 ? 0.24 : 0.49;
      graphene_point_init (&star[i], radius * cos (angle), radius * sin (angle));
    }
  const graphene_point3d_t controls_3d[] = {
    { -0.72, -0.68, -0.75 }, { -0.68, 0.40, -0.50 }, { 0.24, 0.58, 0.0 },
    { 0.56, -0.12, 0.55 },   { 0.35, -0.52, 1.05 },
  };
  graphene_point3d_t points[41];
  sample_path (controls_3d, G_N_ELEMENTS (controls_3d), FALSE, points, G_N_ELEMENTS (points) - 1);
  g_autoptr(GthreeShape) star_shape = gthree_shape_new (star, G_N_ELEMENTS (star));
  g_autoptr(GthreeGeometry) swept =
                gthree_geometry_new_extrude_path (star_shape, points, G_N_ELEMENTS (points));
  g_autoptr(GthreeMeshStandardMaterial) cap = new_surface (0xa7f3e7);
  g_autoptr(GthreeMeshStandardMaterial) wall = new_surface (0x44b7b1);
  g_autoptr(GthreeMesh) swept_mesh = gthree_mesh_new (swept, GTHREE_MATERIAL (cap));
  gthree_mesh_add_material (swept_mesh, GTHREE_MATERIAL (wall));

  Gallery *gallery = &demo->gallery;
  gallery->items[0] = GTHREE_OBJECT (flat_mesh);
  gallery->items[1] = GTHREE_OBJECT (solid_mesh);
  gallery->items[2] = GTHREE_OBJECT (swept_mesh);
  gthree_object_set_rotation_xyz (gallery->items[1], 13, -32, 0);
  gthree_object_set_rotation_xyz (gallery->items[2], 8, 14, -8);
  for (guint i = 0; i < G_N_ELEMENTS (labels); i++)
    {
      gthree_object_set_scale_uniform (gallery->items[i], 1.25);
      gthree_object_add_child (GTHREE_OBJECT (scene), gallery->items[i]);
    }

  gallery_init (gallery, page, scene, 3, G_N_ELEMENTS (labels), labels);
  g_signal_connect (demo->depth, "value-changed", G_CALLBACK (update_extrusion), demo);
  g_signal_connect (demo->bevel, "toggled", G_CALLBACK (update_extrusion), demo);
}

static void
update_tube (GtkWidget *control, TubeDemo *demo)
{
  static const graphene_point3d_t open_path[] = {
    { -3.1, -1.10, 0.80 }, { -2.0, 0.70, 0.25 },  { -1.15, 1.24, -0.45 }, { -0.1, 0.45, -1.05 },
    { 0.85, -0.95, -0.2 }, { 1.75, -0.90, 0.85 }, { 2.8, 0.80, 0.35 },
  };
  static const graphene_point3d_t closed_path[] = {
    { -2.65, 0, 0.0 }, { -1.44, 1.48, -0.95 }, { 1.25, 1.46, 1.0 },
    { 2.65, 0, 0.0 },  { 1.38, -1.55, -0.95 }, { -1.30, -1.28, 0.95 },
  };
  gboolean closed = check_active (demo->closed);
  int radial_segments = gtk_range_get_value (demo->radial_segments);
  graphene_point3d_t points[97];
  sample_path (closed ? closed_path : open_path,
               closed ? G_N_ELEMENTS (closed_path) : G_N_ELEMENTS (open_path), closed, points,
               G_N_ELEMENTS (points) - 1);
  g_autoptr(GthreeGeometry) tube = gthree_geometry_new_tube (points, G_N_ELEMENTS (points), 0.31,
                                                             radial_segments, closed);
  gthree_mesh_set_geometry (demo->surface, tube);
  gthree_mesh_set_geometry (demo->wireframe, tube);
  gtk_widget_queue_draw (demo->area);
}

static void
wireframe_toggled (GtkWidget *check, TubeDemo *demo)
{
  gthree_object_set_visible (GTHREE_OBJECT (demo->wireframe), check_active (check));
  gtk_widget_queue_draw (demo->area);
}

static void
tube_resize (GthreeArea *area, int width, int height, GthreePerspectiveCamera *camera)
{
  gthree_perspective_camera_set_aspect (camera, (float) MAX (width, 1) / MAX (height, 1));
}

static void
build_tubes_page (GtkNotebook *notebook, TubeDemo *demo)
{
  GtkWidget *controls;
  GtkWidget *page = add_page (notebook, "Spline Tubes", &controls);
  demo->closed = add_check (controls, "Closed loop", FALSE);
  demo->radial_segments = add_scale (controls, "Radial _segments", 3, 24, 1, 10);
  GtkWidget *wire = add_check (controls, "Wireframe", TRUE);

  g_autoptr(GthreeScene) scene = new_scene ();
  g_autoptr(GthreeMeshStandardMaterial) material = new_surface (0x59d0d5);
  gthree_material_set_polygon_offset (GTHREE_MATERIAL (material), TRUE, 1, 1);
  g_autoptr(GthreeMesh) surface = gthree_mesh_new (NULL, GTHREE_MATERIAL (material));
  demo->surface = surface;
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (surface));

  g_autoptr(GthreeMeshBasicMaterial) wire_material = gthree_mesh_basic_material_new ();
  graphene_vec3_t rgb;
  gthree_color_from_srgb_hex (0x244651, &rgb);
  gthree_mesh_basic_material_set_color (wire_material, &rgb);
  gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (wire_material), TRUE);
  gthree_material_set_is_transparent (GTHREE_MATERIAL (wire_material), TRUE);
  gthree_material_set_opacity (GTHREE_MATERIAL (wire_material), 0.72);
  gthree_material_set_depth_write (GTHREE_MATERIAL (wire_material), FALSE);
  g_autoptr(GthreeMesh) wireframe = gthree_mesh_new (NULL, GTHREE_MATERIAL (wire_material));
  demo->wireframe = wireframe;
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (wireframe));

  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (37, 1, 0.1, 60);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0.5, 1.7, 9.5);
  gthree_object_look_at (GTHREE_OBJECT (camera), graphene_vec3_zero ());
  demo->area = examples_area_new (scene, GTHREE_CAMERA (camera));
  gtk_widget_set_vexpand (demo->area, TRUE);
  gtk_box_append (GTK_BOX (page), demo->area);
  g_signal_connect (demo->area, "resize", G_CALLBACK (tube_resize), camera);

  GthreeOrbitControls *orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), demo->area);
  gthree_orbit_controls_set_min_distance (orbit, 3);
  gthree_orbit_controls_set_max_distance (orbit, 30);
  g_object_set_data_full (G_OBJECT (demo->area), "orbit", orbit, g_object_unref);

  update_tube (NULL, demo);
  g_signal_connect (demo->closed, "toggled", G_CALLBACK (update_tube), demo);
  g_signal_connect (demo->radial_segments, "value-changed", G_CALLBACK (update_tube), demo);
  g_signal_connect (wire, "toggled", G_CALLBACK (wireframe_toggled), demo);
}

int
main (int argc, char **argv)
{
  gboolean done = FALSE;
  GtkWidget *box;
  GtkWidget *window = examples_init ("Geometry", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 1040, 720);

  GtkWidget *notebook = gtk_notebook_new ();
  gtk_widget_set_vexpand (notebook, TRUE);
  gtk_box_append (GTK_BOX (box), notebook);

  Gallery primitives = { 0 };
  ShapeDemo shapes = { 0 };
  TubeDemo tubes = { 0 };
  build_primitives_page (GTK_NOTEBOOK (notebook), &primitives);
  build_shapes_page (GTK_NOTEBOOK (notebook), &shapes);
  build_tubes_page (GTK_NOTEBOOK (notebook), &tubes);

  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);

  gthree_shape_free (shapes.smiley);
  return 0;
}
