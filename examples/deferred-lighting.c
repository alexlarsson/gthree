#include <math.h>
#include <stdlib.h>
#include <epoxy/gl.h>
#include <gtk/gtk.h>
#include <gthree/gthree.h>
#include "utils.h"

typedef struct {
  GthreeScene *scene;
  GthreeMesh *knot;
  GthreePerspectiveCamera *camera;
  GthreeRenderTarget *target;
  GthreeUniforms *lighting;
  GtkWidget *view;
  gint64 start_time;
  float time;
} Demo;

static const char geometry_vertex[] =
    "in vec3 position;\n"
    "in vec3 normal;\n"
    "in vec2 uv;\n"
    "uniform mat4 projectionMatrix;\n"
    "uniform mat4 modelViewMatrix;\n"
    "uniform mat3 normalMatrix;\n"
    "out vec3 viewNormal;\n"
    "out vec2 surfaceUv;\n"
    "void main() {\n"
    "  viewNormal = normalMatrix * normal;\n"
    "  surfaceUv = uv;\n"
    "  gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);\n"
    "}\n";

static const char geometry_fragment[] =
    "uniform vec3 albedo;\n"
    "uniform float tiles;\n"
    "in vec3 viewNormal;\n"
    "in vec2 surfaceUv;\n"
    "layout(location = 0) out vec4 outAlbedo;\n"
    "layout(location = 1) out vec4 outNormal;\n"
    "void main() {\n"
    "  vec2 tile = floor(surfaceUv * tiles);\n"
    "  float checker = mod(tile.x + tile.y, 2.0);\n"
    "  outAlbedo = vec4(albedo * mix(1.0, 0.78, checker), 1.0);\n"
    "  outNormal = vec4(normalize(viewNormal), 1.0);\n"
    "}\n";

static const char fullscreen_vertex[] = "varying vec2 screenUv;\n"
                                        "void main() {\n"
                                        "  screenUv = uv;\n"
                                        "  gl_Position = vec4(position.xy, 0.0, 1.0);\n"
                                        "}\n";

static const char lighting_fragment[] =
    "uniform sampler2D albedoMap;\n"
    "uniform sampler2D normalMap;\n"
    "uniform sampler2D depthMap;\n"
    "uniform mat4 inverseProjection;\n"
    "uniform vec3 warmLight;\n"
    "uniform vec3 coolLight;\n"
    "uniform int view;\n"
    "varying vec2 screenUv;\n"
    "\n"
    "vec3 pointLight(vec3 light, vec3 tint, vec3 position, vec3 normal, vec3 albedo) {\n"
    "  vec3 toLight = light - position;\n"
    "  vec3 direction = normalize(toLight);\n"
    "  float diffuse = max(dot(normal, direction), 0.0);\n"
    "  vec3 halfVector = normalize(direction - normalize(position));\n"
    "  float specular = diffuse * pow(max(dot(normal, halfVector), 0.0), 48.0);\n"
    "  return tint * (albedo * diffuse + 0.35 * specular) / (1.0 + dot(toLight, toLight));\n"
    "}\n"
    "\n"
    "void main() {\n"
    "  float depth = texture2D(depthMap, screenUv).r;\n"
    "  vec3 background = mix(vec3(0.010, 0.014, 0.026), vec3(0.055, 0.073, 0.105), screenUv.y);\n"
    "  vec3 color = view == 0 ? background : vec3(0.0);\n"
    "  if (depth < 1.0) {\n"
    "    vec4 clip = vec4(vec3(screenUv, depth) * 2.0 - 1.0, 1.0);\n"
    "    vec4 unprojected = inverseProjection * clip;\n"
    "    vec3 position = unprojected.xyz / unprojected.w;\n"
    "    vec3 albedo = texture2D(albedoMap, screenUv).rgb;\n"
    "    vec3 normal = normalize(texture2D(normalMap, screenUv).xyz);\n"
    "    if (view == 1) {\n"
    "      color = albedo;\n"
    "    } else if (view == 2) {\n"
    "      color = normal * 0.5 + 0.5;\n"
    "    } else if (view == 3) {\n"
    "      color = vec3(clamp(1.0 + position.z / 20.0, 0.0, 1.0));\n"
    "    } else {\n"
    "      color = albedo * 0.13;\n"
    "      color += pointLight(warmLight, vec3(7.0, 2.4, 0.9), position, normal, albedo);\n"
    "      color += pointLight(coolLight, vec3(0.8, 3.6, 8.0), position, normal, albedo);\n"
    "      color = mix(color, background, smoothstep(13.0, 23.0, -position.z));\n"
    "    }\n"
    "  }\n"
    "  gl_FragColor = linearToOutputTexel(vec4(color, 1.0));\n"
    "}\n";

static GthreeMesh *
add_surface (GthreeScene *scene,
             GthreeGeometry *geometry,
             const char *vertex,
             const char *fragment,
             const graphene_vec3_t *albedo,
             float tiles)
{
  GthreeUniformsDefinition definitions[] = {
    { "albedo", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "tiles", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  g_autoptr(GthreeUniforms) uniforms =
                gthree_uniforms_new_from_definitions (definitions, G_N_ELEMENTS (definitions));
  gthree_uniforms_set_vec3 (uniforms, "albedo", albedo);
  gthree_uniforms_set_float (uniforms, "tiles", tiles);

  g_autoptr(GthreeShader) shader = gthree_shader_new (NULL, uniforms, vertex, fragment);
  g_autoptr(GthreeRawShaderMaterial) material = gthree_raw_shader_material_new (shader);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  return mesh;
}

static void
init_geometry (Demo *demo)
{
  const char *version =
      epoxy_is_desktop_gl () ? "#version 330 core\n" : "#version 300 es\nprecision highp float;\n";
  g_autofree char *vertex = g_strconcat (version, geometry_vertex, NULL);
  g_autofree char *fragment = g_strconcat (version, geometry_fragment, NULL);
  g_autoptr(GthreeGeometry) knot_geometry =
                gthree_geometry_new_torus_knot (1.2, 0.36, 144, 24, 2, 3);
  g_autoptr(GthreeGeometry) floor_geometry = gthree_geometry_new_plane (22, 22, 1, 1);
  graphene_vec3_t albedo;

  demo->scene = gthree_scene_new ();
  demo->knot = add_surface (demo->scene, knot_geometry, vertex, fragment,
                            graphene_vec3_init (&albedo, 0.68, 0.50, 0.30), 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (demo->knot), 0, 0.25, 0);
  GthreeMesh *floor = add_surface (demo->scene, floor_geometry, vertex, fragment,
                                   graphene_vec3_init (&albedo, 0.22, 0.25, 0.31), 22);
  gthree_object_set_position_xyz (GTHREE_OBJECT (floor), 0, -1.95, 0);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
}

static GthreeScene *
new_lighting_scene (GthreeUniforms *uniforms)
{
  g_autoptr(GthreeShader) shader =
                gthree_shader_new (NULL, uniforms, fullscreen_vertex, lighting_fragment);
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  gthree_material_set_depth_test (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (material), FALSE);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (mesh), FALSE);

  GthreeScene *scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  return scene;
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
  Demo *demo = user_data;
  gint64 frame_time = gdk_frame_clock_get_frame_time (clock);
  if (demo->start_time == 0)
    demo->start_time = frame_time;
  demo->time = (frame_time - demo->start_time) / (double) G_USEC_PER_SEC;
  gtk_gl_area_queue_render (GTK_GL_AREA (widget));
  return G_SOURCE_CONTINUE;
}

static gboolean
render_gbuffer (Demo *demo, GthreeRenderer *renderer, GError **error)
{
  if (!gthree_renderer_set_render_target (renderer, demo->target, 0, 0, error))
    return FALSE;

  gboolean rendered =
      gthree_renderer_render (renderer, demo->scene, GTHREE_CAMERA (demo->camera), error);
  if (!gthree_renderer_set_render_target (renderer, NULL, 0, 0, rendered ? error : NULL) ||
      !rendered)
    return FALSE;

  /* The lighting shader samples raw depth through a sampler2D. */
  GthreeTexture *depth = gthree_render_target_get_depth_texture (demo->target);
  GLint previous_texture;
  glGetIntegerv (GL_TEXTURE_BINDING_2D, &previous_texture);
  glBindTexture (GL_TEXTURE_2D, gthree_texture_get_gl_texture (depth, renderer));
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
  glBindTexture (GL_TEXTURE_2D, previous_texture);
  return TRUE;
}

static gboolean
render_geometry (GtkGLArea *area, GdkGLContext *context, Demo *demo)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (area));
  if (!renderer)
    return TRUE;

  GthreeCamera *camera = GTHREE_CAMERA (demo->camera);
  int width = gthree_renderer_get_drawing_buffer_width (renderer);
  int height = gthree_renderer_get_drawing_buffer_height (renderer);
  if (width <= 0 || height <= 0)
    return TRUE;

  if (!demo->scene)
    init_geometry (demo);
  if (width != gthree_render_target_get_width (demo->target) ||
      height != gthree_render_target_get_height (demo->target))
    {
      gthree_render_target_set_size (demo->target, width, height);
      gthree_perspective_camera_set_aspect (demo->camera, (float) width / height);
      graphene_matrix_t inverse_projection;
      graphene_matrix_inverse (gthree_camera_get_projection_matrix (camera), &inverse_projection);
      gthree_uniforms_set_matrix4 (demo->lighting, "inverseProjection", &inverse_projection);
    }

  float t = demo->time;
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (demo->knot), 26 + 19 * t, 28 * t, 14 * t);

  g_autoptr(GError) error = NULL;
  if (!render_gbuffer (demo, renderer, &error))
    {
      gtk_gl_area_set_error (area, error);
      return TRUE;
    }

  const graphene_matrix_t *view = gthree_camera_get_world_inverse_matrix (camera);
  graphene_point3d_t warm = { 3.4 * cosf (0.9 * t), 1.8, 3.4 * sinf (0.9 * t) };
  graphene_point3d_t cool = { -3.2 * cosf (0.7 * t), 0.4, 3.2 * sinf (0.7 * t) };
  graphene_vec3_t position;
  graphene_matrix_transform_point3d (view, &warm, &warm);
  graphene_matrix_transform_point3d (view, &cool, &cool);
  graphene_point3d_to_vec3 (&warm, &position);
  gthree_uniforms_set_vec3 (demo->lighting, "warmLight", &position);
  graphene_point3d_to_vec3 (&cool, &position);
  gthree_uniforms_set_vec3 (demo->lighting, "coolLight", &position);
#ifdef USE_GTK4
  int mode = gtk_drop_down_get_selected (GTK_DROP_DOWN (demo->view));
#else
  int mode = gtk_combo_box_get_active (GTK_COMBO_BOX (demo->view));
#endif
  gthree_uniforms_set_int (demo->lighting, "view", mode);

  /* GthreeArea's render handler draws the lighting scene after this callback. */
  gtk_gl_area_attach_buffers (area);
  return FALSE;
}

int
main (int argc, char *argv[])
{
  gboolean done = FALSE;
  GtkWidget *box;
  GtkWidget *window = examples_init ("Deferred lighting", &box, &done);

  const GthreeMemoryFormat formats[] = { GTHREE_MEMORY_FORMAT_R8G8B8A8,
                                         GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT };
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new_with_color_attachments (
      0, 0, formats, G_N_ELEMENTS (formats));
  gthree_render_target_set_stencil_buffer (target, FALSE);
  g_autoptr(GthreeTexture) depth = gthree_texture_new_empty (0, 0, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_set_min_filter (depth, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (depth, GTHREE_FILTER_NEAREST);
  gthree_render_target_set_depth_texture (target, depth);

  GthreeUniformsDefinition definitions[] = {
    { "albedoMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "normalMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "depthMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "inverseProjection", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "warmLight", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "coolLight", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "view", GTHREE_UNIFORM_TYPE_INT, NULL },
  };
  g_autoptr(GthreeUniforms) lighting =
                gthree_uniforms_new_from_definitions (definitions, G_N_ELEMENTS (definitions));
  gthree_uniforms_set_texture (lighting, "albedoMap",
                               gthree_render_target_get_color_texture (target, 0));
  gthree_uniforms_set_texture (lighting, "normalMap",
                               gthree_render_target_get_color_texture (target, 1));
  gthree_uniforms_set_texture (lighting, "depthMap", depth);

  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (39, 1, 0.1, 30);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 4, 3.0, 7.5);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, -0.15, 0);

  g_autoptr(GthreeScene) lighting_scene = new_lighting_scene (lighting);
  g_autoptr(GthreeOrthographicCamera) screen_camera =
                gthree_orthographic_camera_new (-1, 1, 1, -1, 0, 1);
  GtkWidget *area = examples_area_new (lighting_scene, GTHREE_CAMERA (screen_camera));
  gtk_widget_set_vexpand (area, TRUE);
  gtk_box_append (GTK_BOX (box), area);

  const char *views[] = { "Lit", "Albedo", "Normals", "Depth", NULL };
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *label = gtk_label_new_with_mnemonic ("_View");
#ifdef USE_GTK4
  GtkWidget *selector = gtk_drop_down_new_from_strings (views);
#else
  GtkWidget *selector = gtk_combo_box_text_new ();
  for (guint i = 0; views[i]; i++)
    gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (selector), views[i]);
  gtk_combo_box_set_active (GTK_COMBO_BOX (selector), 0);
#endif
  gtk_label_set_mnemonic_widget (GTK_LABEL (label), selector);
  gtk_box_append (GTK_BOX (row), label);
  gtk_box_append (GTK_BOX (row), selector);
  gtk_box_append (GTK_BOX (box), row);

  Demo demo = { .camera = camera, .target = target, .lighting = lighting, .view = selector };
  g_signal_connect (area, "render", G_CALLBACK (render_geometry), &demo);
  gtk_widget_add_tick_callback (area, tick, &demo, NULL);

  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);

  g_clear_object (&demo.scene);
  return EXIT_SUCCESS;
}
