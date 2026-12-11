#include <math.h>
#include <gtk/gtk.h>

#include "marble-course.h"
#include "marble-audio.h"
#include "marble-replay.h"
#include "utils.h"

#define RADIUS .68f

typedef enum {
  READY,
  RACING,
  FINISHED,
  TIME_UP
} RaceState;

static GthreeScene *scene;
static GthreeOrthographicCamera *camera;
static GthreeGroup *course_group;
static GthreeMesh *ball, *ghost;
static MarbleReplay *replays;
static GArray *run;
static gboolean show_ghost = TRUE;
static PhysicsWorld *physics;
static MarbleMarkers markers;
static int body, course_id;
static RaceState state;
static gboolean checkpoint;
static float remaining, elapsed, notice_until;
static graphene_point3d_t focus;
static float half_height, aspect = 1;
static GtkWidget *course_label, *clock_label, *message, *result_fx;
static gint64 result_start;
static gboolean keys[9];
static gint64 last_frame;

static void update_camera (float dt);

static void
show_message (const char *text)
{
  if (text)
    gtk_label_set_text (GTK_LABEL (message), text);
  gtk_widget_set_visible (message, text != NULL);
}

static void
draw_result (GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
  float t = (g_get_monotonic_time () - result_start) / 1000000.f;
  if (state == FINISHED)
    {
      for (int i = 0; i < 64; i++)
        {
          float angle = i * 2.39996f, speed = (.20f + .055f * (i % 9)) * h;
          float x = w * .5f + cosf (angle) * speed * t;
          float y = h * .43f + sinf (angle) * speed * t + .23f * h * t * t;
          cairo_set_source_rgba (cr, i % 2 ? 1 : .3, .88, i % 2 ? .4 : .78, MAX (0, 1 - t / 1.5f));
          cairo_save (cr);
          cairo_translate (cr, x, y);
          cairo_rotate (cr, angle + 3 * t);
          cairo_rectangle (cr, -2, -5, 4, 10);
          cairo_fill (cr);
          cairo_restore (cr);
        }
    }
  else if (state == TIME_UP)
    {
      cairo_set_source_rgba (cr, .9, .13, .06, .22f * MAX (0, 1 - t));
      cairo_paint (cr);
      cairo_set_source_rgba (cr, 1, .43, .28, MAX (0, 1 - t));
      cairo_set_line_width (cr, 3);
      cairo_arc (cr, w * .5f, h * .48f, (.09f + .38f * t) * h, 0, 2 * G_PI);
      cairo_stroke (cr);
    }
}

static void
show_result (const char *detail)
{
  gboolean won = state == FINISHED;
  marble_audio_result (won);
  result_start = g_get_monotonic_time ();
  gtk_widget_set_visible (result_fx, TRUE);
  gtk_widget_set_valign (message, GTK_ALIGN_CENTER);
  g_autofree char *markup = g_markup_printf_escaped (
      "<span size='xx-large' weight='bold' foreground='%s'>%s</span>\n%s",
      won ? "#8ef4d4" : "#ff916b", won ? "Course complete!" : "Time’s up!", detail);
  gtk_label_set_markup (GTK_LABEL (message), markup);
  gtk_widget_set_visible (message, TRUE);
}

static void
update_clock (void)
{
  char clock[24];
  g_snprintf (clock, sizeof clock, "%.1f s", MAX (remaining, 0));
  gtk_label_set_text (GTK_LABEL (clock_label), clock);
  if (remaining < 10)
    gtk_widget_add_css_class (clock_label, "urgent");
  else
    gtk_widget_remove_css_class (clock_label, "urgent");
}

static void
respawn (void)
{
  graphene_point3d_t p = checkpoint ? markers.checkpoint : markers.start;
  physics_world_respawn (physics, body, p.x, p.y + RADIUS + .65f, p.z);
  marble_respawn_rivals (&markers, physics);
  gthree_object_set_position_xyz (GTHREE_OBJECT (ball), p.x, p.y + RADIUS + .65f, p.z);
}

static void
load_course (void)
{
  const MarbleCourse *course = &marble_courses[course_id];
  gthree_object_destroy_all_children (GTHREE_OBJECT (course_group));
  physics_world_clear (physics);
  marble_build_course (course, course_group, physics, &markers);
  body = physics_world_add_sphere (physics, RADIUS, 1, markers.start.x, markers.start.y + 2,
                                   markers.start.z, .83f, .72f);
  physics_world_listen (physics, body);
  physics_world_set_damping (physics, body, .065f, .09f);
  checkpoint = FALSE;
  remaining = course->time_limit;
  elapsed = notice_until = 0;
  state = READY;
  gtk_widget_set_valign (message, GTK_ALIGN_END);
  gtk_widget_set_visible (result_fx, FALSE);
  respawn ();
  g_clear_pointer (&run, g_array_unref);
  run = marble_replay_new_run ();
  replays[course_id].cursor = 0;
  gthree_object_set_visible (GTHREE_OBJECT (ghost), FALSE);
  graphene_point3d_t spawn;
  graphene_point3d_init_from_vec3 (&spawn, gthree_object_get_position (GTHREE_OBJECT (ball)));
  marble_replay_record (run, 0, spawn, gthree_object_get_quaternion (GTHREE_OBJECT (ball)), FALSE,
                        TRUE);
  update_clock ();
  focus = GRAPHENE_POINT3D_INIT (0, (markers.start.y + markers.finish.y) / 2, 0);
  graphene_point_t center;
  graphene_rect_get_center (&markers.overview, &center);
  float vertical = center.y - 2 * focus.y / sqrtf (6);
  focus.x = center.x / G_SQRT2 - vertical / sqrtf (6);
  focus.y += 2 * vertical / sqrtf (6);
  focus.z = -center.x / G_SQRT2 - vertical / sqrtf (6);
  update_camera (0);
  g_autofree char *title = g_markup_printf_escaped (
      "<span size='small' letter_spacing='2400' foreground='#8ef4d4'>COURSE   %02d / %02d</span>\n<b>%s</b>",
      course_id + 1, n_marble_courses, course->name);
  float best = marble_replay_time (&replays[course_id]);
  g_autofree char *score =
      best ? g_strdup_printf ("%s\n<span size='small'>Best %.2f s   ·   G toggles ghost</span>",
                              title, best)
           : NULL;
  gtk_label_set_markup (GTK_LABEL (course_label), score ? score : title);
  g_autofree char *controls = g_strdup_printf (
      "1–%d or ← → choose course   ·   Space to start   ·   Arrows / WASD roll   ·   Shift brakes",
      MIN (n_marble_courses, 9));
  show_message (controls);
}

static void
advance (void)
{
  if (state == FINISHED)
    {
      course_id = (course_id + 1) % n_marble_courses;
      load_course ();
    }
  else if (state == TIME_UP)
    load_course ();
  else if (state == READY)
    {
      state = RACING;
      last_frame = 0;
      show_message (NULL);
    }
}

static int
key_index (guint key)
{
  const guint bindings[] = { GDK_KEY_Up, GDK_KEY_Down, GDK_KEY_Left, GDK_KEY_Right,  GDK_KEY_w,
                             GDK_KEY_s,  GDK_KEY_a,    GDK_KEY_d,    GDK_KEY_Shift_L };
  if (key == GDK_KEY_Shift_R)
    return 8;
  for (int i = 0; i < G_N_ELEMENTS (bindings); i++)
    if (bindings[i] == gdk_keyval_to_lower (key))
      return i;
  return -1;
}

static gboolean
key_pressed (GtkEventControllerKey *controller,
             guint key,
             guint code,
             GdkModifierType mods,
             gpointer data)
{
  if (gdk_keyval_to_lower (key) == GDK_KEY_g)
    {
      show_ghost = !show_ghost;
      if (!show_ghost)
        gthree_object_set_visible (GTHREE_OBJECT (ghost), FALSE);
      return TRUE;
    }
  if (key == GDK_KEY_r && state == FINISHED)
    {
      load_course ();
      advance ();
      return TRUE;
    }
  if (state == READY && (key == GDK_KEY_Left || key == GDK_KEY_Right))
    {
      course_id =
          (course_id + n_marble_courses + (key == GDK_KEY_Left ? -1 : 1)) % n_marble_courses;
      load_course ();
      return TRUE;
    }
  if (state == READY && key >= GDK_KEY_1 && key < GDK_KEY_1 + MIN (n_marble_courses, 9))
    {
      if (course_id != key - GDK_KEY_1)
        {
          course_id = key - GDK_KEY_1;
          load_course ();
        }
      return TRUE;
    }
  if (key == GDK_KEY_space)
    {
      advance ();
      return TRUE;
    }
  int i = key_index (key);
  if (i < 0)
    return FALSE;
  keys[i] = TRUE;
  return TRUE;
}

static void
key_released (GtkEventControllerKey *controller,
              guint key,
              guint code,
              GdkModifierType mods,
              gpointer data)
{
  int i = key_index (key);
  if (i >= 0)
    keys[i] = FALSE;
}

static void
clear_input (GtkEventControllerFocus *controller, gpointer data)
{
  memset (keys, 0, sizeof keys);
}

static gboolean
on_pad (graphene_point3d_t p, graphene_point3d_t pad)
{
  return fabsf (p.x - pad.x) < 1.6f && fabsf (p.z - pad.z) < 1.6f && p.y > pad.y &&
         p.y < pad.y + RADIUS + .55f;
}

static void
race_step (float dt)
{
  float right = (keys[3] || keys[7]) - (keys[2] || keys[6]);
  float down = (keys[1] || keys[5]) - (keys[0] || keys[4]);
  float scale = 17.0f / MAX (1, hypotf (right, down)) * (1.f / G_SQRT2);
  elapsed += dt;
  marble_move_hazards (&markers, physics, elapsed, body);
  physics_world_roll (physics, body, (down + right) * scale, (down - right) * scale, keys[8]);
  physics_world_step (physics, dt);
  marble_audio_contact (physics_world_get_contact (physics));

  graphene_point3d_t p;
  physics_world_get_position (physics, body, &p.x, &p.y, &p.z);
  marble_sync_ball (ball, physics, body);
  float time = marble_courses[course_id].time_limit - remaining;
  gboolean finish = on_pad (p, markers.finish);
  marble_replay_record (run, time, p, gthree_object_get_quaternion (GTHREE_OBJECT (ball)), FALSE,
                        finish || p.y < -4);
  graphene_point3d_t past;
  graphene_quaternion_t rotation;
  gboolean visible = show_ghost &&
                     marble_replay_pose (&replays[course_id], time, &past, &rotation) &&
                     graphene_point3d_distance (&p, &past, NULL) > RADIUS * .7f;
  gthree_object_set_visible (GTHREE_OBJECT (ghost), visible);
  if (visible)
    {
      gthree_object_set_position_xyz (GTHREE_OBJECT (ghost), past.x, past.y, past.z);
      gthree_object_set_quaternion (GTHREE_OBJECT (ghost), &rotation);
    }
  if (finish)
    {
      state = FINISHED;
      gboolean record = marble_replay_finish (&replays[course_id], run);
      g_autofree char *result = g_strdup_printf (
          "%s%.2f s   ·   R to race again   ·   %s", record ? "Personal best   " : "Finish   ",
          time,
          course_id + 1 == n_marble_courses ? "Space to play again" : "Space for next course");
      show_result (result);
      gthree_object_set_visible (GTHREE_OBJECT (ghost), FALSE);
    }
  else if (p.y < -4)
    {
      remaining -= 5;
      respawn ();
      graphene_point3d_init_from_vec3 (&p, gthree_object_get_position (GTHREE_OBJECT (ball)));
      marble_replay_record (run, time + 5, p, gthree_object_get_quaternion (GTHREE_OBJECT (ball)),
                            TRUE, TRUE);
      show_message (checkpoint ? "Back at checkpoint   ·   −5 s" : "Back at start   ·   −5 s");
      notice_until = elapsed + 2;
    }
  else if (!checkpoint && on_pad (p, markers.checkpoint))
    {
      checkpoint = TRUE;
      show_message ("Checkpoint saved");
      notice_until = elapsed + 2;
    }
  else if (notice_until && elapsed >= notice_until)
    {
      show_message (NULL);
      notice_until = 0;
    }
}

static void
update_camera (float dt)
{
  if (state != READY)
    {
      graphene_point3d_t p;
      graphene_point3d_init_from_vec3 (&p, gthree_object_get_position (GTHREE_OBJECT (ball)));
      float a = -expm1f (-4.2f * dt);
      focus.x += (p.x - focus.x) * a;
      focus.z += (p.z + 4.8f - focus.z) * a;
      focus.y += (MAX (p.y, 2) - 1.8f - focus.y) * a;
      half_height += (12.5f - half_height) * a;
    }
  if (state == READY)
    half_height = MAX ((markers.overview.size.height / 2 + 2) * 1.17f,
                       (markers.overview.size.width / 2 + 2) / aspect) *
                  MIN (1.f, aspect);
  float h = half_height / MIN (1.0f, aspect);
  gthree_orthographic_camera_set_left (camera, -h * aspect);
  gthree_orthographic_camera_set_right (camera, h * aspect);
  gthree_orthographic_camera_set_top (camera, h);
  gthree_orthographic_camera_set_bottom (camera, -h);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), focus.x + 44, focus.y + 44, focus.z + 44);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), focus.x, focus.y, focus.z);
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *clock, gpointer data)
{
  gint64 frame = gdk_frame_clock_get_frame_time (clock);
  float delta = last_frame ? (frame - last_frame) / (float) G_USEC_PER_SEC : 0;
  last_frame = frame;
  if (state == RACING)
    {
      float sim = MIN (delta, .125f);
      remaining -= delta - sim;
      while (sim > 0 && state == RACING && remaining > 0)
        {
          float step = MIN (sim, 1.f / 60);
          remaining -= step;
          if (remaining > 0)
            race_step (step);
          sim -= step;
        }
      if (remaining <= 0)
        {
          state = TIME_UP;
          gthree_object_set_visible (GTHREE_OBJECT (ghost), FALSE);
          show_result ("Space to retry");
        }
      if (state != RACING)
        marble_audio_quiet ();
      update_clock ();
    }
  if (gtk_widget_get_visible (result_fx))
    {
      if (g_get_monotonic_time () - result_start > 1500000)
        gtk_widget_set_visible (result_fx, FALSE);
      else
        gtk_widget_queue_draw (result_fx);
    }
  update_camera (delta);
  gtk_widget_queue_draw (widget);
  return G_SOURCE_CONTINUE;
}

static void
resize_area (GthreeArea *area, int width, int height)
{
  aspect = (float) MAX (width, 1) / MAX (height, 1);
  update_camera (0);
}

static void
renderer_changed (GthreeArea *area, GParamSpec *pspec, gpointer data)
{
  GthreeRenderer *r = gthree_area_get_renderer (area);
  if (!r)
    return;
  gthree_renderer_set_shadow_map_enabled (r, TRUE);
  gthree_renderer_set_output_buffer_type (r, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
  gthree_renderer_set_tone_mapping (r, GTHREE_TONE_MAPPING_ACES_FILMIC);
  g_autoptr(GPtrArray) effects = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (effects, gthree_unreal_bloom_pass_new (.23f, .30f, 1.12f));
  gthree_renderer_set_effects (r, effects);
}

static GthreeTexture *
basin_texture (void)
{
  const int size = 512;
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_RGB24, size, size);
  guint32 *pixels = (guint32 *) cairo_image_surface_get_data (surface);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      {
        float u = x * (2 * G_PI / size), v = y * (2 * G_PI / size);
        float field = 1.8f * cosf (u + sinf (v)) + cosf (2 * v - u) + .55f * sinf (2 * u + v);
        float line = fabsf (field * 3 - roundf (field * 3));
        guint shade = 192 + 15 * field + 30 * MAX (0, 1 - line * 10);
        pixels[y * size + x] = MIN (255, shade) * 0x010101;
      }
  cairo_surface_mark_dirty (surface);
  GthreeTexture *texture = gthree_texture_new_from_surface (surface);
  cairo_surface_destroy (surface);
  gthree_texture_set_wrap_s (texture, GTHREE_WRAPPING_REPEAT);
  gthree_texture_set_wrap_t (texture, GTHREE_WRAPPING_REPEAT);
  graphene_vec2_t repeat;
  gthree_texture_set_repeat (texture, graphene_vec2_init (&repeat, 7, 7));
  return texture;
}

static void
init_scene (void)
{
  scene = gthree_scene_new ();
  camera = gthree_orthographic_camera_new (-25, 25, 25, -25, .5f, 200);
  course_group = gthree_group_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (course_group));
  ball = marble_create_ball (RADIUS, FALSE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ball));
  g_autoptr(GthreeMeshBasicMaterial) ghost_mat = gthree_mesh_basic_material_new ();
  graphene_vec3_t lilac;
  gthree_mesh_basic_material_set_color (ghost_mat, graphene_vec3_init (&lilac, .90f, .32f, 1.f));
  GthreeMeshStandardMaterial *ball_mat =
      GTHREE_MESH_STANDARD_MATERIAL (gthree_mesh_get_material (ball, 0));
  gthree_mesh_basic_material_set_map (ghost_mat, gthree_mesh_standard_material_get_map (ball_mat));
  gthree_material_set_is_transparent (GTHREE_MATERIAL (ghost_mat), TRUE);
  gthree_material_set_opacity (GTHREE_MATERIAL (ghost_mat), .52f);
  gthree_material_set_depth_write (GTHREE_MATERIAL (ghost_mat), FALSE);
  ghost = gthree_mesh_new (gthree_mesh_get_geometry (ball), GTHREE_MATERIAL (ghost_mat));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ghost));
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = g_resources_lookup_data (
      "/org/gnome/gthree-examples/textures/equirectangular/venice_sunset_1k.hdr", 0, &error);
  g_autoptr(GthreeTexture) env = bytes ? gthree_loader_parse_hdr (bytes, &error) : NULL;
  if (env == NULL)
    g_error ("%s", error->message);
  gthree_texture_set_mapping (env, GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION);
  gthree_texture_set_wrap_s (env, GTHREE_WRAPPING_REPEAT);
  gthree_scene_set_environment (scene, env);
  gthree_scene_set_environment_intensity (scene, .72f);

  graphene_vec3_t sky;
  graphene_vec3_init (&sky, .043f, .073f, .11f);
  gthree_scene_set_background_color (scene, &sky);
  g_autoptr(GthreeFog) fog = gthree_fog_new_linear (&sky, 87, 165);
  gthree_scene_set_fog (scene, fog);
  g_autoptr(GthreeDirectionalLight) sun = gthree_directional_light_new (white (), 2.35f);
  gthree_object_set_position_xyz (GTHREE_OBJECT (sun), -32, 60, 24);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (sun), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (sun));
  GthreeLightShadow *shadow = gthree_light_get_shadow (GTHREE_LIGHT (sun));
  gthree_light_shadow_set_map_size (shadow, 2048, 2048);
  gthree_light_shadow_set_normal_bias (shadow, .025f);
  GthreeOrthographicCamera *sc =
      GTHREE_ORTHOGRAPHIC_CAMERA (gthree_light_shadow_get_camera (shadow));
  gthree_orthographic_camera_set_left (sc, -55);
  gthree_orthographic_camera_set_right (sc, 55);
  gthree_orthographic_camera_set_top (sc, 55);
  gthree_orthographic_camera_set_bottom (sc, -55);
  gthree_camera_set_far (GTHREE_CAMERA (sc), 160);
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (500, 500, 1, 1);
  g_autoptr(GthreeMeshStandardMaterial) mat = gthree_mesh_standard_material_new ();
  graphene_vec3_t color;
  gthree_mesh_standard_material_set_color (mat, graphene_vec3_init (&color, .036f, .059f, .088f));
  g_autoptr(GthreeTexture) basin = basin_texture ();
  gthree_mesh_standard_material_set_map (mat, basin);
  gthree_mesh_standard_material_set_roughness (mat, .83f);
  g_autoptr(GthreeMesh) floor = gthree_mesh_new (plane, GTHREE_MATERIAL (mat));
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (floor), 0, -5.03f, 0);
  gthree_object_set_receive_shadow (GTHREE_OBJECT (floor), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (floor));
}

static GtkWidget *
label (GtkOverlay *overlay, GtkAlign x, GtkAlign y)
{
  GtkWidget *widget = gtk_label_new (NULL);
  gtk_widget_set_halign (widget, x);
  gtk_widget_set_valign (widget, y);
  gtk_widget_add_css_class (widget, "telemetry");
  gtk_overlay_add_overlay (overlay, widget);
  return widget;
}

static void
on_destroy (GtkWindow *window, gboolean *done)
{
  *done = TRUE;
}

int
main (int argc, char **argv)
{
  gtk_init ();
  marble_audio_open ();
  gboolean done = FALSE;
  GtkWidget *window = gtk_window_new ();
  gtk_window_set_title (GTK_WINDOW (window), "Marble Madness");
  gtk_window_set_default_size (GTK_WINDOW (window), 1000, 700);
  g_signal_connect (window, "destroy", G_CALLBACK (on_destroy), &done);
  physics = physics_world_new (-25);
  init_scene ();
  GtkWidget *area = gthree_area_new (scene, GTHREE_CAMERA (camera));
  g_signal_connect (area, "resize", G_CALLBACK (resize_area), NULL);
  g_signal_connect (area, "notify::renderer", G_CALLBACK (renderer_changed), NULL);
  GtkOverlay *overlay = GTK_OVERLAY (gtk_overlay_new ());
  gtk_overlay_set_child (overlay, area);
  gtk_window_set_child (GTK_WINDOW (window), GTK_WIDGET (overlay));
  g_autoptr(GtkCssProvider) css = gtk_css_provider_new ();
  const char *style =
      ".telemetry { background: rgba(15,27,36,.94); color: #fff6dc; margin: 18px; padding: 10px 16px; border-radius: 6px; font-size: 15px; }"
      ".course { font-size: 22px; border-left: 3px solid #85e7cb; }"
      ".clock { font: bold 26px monospace; } .urgent { color: #ff916b; }";
#if GTK_CHECK_VERSION(4, 12, 0)
  gtk_css_provider_load_from_string (css, style);
#else
  gtk_css_provider_load_from_data (css, style, -1);
#endif
  gtk_style_context_add_provider_for_display (gtk_widget_get_display (window),
                                              GTK_STYLE_PROVIDER (css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  result_fx = gtk_drawing_area_new ();
  gtk_widget_set_can_target (result_fx, FALSE);
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (result_fx), draw_result, NULL, NULL);
  gtk_overlay_add_overlay (overlay, result_fx);
  course_label = label (overlay, GTK_ALIGN_START, GTK_ALIGN_START);
  gtk_label_set_xalign (GTK_LABEL (course_label), 0);
  gtk_widget_add_css_class (course_label, "course");
  clock_label = label (overlay, GTK_ALIGN_END, GTK_ALIGN_START);
  gtk_widget_add_css_class (clock_label, "clock");
  message = label (overlay, GTK_ALIGN_CENTER, GTK_ALIGN_END);
  gtk_label_set_justify (GTK_LABEL (message), GTK_JUSTIFY_CENTER);
  GtkEventController *key = gtk_event_controller_key_new ();
  g_signal_connect (key, "key-pressed", G_CALLBACK (key_pressed), NULL);
  g_signal_connect (key, "key-released", G_CALLBACK (key_released), NULL);
  gtk_widget_add_controller (window, key);
  GtkEventController *focus_controller = gtk_event_controller_focus_new ();
  g_signal_connect (focus_controller, "leave", G_CALLBACK (clear_input), NULL);
  gtk_widget_add_controller (window, focus_controller);
  marble_load_levels ();
  replays = g_new0 (MarbleReplay, n_marble_courses);
  for (int i = 0; i < n_marble_courses; i++)
    marble_replay_open (&replays[i], marble_courses[i].id);
  load_course ();
  gtk_widget_add_tick_callback (area, tick, NULL, NULL);
  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_array_unref (markers.hazards);
  marble_audio_close ();
  physics_world_free (physics);
  for (int i = 0; i < n_marble_courses; i++)
    marble_replay_clear (&replays[i]);
  g_free (replays);
  marble_free_levels ();
  g_array_unref (run);
  g_object_unref (ghost);
  g_object_unref (ball);
  g_object_unref (course_group);
  g_object_unref (camera);
  g_object_unref (scene);
  return 0;
}
