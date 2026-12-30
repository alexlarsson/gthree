#include <stdlib.h>
#include <gtk/gtk.h>

#include <epoxy/gl.h>

#include <gthree/gthree.h>
#include "utils.h"

GPtrArray *effects;
int output_samples;
GthreeScene *scene;
GthreeMesh *mesh;
GthreePerspectiveCamera *camera;
GthreeMesh *wire;
GthreeMesh *mesh2;
GthreeScene *scene2;
GthreePerspectiveCamera *camera2;
GthreeMesh *glow_mesh, *occluder, *reflective_floor;
GtkWidget *ao_check, *outline_check, *bokeh_check, *ssr_check;
gboolean animate = TRUE;
float exposure = 1;
GthreeToneMapping tone_mapping = GTHREE_TONE_MAPPING_AGX;
static const struct {
  const char *name;
  GthreeToneMapping mapping;
} tone_mappings[] = {
  { "No tone mapping", GTHREE_TONE_MAPPING_NONE },    { "Linear", GTHREE_TONE_MAPPING_LINEAR },
  { "Reinhard", GTHREE_TONE_MAPPING_REINHARD },       { "Cineon", GTHREE_TONE_MAPPING_CINEON },
  { "ACES Filmic", GTHREE_TONE_MAPPING_ACES_FILMIC }, { "AgX", GTHREE_TONE_MAPPING_AGX },
  { "Neutral", GTHREE_TONE_MAPPING_NEUTRAL },
};
GthreePass *unreal_bloom_pass, *gtao_pass, *outline_pass;

GthreePass *background_pass;
GthreePass *psycho_pass;
GthreePass *clear_depth_pass;
GthreePass *render_pass;
GthreePass *render2_pass;
GthreePass *bloom_pass;
GthreePass *greyscale_pass;
GthreePass *fxaa_pass;
GthreePass *bokeh_pass;
GthreePass *ssr_pass;
GthreePass *lut_pass;

static GthreeMesh *
add_surface (GthreeGeometry *geometry, const graphene_vec3_t *color, float x, float y, float z)
{
  g_autoptr(GthreeMeshStandardMaterial) surface = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_color (surface, color);
  gthree_mesh_standard_material_set_roughness (surface, 0.8);
  GthreeMesh *object = gthree_mesh_new (geometry, GTHREE_MATERIAL (surface));
  gthree_object_set_position_xyz (GTHREE_OBJECT (object), x, y, z);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (object));
  return object;
}

void
init_scene (void)
{
  scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_box (80, 80, 80, 1, 1, 1);
  g_autoptr(GthreeTexture) texture = examples_load_texture ("crate.gif", NULL);
  g_autoptr(GthreeMeshStandardMaterial) crate = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_map (crate, texture);
  gthree_mesh_standard_material_set_roughness (crate, 0.65);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (crate));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));

  g_autoptr(GthreeMeshBasicMaterial) wire_material = gthree_mesh_basic_material_new ();
  gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (wire_material), TRUE);
  gthree_mesh_material_set_wireframe_line_width (GTHREE_MESH_MATERIAL (wire_material), 2);
  gthree_mesh_basic_material_set_color (wire_material, yellow ());
  wire = gthree_mesh_new (geometry, GTHREE_MATERIAL (wire_material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (wire), -110, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (wire));

  g_autoptr(GthreeGeometry) sphere_geometry = gthree_geometry_new_sphere (35, 40, 24);
  g_autoptr(GthreeMeshStandardMaterial) emitter = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_color (emitter, orange ());
  gthree_mesh_standard_material_set_emissive_color (emitter, orange ());
  gthree_mesh_standard_material_set_emissive_intensity (emitter, 4);
  glow_mesh = gthree_mesh_new (sphere_geometry, GTHREE_MATERIAL (emitter));
  gthree_object_set_position_xyz (GTHREE_OBJECT (glow_mesh), 100, -5, -5);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (glow_mesh));

  graphene_vec3_t color;
  g_autoptr(GthreeGeometry) floor_geometry = gthree_geometry_new_plane (2000, 2000, 1, 1);
  g_autoptr(GthreeMesh) floor = add_surface (
      floor_geometry, graphene_vec3_init (&color, 0.35, 0.4, 0.48), 0, -40, 0);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
  reflective_floor = floor;
  g_autoptr(GthreeGeometry) block_geometry = gthree_geometry_new_box (30, 50, 30, 1, 1, 1);
  occluder =
      add_surface (block_geometry, graphene_vec3_init (&color, 0.06, 0.22, 0.3), -25, -15, 65);
  g_autoptr(GthreeGeometry) wall_geometry = gthree_geometry_new_plane (2000, 1200, 1, 1);
  g_autoptr(GthreeMesh) wall = add_surface (
      wall_geometry, graphene_vec3_init (&color, 0.22, 0.27, 0.34), 0, 560, -70);
  g_autoptr(GthreeAmbientLight) ambient = gthree_ambient_light_new (white ());
  gthree_light_set_intensity (GTHREE_LIGHT (ambient), 1.2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient));
  g_autoptr(GthreeDirectionalLight) light = gthree_directional_light_new (white (), 3);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 100, 300, 200);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));

  camera = gthree_perspective_camera_new (40, 1, 1, 2000);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 180, 130, 450);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 15, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (camera));
}

void
init_scene2 (void)
{
  GthreeGeometry *geometry;
  GthreeMeshPhongMaterial *material_phong;
  GthreeAmbientLight *ambient_light;
  GthreeDirectionalLight *directional_light;

  geometry = gthree_geometry_new_sphere (40, 40, 16);

  scene2 = gthree_scene_new ();

  material_phong = gthree_mesh_phong_material_new ();
  gthree_mesh_phong_material_set_color (material_phong, orange ());
  gthree_mesh_phong_material_set_specular_color (material_phong, red ());
  gthree_mesh_phong_material_set_shininess (material_phong, 30);

  mesh2 = gthree_mesh_new (geometry, GTHREE_MATERIAL (material_phong));
  gthree_object_set_scale_xyz (GTHREE_OBJECT (mesh2), 1.0, 1.4, 1.0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh2), 40, -20, 0);

  gthree_object_add_child (GTHREE_OBJECT (scene2), GTHREE_OBJECT (mesh2));

  ambient_light = gthree_ambient_light_new (dark_grey ());
  gthree_object_add_child (GTHREE_OBJECT (scene2), GTHREE_OBJECT (ambient_light));
  gthree_light_set_intensity (GTHREE_LIGHT (ambient_light), G_PI);

  directional_light = gthree_directional_light_new (white (), 0.65 * G_PI);
  gthree_object_set_position_xyz (GTHREE_OBJECT (directional_light), 1, 1, -1);
  gthree_object_add_child (GTHREE_OBJECT (scene2), GTHREE_OBJECT (directional_light));

  camera2 = gthree_perspective_camera_new (30, 1, 1, 10000);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera2), 0, 0, 400);
  gthree_object_add_child (GTHREE_OBJECT (scene2), GTHREE_OBJECT (camera2));
}

static const char *vertex_shader = "varying vec2 vUv;\n"
                                   "void main()\n"
                                   "{\n"
                                   "  vUv = uv;\n"
                                   "  vec4 mvPosition = modelViewMatrix * vec4( position, 1.0 );\n"
                                   "  gl_Position = projectionMatrix * mvPosition;\n"
                                   "}\n";

static const char *fragment_psycho_shader =
    "uniform float time;\n"
    "varying vec2 vUv;\n"
    "void main(void)\n"
    "{\n"
    "  vec2 p = -1.0 + 2.0 * vUv;\n"
    "  float a = time*40.0;\n"
    "  float d,e,f,g=1.0/40.0,h,i,r,q;\n"
    "  e=400.0*(p.x*0.5+0.5);\n"
    "  f=400.0*(p.y*0.5+0.5);\n"
    "  i=200.0+sin(e*g+a/150.0)*20.0;\n"
    "  d=200.0+cos(f*g/2.0)*18.0+cos(e*g)*7.0;\n"
    "  r=sqrt(pow(i-e,2.0)+pow(d-f,2.0));\n"
    "  q=f/r;\n"
    "  e=(r*cos(q))-a/2.0;f=(r*sin(q))-a/2.0;\n"
    "  d=sin(e*g)*176.0+sin(e*g)*164.0+r;\n"
    "  h=((f+d)+a/2.0)*g;\n"
    "  i=cos(h+r*p.x/1.3)*(e+e+a)+cos(q*g*6.0)*(r+h/3.0);\n"
    "  h=sin(f*g)*144.0-sin(e*g)*212.0*p.x;\n"
    "  h=(h+(f-e)*q+sin(r-(a+h)/7.0)*10.0+i/4.0)*g;\n"
    "  i+=cos(h*2.3*sin(a/350.0-q))*184.0*sin(q-(r*4.3+a/12.0)*g)+tan(r*g+h)*184.0*cos(r*g+h);\n"
    "  i=mod(i/5.6,256.0)/64.0;\n"
    "  if(i<0.0) i+=4.0;\n"
    "  if(i>=2.0) i=4.0-i;\n"
    "  d=r/350.0;\n"
    "  d+=sin(d*d*8.0)*0.52;\n"
    "  f=(sin(a*g)+1.0)/2.0;\n"
    "  gl_FragColor=vec4(vec3(i/2.0+d/13.0,i,f*i/1.6)*d*p.x*0.5+vec3(i/1.2+d/18.0,i,i/1.3+d/8.0)*d*(1.0-p.x)*0.3,1.0);\n"
    "}\n";

float f1 = 1;
static GthreeUniformsDefinition psycho_shader_uniforms_defs[] = {
  { "time", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
};
static GthreeUniforms *psycho_shader_uniforms;

static const char *fragment_greyscale_shader =
    "uniform sampler2D tDiffuse;\n"
    "varying vec2 vUv;\n"
    "void main(void)\n"
    "{\n"
    "vec4 cTextureScreen = texture2D( tDiffuse, vUv );\n"
    "vec3 cResult = cTextureScreen.rgb;\n"
    "cResult = vec3( cResult.r * 0.3 + cResult.g * 0.59 + cResult.b * 0.11 );\n"
    "gl_FragColor =  vec4(cResult, 1);\n"
    "}\n";

static GthreeUniformsDefinition greyscale_shader_uniforms_defs[] = {
  { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
};
static GthreeUniforms *greyscale_shader_uniforms;

void
init_effects (void)
{
  GthreeShader *psycho_shader, *shader2;

  psycho_shader_uniforms = gthree_uniforms_new_from_definitions (
      psycho_shader_uniforms_defs, G_N_ELEMENTS (psycho_shader_uniforms_defs));
  greyscale_shader_uniforms = gthree_uniforms_new_from_definitions (
      greyscale_shader_uniforms_defs, G_N_ELEMENTS (greyscale_shader_uniforms_defs));
  psycho_shader =
      gthree_shader_new (NULL, psycho_shader_uniforms, vertex_shader, fragment_psycho_shader);
  shader2 =
      gthree_shader_new (NULL, greyscale_shader_uniforms, vertex_shader, fragment_greyscale_shader);

  g_autoptr(GthreeScene) background = gthree_scene_new ();
  gthree_scene_set_background_color (background, black ());
  background_pass = gthree_render_pass_new (background, GTHREE_CAMERA (camera), NULL);
  psycho_pass = gthree_shader_pass_new (psycho_shader, NULL);
  gthree_pass_set_clear (psycho_pass, FALSE);
  gthree_pass_set_enabled (psycho_pass, FALSE);
  bloom_pass = gthree_bloom_pass_new (2, 4.0, 256);
  gthree_pass_set_enabled (bloom_pass, FALSE);
  greyscale_pass = gthree_shader_pass_new (shader2, NULL);
  gthree_pass_set_enabled (greyscale_pass, FALSE);

  clear_depth_pass = gthree_clear_pass_new (NULL);
  gthree_pass_set_clear (clear_depth_pass, FALSE);
  gthree_clear_pass_set_clear_depth (GTHREE_CLEAR_PASS (clear_depth_pass), TRUE);

  render_pass = gthree_render_pass_new (scene, GTHREE_CAMERA (camera), NULL);
  gthree_pass_set_clear (render_pass, FALSE);

  render2_pass = gthree_render_pass_new (scene2, GTHREE_CAMERA (camera2), NULL);
  gthree_pass_set_clear (render2_pass, FALSE);
  gthree_render_pass_set_clear_depth (GTHREE_RENDER_PASS (render2_pass), TRUE);

  gthree_pass_set_enabled (render2_pass, FALSE);
  bokeh_pass = gthree_bokeh_pass_new (scene, GTHREE_CAMERA (camera), 490, 0.25, 16);
  gthree_pass_set_enabled (bokeh_pass, FALSE);
  ssr_pass = gthree_ssr_pass_new (scene, GTHREE_CAMERA (camera));
  gthree_ssr_pass_add_reflector (GTHREE_SSR_PASS (ssr_pass), reflective_floor);
  gthree_pass_set_enabled (ssr_pass, FALSE);
  unreal_bloom_pass = gthree_unreal_bloom_pass_new (0.25, 0.3, 1.2);
  gtao_pass = gthree_gtao_pass_new (scene, GTHREE_CAMERA (camera));
  outline_pass = gthree_outline_pass_new (scene, GTHREE_CAMERA (camera));
  gthree_outline_pass_add_selected_object (GTHREE_OUTLINE_PASS (outline_pass),
                                           GTHREE_OBJECT (mesh));
  gthree_outline_pass_set_visible_edge_color (GTHREE_OUTLINE_PASS (outline_pass), cyan ());
  gthree_outline_pass_set_hidden_edge_color (GTHREE_OUTLINE_PASS (outline_pass), orange ());
  effects = g_ptr_array_new_with_free_func (g_object_unref);

  g_ptr_array_add (effects, background_pass);
  g_ptr_array_add (effects, psycho_pass);
  g_ptr_array_add (effects, clear_depth_pass);
  g_ptr_array_add (effects, render_pass);
  g_ptr_array_add (effects, gtao_pass);
  g_ptr_array_add (effects, ssr_pass);
  g_ptr_array_add (effects, outline_pass);
  g_ptr_array_add (effects, bokeh_pass);
  g_ptr_array_add (effects, bloom_pass);
  g_ptr_array_add (effects, render2_pass);
  g_ptr_array_add (effects, unreal_bloom_pass);
  g_ptr_array_add (effects, greyscale_pass);
  static const char warm_lut[] =
      "TITLE \"Warm\"\n"
      "LUT_3D_SIZE 2\n"
      "LUT_3D_INPUT_RANGE 0 4\n"
      "0.01 0.004 0.001\n"
      "4.6 0.15 0.03\n"
      "0.25 3.9 0.01\n"
      "4.8 4.05 0.04\n"
      "0.08 0.04 2.9\n"
      "4.65 0.19 2.93\n"
      "0.3 3.95 2.91\n"
      "5 4.1 3\n";
  g_autoptr(GBytes) lut_data = g_bytes_new_static (warm_lut, sizeof warm_lut - 1);
  g_autoptr(GError) error = NULL;
  lut_pass = gthree_lut_pass_new_from_cube (lut_data, 0.8, &error);
  if (!lut_pass)
    g_error ("%s", error->message);
  gthree_pass_set_enabled (lut_pass, FALSE);
  g_ptr_array_add (effects, lut_pass);
  fxaa_pass = gthree_fxaa_pass_new ();
  gthree_pass_set_enabled (fxaa_pass, FALSE);
  g_ptr_array_add (effects, fxaa_pass);
  g_object_unref (psycho_shader);
  g_object_unref (shader2);
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *frame_clock, gpointer user_data)
{
  static gint64 previous_time;
  static float animation_time;
  gint64 frame_time = gdk_frame_clock_get_frame_time (frame_clock);
  float frame_delta =
      previous_time ? MIN (0.1, (frame_time - previous_time) / (double) G_USEC_PER_SEC) : 0;
  previous_time = frame_time;
  if (animate)
    animation_time += frame_delta;
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (mesh), 0, animation_time * 20, 0);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (wire), 0, -animation_time * 30, 0);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (mesh2), animation_time * 20, animation_time * 10,
                                  0);
  gthree_uniforms_set_float (psycho_shader_uniforms, "time", animation_time);

  GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (widget));
  if (renderer)
    {
      gthree_renderer_set_tone_mapping (renderer, tone_mapping);
      gthree_renderer_set_tone_mapping_exposure (renderer, exposure);
    }
  gtk_widget_queue_draw (widget);

  return G_SOURCE_CONTINUE;
}

static void
resize_area (GthreeArea *area, gint width, gint height, gpointer data)
{
  float aspect = (float) MAX (1, width) / MAX (1, height);
  gthree_perspective_camera_set_aspect (camera, aspect);
  gthree_perspective_camera_set_aspect (camera2, aspect);
}

static void
renderer_changed (GthreeArea *area, GParamSpec *pspec, gpointer data)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (area);
  if (renderer == NULL)
    return;
  gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_HALF_FLOAT);
  gthree_renderer_set_output_buffer_samples (renderer, output_samples);
  gthree_renderer_set_effects (renderer, effects);
  gthree_renderer_set_tone_mapping (renderer, tone_mapping);
  gthree_renderer_set_tone_mapping_exposure (renderer, exposure);
}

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
add_check (GtkWidget *box, const char *label, gboolean active, GCallback callback, gpointer data)
{
  GtkWidget *check = gtk_check_button_new_with_label (label);
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), active);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), active);
#endif
  gtk_box_append (GTK_BOX (box), check);
  g_signal_connect (check, "toggled", callback, data);
  return check;
}

static void
pass_toggled (GtkWidget *check, GthreePass *pass)
{
  gthree_pass_set_enabled (pass, check_active (check));
}

static void
samples_changed (GtkComboBox *combo, gpointer data)
{
  const int samples[] = { 0, 2, 4, 8 };
  int selected = gtk_combo_box_get_active (combo);
  if (selected >= 0)
    {
      output_samples = samples[selected];
      GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (data));
      if (renderer)
        gthree_renderer_set_output_buffer_samples (renderer, output_samples);
    }
}

static void
scene_toggled (GtkWidget *check, gpointer data)
{
  gboolean enabled = check_active (check);
  gthree_pass_set_enabled (render_pass, enabled);
  gthree_pass_set_enabled (gtao_pass, enabled && check_active (ao_check));
  gthree_pass_set_enabled (outline_pass, enabled && check_active (outline_check));
  gthree_pass_set_enabled (bokeh_pass, enabled && check_active (bokeh_check));
  gthree_pass_set_enabled (ssr_pass, enabled && check_active (ssr_check));
}

static void
ao_toggled (GtkWidget *check, gpointer data)
{
  gthree_pass_set_enabled (gtao_pass, check_active (check) && render_pass->enabled);
}

static void
outline_toggled (GtkWidget *check, gpointer data)
{
  gthree_pass_set_enabled (outline_pass, check_active (check) && render_pass->enabled);
}

static void
bokeh_toggled (GtkWidget *check, gpointer data)
{
  gthree_pass_set_enabled (bokeh_pass, check_active (check) && render_pass->enabled);
}

static void
ssr_toggled (GtkWidget *check, gpointer data)
{
  gthree_pass_set_enabled (ssr_pass, check_active (check) && render_pass->enabled);
}

static void
selection_toggled (GtkWidget *check, GthreeObject *object)
{
  if (check_active (check))
    gthree_outline_pass_add_selected_object (GTHREE_OUTLINE_PASS (outline_pass), object);
  else
    gthree_outline_pass_remove_selected_object (GTHREE_OUTLINE_PASS (outline_pass), object);
}

static void
occluder_toggled (GtkWidget *check, gpointer data)
{
  gthree_object_set_visible (GTHREE_OBJECT (occluder), check_active (check));
}

static void
animate_toggled (GtkWidget *check, gpointer data)
{
  animate = check_active (check);
}

typedef enum {
  EXPOSURE,
  BLOOM_STRENGTH,
  BLOOM_RADIUS,
  BLOOM_THRESHOLD,
  AO_RADIUS,
  AO_INTENSITY,
  AO_THICKNESS,
  AO_DENOISE,
  OUTLINE_STRENGTH,
  OUTLINE_THICKNESS,
  OUTLINE_GLOW,
  OUTLINE_PULSE,
  BOKEH_FOCUS,
  BOKEH_APERTURE,
  BOKEH_MAX_BLUR,
  SSR_OPACITY,
  SSR_DISTANCE,
  SSR_THICKNESS,
  LUT_INTENSITY
} Control;

static void
value_changed (GtkRange *range, gpointer data)
{
  float value = gtk_range_get_value (range);
  GthreeUnrealBloomPass *bloom = GTHREE_UNREAL_BLOOM_PASS (unreal_bloom_pass);
  GthreeGtaoPass *ao = GTHREE_GTAO_PASS (gtao_pass);
  GthreeOutlinePass *outline = GTHREE_OUTLINE_PASS (outline_pass);
  switch (GPOINTER_TO_INT (data))
    {
    case EXPOSURE:
      exposure = value;
      break;
    case BLOOM_STRENGTH:
      gthree_unreal_bloom_pass_set_strength (bloom, value);
      break;
    case BLOOM_RADIUS:
      gthree_unreal_bloom_pass_set_radius (bloom, value);
      break;
    case BLOOM_THRESHOLD:
      gthree_unreal_bloom_pass_set_threshold (bloom, value);
      break;
    case AO_RADIUS:
      gthree_gtao_pass_set_radius (ao, value);
      break;
    case AO_INTENSITY:
      gthree_gtao_pass_set_blend_intensity (ao, value);
      break;
    case AO_THICKNESS:
      gthree_gtao_pass_set_thickness (ao, value);
      break;
    case AO_DENOISE:
      gthree_gtao_pass_set_denoise_radius (ao, value);
      break;
    case OUTLINE_STRENGTH:
      gthree_outline_pass_set_edge_strength (outline, value);
      break;
    case OUTLINE_THICKNESS:
      gthree_outline_pass_set_edge_thickness (outline, value);
      break;
    case OUTLINE_GLOW:
      gthree_outline_pass_set_edge_glow (outline, value);
      break;
    case OUTLINE_PULSE:
      gthree_outline_pass_set_pulse_period (outline, value);
      break;
    case BOKEH_FOCUS:
      gthree_bokeh_pass_set_focus (GTHREE_BOKEH_PASS (bokeh_pass), value);
      break;
    case BOKEH_APERTURE:
      gthree_bokeh_pass_set_aperture (GTHREE_BOKEH_PASS (bokeh_pass), value);
      break;
    case BOKEH_MAX_BLUR:
      gthree_bokeh_pass_set_max_blur (GTHREE_BOKEH_PASS (bokeh_pass), value);
      break;
    case SSR_OPACITY:
      gthree_ssr_pass_set_opacity (GTHREE_SSR_PASS (ssr_pass), value);
      break;
    case SSR_DISTANCE:
      gthree_ssr_pass_set_max_distance (GTHREE_SSR_PASS (ssr_pass), value);
      break;
    case SSR_THICKNESS:
      gthree_ssr_pass_set_thickness (GTHREE_SSR_PASS (ssr_pass), value);
      break;
    case LUT_INTENSITY:
      gthree_lut_pass_set_intensity (GTHREE_LUT_PASS (lut_pass), value);
      break;
    }
}

static void
add_slider (GtkWidget *box,
            const char *label,
            Control control,
            double lower,
            double upper,
            double step,
            double value)
{
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *text = gtk_label_new (label);
  gtk_widget_set_size_request (text, 80, -1);
  gtk_label_set_xalign (GTK_LABEL (text), 0);
  gtk_box_append (GTK_BOX (row), text);
  GtkWidget *scale = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, lower, upper, step);
  gtk_widget_set_hexpand (scale, TRUE);
  gtk_scale_set_draw_value (GTK_SCALE (scale), TRUE);
  gtk_scale_set_digits (GTK_SCALE (scale), step >= 1 ? 0 : 2);
  gtk_scale_set_value_pos (GTK_SCALE (scale), GTK_POS_RIGHT);
  gtk_range_set_value (GTK_RANGE (scale), value);
  g_signal_connect (scale, "value-changed", G_CALLBACK (value_changed), GINT_TO_POINTER (control));
  value_changed (GTK_RANGE (scale), GINT_TO_POINTER (control));
  gtk_box_append (GTK_BOX (row), scale);
  gtk_box_append (GTK_BOX (box), row);
}

static void
ao_output_changed (GtkComboBox *combo, gpointer data)
{
  int output = gtk_combo_box_get_active (combo);
  if (output >= 0)
    gthree_gtao_pass_set_output (GTHREE_GTAO_PASS (gtao_pass), output);
}

static void
tone_changed (GtkComboBox *combo, gpointer data)
{
  int selected = gtk_combo_box_get_active (combo);
  if (selected >= 0 && selected < G_N_ELEMENTS (tone_mappings))
    tone_mapping = tone_mappings[selected].mapping;
}

static GtkWidget *
add_section (GtkWidget *sidebar, const char *title)
{
  gtk_box_append (GTK_BOX (sidebar), gtk_separator_new (GTK_ORIENTATION_HORIZONTAL));
  GtkWidget *label = gtk_label_new (title);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_box_append (GTK_BOX (sidebar), label);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  gtk_box_append (GTK_BOX (sidebar), box);
  return box;
}

int
main (int argc, char *argv[])
{
  GtkWidget *window, *box, *area;
  gboolean done = FALSE;
  window = examples_init ("Postprocessing", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 1120, 780);
  init_scene ();
  init_scene2 ();
  init_effects ();
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_vexpand (content, TRUE);
  gtk_box_append (GTK_BOX (box), content);
  area = examples_area_new (scene, GTHREE_CAMERA (camera));
  g_signal_connect (area, "resize", G_CALLBACK (resize_area), NULL);
  g_signal_connect (area, "notify::renderer", G_CALLBACK (renderer_changed), NULL);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
  gtk_widget_set_size_request (area, 400, 300);
  gtk_box_append (GTK_BOX (content), area);
  gtk_widget_add_tick_callback (area, tick, NULL, NULL);

#ifdef USE_GTK4
  GtkWidget *scroll = gtk_scrolled_window_new ();
#else
  GtkWidget *scroll = gtk_scrolled_window_new (NULL, NULL);
#endif
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER,
                                  GTK_POLICY_AUTOMATIC);
  gtk_widget_set_size_request (scroll, 300, -1);
  gtk_widget_set_hexpand (scroll, FALSE);
  GtkWidget *sidebar = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
#ifdef USE_GTK4
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), sidebar);
#else
  gtk_container_add (GTK_CONTAINER (scroll), sidebar);
#endif
  gtk_box_append (GTK_BOX (content), scroll);
  add_check (sidebar, "Animate", TRUE, G_CALLBACK (animate_toggled), NULL);
  GtkWidget *settings = add_section (sidebar, "Antialiasing");
  GtkWidget *combo = gtk_combo_box_text_new ();
  const char *samples[] = { "MSAA off", "MSAA 2×", "MSAA 4×", "MSAA 8×" };
  for (int i = 0; i < G_N_ELEMENTS (samples); i++)
    gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), samples[i]);
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), 0);
  g_signal_connect (combo, "changed", G_CALLBACK (samples_changed), area);
  gtk_box_append (GTK_BOX (settings), combo);
  add_check (settings, "FXAA", FALSE, G_CALLBACK (pass_toggled), fxaa_pass);
  settings = add_section (sidebar, "HDR output");
  combo = gtk_combo_box_text_new ();
  for (int i = 0; i < G_N_ELEMENTS (tone_mappings); i++)
    {
      gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), tone_mappings[i].name);
      if (tone_mappings[i].mapping == tone_mapping)
        gtk_combo_box_set_active (GTK_COMBO_BOX (combo), i);
    }
  g_signal_connect (combo, "changed", G_CALLBACK (tone_changed), NULL);
  gtk_box_append (GTK_BOX (settings), combo);
  add_slider (settings, "Exposure", EXPOSURE, 0.1, 3, 0.05, 1);

  settings = add_section (sidebar, "Ambient occlusion (GTAO)");
  ao_check = add_check (settings, "GTAO", TRUE, G_CALLBACK (ao_toggled), NULL);
  add_slider (settings, "Radius", AO_RADIUS, 1, 80, 1, 25);
  add_slider (settings, "Intensity", AO_INTENSITY, 0, 1, 0.05, 1);
  add_slider (settings, "Thickness", AO_THICKNESS, 1, 120, 1, 60);
  add_slider (settings, "Denoise", AO_DENOISE, 0, 16, 1, 8);
  combo = gtk_combo_box_text_new ();
  const char *views[] = { "Composite", "Raw AO", "Denoised AO", "Normals", "Depth" };
  for (int i = 0; i < G_N_ELEMENTS (views); i++)
    gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), views[i]);
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), 0);
  g_signal_connect (combo, "changed", G_CALLBACK (ao_output_changed), NULL);
  gtk_box_append (GTK_BOX (settings), combo);

  settings = add_section (sidebar, "Unreal bloom");
  add_check (settings, "HDR bloom", TRUE, G_CALLBACK (pass_toggled), unreal_bloom_pass);
  add_slider (settings, "Strength", BLOOM_STRENGTH, 0, 3, 0.05, 0.25);
  add_slider (settings, "Radius", BLOOM_RADIUS, 0, 1, 0.05, 0.3);
  add_slider (settings, "Threshold", BLOOM_THRESHOLD, 0, 4, 0.05, 1.2);

  settings = add_section (sidebar, "Object outlines");
  outline_check = add_check (settings, "Outline", TRUE, G_CALLBACK (outline_toggled), NULL);
  add_slider (settings, "Strength", OUTLINE_STRENGTH, 0, 8, 0.1, 3);
  add_slider (settings, "Thickness", OUTLINE_THICKNESS, 0, 4, 0.1, 1);
  add_slider (settings, "Glow", OUTLINE_GLOW, 0, 3, 0.1, 0);
  add_slider (settings, "Pulse (s)", OUTLINE_PULSE, 0, 4, 0.1, 0);
  add_check (settings, "Select crate", TRUE, G_CALLBACK (selection_toggled), mesh);
  add_check (settings, "Select wire cube", FALSE, G_CALLBACK (selection_toggled), wire);
  add_check (settings, "Select emissive sphere", FALSE, G_CALLBACK (selection_toggled), glow_mesh);
  add_check (settings, "Show occluder", TRUE, G_CALLBACK (occluder_toggled), NULL);
  gtk_box_append (GTK_BOX (settings), gtk_label_new ("Visible: cyan  /  Hidden: orange"));

  settings = add_section (sidebar, "Depth of field");
  bokeh_check = add_check (settings, "Bokeh", FALSE, G_CALLBACK (bokeh_toggled), NULL);
  add_slider (settings, "Focus", BOKEH_FOCUS, 250, 750, 1, 490);
  add_slider (settings, "Aperture", BOKEH_APERTURE, 0, 0.7, 0.01, 0.25);
  add_slider (settings, "Blur limit", BOKEH_MAX_BLUR, 0, 32, 1, 16);

  settings = add_section (sidebar, "Screen-space reflections");
  ssr_check = add_check (settings, "Reflect on floor", FALSE, G_CALLBACK (ssr_toggled), NULL);
  add_slider (settings, "Opacity", SSR_OPACITY, 0, 1, 0.05, 0.7);
  add_slider (settings, "Distance", SSR_DISTANCE, 50, 800, 1, 550);
  add_slider (settings, "Thickness", SSR_THICKNESS, 1, 30, 0.5, 6);

  settings = add_section (sidebar, "Color grading");
  add_check (settings, "Warm LUT", FALSE, G_CALLBACK (pass_toggled), lut_pass);
  add_slider (settings, "Intensity", LUT_INTENSITY, 0, 1, 0.05, 0.8);

  GtkWidget *expander = gtk_expander_new ("Other passes");
  settings = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
#ifdef USE_GTK4
  gtk_expander_set_child (GTK_EXPANDER (expander), settings);
#else
  gtk_container_add (GTK_CONTAINER (expander), settings);
#endif
  gtk_box_append (GTK_BOX (sidebar), expander);
  add_check (settings, "Main scene", TRUE, G_CALLBACK (scene_toggled), NULL);
  add_check (settings, "Overlay scene", FALSE, G_CALLBACK (pass_toggled), render2_pass);
  add_check (settings, "Psychedelic background", FALSE, G_CALLBACK (pass_toggled), psycho_pass);
  add_check (settings, "Classic bloom", FALSE, G_CALLBACK (pass_toggled), bloom_pass);
  add_check (settings, "Greyscale", FALSE, G_CALLBACK (pass_toggled), greyscale_pass);
  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_ptr_array_unref (effects);
  return EXIT_SUCCESS;
}
