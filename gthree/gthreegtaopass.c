#include <math.h>
#include "gthreepostprocessingprivate.h"
#include "gthreemeshnormalmaterial.h"
#include "gthreeperspectivecamera.h"
#include "gthreeprivate.h"

struct _GthreeGtaoPass {
  GthreePass parent;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreePass *quad;
  GthreeMeshNormalMaterial *normal;
  GthreeShaderMaterial *ao, *denoise, *composite;
  GthreeRenderTarget *gbuffer, *ao_target, *denoise_target;
  GthreeTexture *ao_noise, *denoise_noise;
  int width, height;
  float radius, intensity, thickness, denoise_radius;
  GthreeGtaoOutput output;
};
typedef struct {
  GthreePassClass parent_class;
} GthreeGtaoPassClass;
G_DEFINE_TYPE (GthreeGtaoPass, gthree_gtao_pass, GTHREE_TYPE_PASS)

static GthreeTexture *
noise_texture (gboolean magic)
{
  const int square[25] = { 17, 24, 1,  8,  15, 23, 5, 7,  14, 16, 4, 6, 13,
                           20, 22, 10, 12, 19, 21, 3, 11, 18, 25, 2, 9 };
  int size = magic ? 5 : 64;
  guint8 *pixels = g_malloc (size * size * 4);
  guint32 seed = 0x9e3779b9;
  for (int i = 0; i < size * size; i++)
    if (magic)
      {
        double angle = 2 * G_PI * square[i] / 25;
        pixels[4 * i] = (cos (angle) * 0.5 + 0.5) * 255;
        pixels[4 * i + 1] = (sin (angle) * 0.5 + 0.5) * 255;
        pixels[4 * i + 2] = 127;
        pixels[4 * i + 3] = 255;
      }
    else
      for (int c = 0; c < 4; c++)
        {
          seed ^= seed << 13;
          seed ^= seed >> 17;
          seed ^= seed << 5;
          pixels[4 * i + c] = seed >> 24;
        }
  g_autoptr(GBytes) bytes = g_bytes_new_take (pixels, size * size * 4);
  GthreeTexture *texture =
      gthree_texture_new_from_bytes (bytes, size, size, size * 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (texture, GTHREE_FILTER_NEAREST);
  gthree_texture_set_wrap_s (texture, GTHREE_WRAPPING_REPEAT);
  gthree_texture_set_wrap_t (texture, GTHREE_WRAPPING_REPEAT);
  return texture;
}

static void
gtao_resize (GthreePass *base, int width, int height)
{
  GthreeGtaoPass *pass = GTHREE_GTAO_PASS (base);
  pass->width = MAX (1, width);
  pass->height = MAX (1, height);
  gthree_render_target_set_size (pass->gbuffer, pass->width, pass->height);
  gthree_render_target_set_size (pass->ao_target, pass->width, pass->height);
  gthree_render_target_set_size (pass->denoise_target, pass->width, pass->height);
  graphene_vec2_t resolution;
  graphene_vec2_init (&resolution, pass->width, pass->height);
  gthree_uniforms_setq_vec2 (gthree_postprocessing_uniforms (pass->ao), GTHREE_QUARK (resolution),
                             &resolution);
  gthree_uniforms_setq_vec2 (gthree_postprocessing_uniforms (pass->denoise),
                             GTHREE_QUARK (resolution), &resolution);
}

static void
gtao_render (GthreePass *base,
             GthreeRenderer *renderer,
             GthreeRenderTarget *write,
             GthreeRenderTarget *read,
             float delta,
             gboolean screen,
             gboolean mask)
{
  GthreeGtaoPass *pass = GTHREE_GTAO_PASS (base);
  if (pass->width != gthree_render_target_get_width (read) ||
      pass->height != gthree_render_target_get_height (read))
    gtao_resize (base, gthree_render_target_get_width (read),
                 gthree_render_target_get_height (read));
  graphene_vec3_t normal_clear;
  graphene_vec3_init (&normal_clear, 0.5, 0.5, 1);
  if (!gthree_postprocessing_render_scene (renderer, pass->scene, pass->camera,
                                           GTHREE_MATERIAL (pass->normal), pass->gbuffer,
                                           &normal_clear, NULL, FALSE))
    return;

  const graphene_matrix_t *projection = gthree_camera_get_projection_matrix (pass->camera);
  graphene_matrix_t inverse;
  if (!graphene_matrix_inverse (projection, &inverse))
    return;
  const char *perspective = GTHREE_IS_PERSPECTIVE_CAMERA (pass->camera) ? "1" : "0";
  GthreeShaderMaterial *materials[] = { pass->ao, pass->denoise, pass->composite };
  for (guint i = 0; i < G_N_ELEMENTS (materials); i++)
    {
      GthreeUniforms *uniforms = gthree_postprocessing_uniforms (materials[i]);
      gthree_shader_set_define (gthree_shader_material_get_shader (materials[i]),
                                "PERSPECTIVE_CAMERA", perspective);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraNear),
                                  gthree_camera_get_near (pass->camera));
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (cameraFar),
                                  gthree_camera_get_far (pass->camera));
      gthree_uniforms_setq_matrix4 (uniforms, GTHREE_QUARK (cameraProjectionMatrix), projection);
      gthree_uniforms_setq_matrix4 (uniforms, GTHREE_QUARK (cameraProjectionMatrixInverse),
                                    &inverse);
      gthree_uniforms_setq_matrix4 (uniforms, GTHREE_QUARK (cameraWorldMatrix),
                                    gthree_object_get_world_matrix (GTHREE_OBJECT (pass->camera)));
    }
  GthreeUniforms *ao = gthree_postprocessing_uniforms (pass->ao);
  gthree_uniforms_setq_float (ao, GTHREE_QUARK (radius), pass->radius);
  gthree_uniforms_setq_float (ao, GTHREE_QUARK (thickness), pass->thickness);
  if (!gthree_postprocessing_draw (pass->quad, pass->ao, renderer, pass->ao_target))
    return;
  gthree_uniforms_setq_float (gthree_postprocessing_uniforms (pass->denoise), GTHREE_QUARK (radius),
                              pass->denoise_radius);
  if (!gthree_postprocessing_draw (pass->quad, pass->denoise, renderer, pass->denoise_target))
    return;
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->composite);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read));
  gthree_uniforms_setq_texture (
      uniforms, GTHREE_QUARK (tAO),
      gthree_render_target_get_texture (
          pass->output == GTHREE_GTAO_OUTPUT_AO ? pass->ao_target : pass->denoise_target));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (intensity), pass->intensity);
  gthree_uniforms_setq_int (uniforms, GTHREE_QUARK (outputMode), pass->output);
  gthree_postprocessing_draw (pass->quad, pass->composite, renderer, screen ? NULL : write);
}

static void
gthree_gtao_pass_init (GthreeGtaoPass *pass)
{
  GthreeUniformsDefinition ao[] = {
    { "tNormal", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tNoise", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "resolution", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "cameraNear", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "cameraFar", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "cameraProjectionMatrix", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "cameraProjectionMatrixInverse", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "cameraWorldMatrix", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "radius", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "distanceExponent", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "thickness", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "distanceFallOff", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "scale", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  GthreeUniformsDefinition denoise[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tNormal", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tNoise", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "resolution", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "cameraProjectionMatrixInverse", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "lumaPhi", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "depthPhi", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "normalPhi", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "radius", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "index", GTHREE_UNIFORM_TYPE_INT, NULL },
  };
  GthreeUniformsDefinition composite[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tAO", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tNormal", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tDepth", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "intensity", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "cameraNear", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "cameraFar", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "outputMode", GTHREE_UNIFORM_TYPE_INT, NULL },
  };
  pass->radius = 0.25;
  pass->intensity = pass->thickness = 1;
  pass->denoise_radius = 8;
  pass->quad = gthree_fullscreen_quad_pass_new (NULL);
  pass->normal = gthree_mesh_normal_material_new ();
  gthree_material_set_blend_mode (GTHREE_MATERIAL (pass->normal), GTHREE_BLEND_NO, 0, 0, 0);
  gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (pass->normal), TRUE);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (pass->normal), TRUE);
  gthree_mesh_material_set_morph_normals (GTHREE_MESH_MATERIAL (pass->normal), TRUE);
  pass->gbuffer = gthree_postprocessing_scene_target (1, 1);
  pass->ao_target = gthree_postprocessing_target (1, 1);
  pass->denoise_target = gthree_postprocessing_target (1, 1);
  pass->ao_noise = noise_texture (TRUE);
  pass->denoise_noise = noise_texture (FALSE);
  pass->ao = gthree_postprocessing_material ("gtao", "gtao_frag.glsl", ao, G_N_ELEMENTS (ao));
  pass->denoise = gthree_postprocessing_material ("gtao_denoise", "gtao_denoise_frag.glsl", denoise,
                                                  G_N_ELEMENTS (denoise));
  pass->composite = gthree_postprocessing_material ("gtao_composite", "gtao_composite_frag.glsl",
                                                    composite, G_N_ELEMENTS (composite));
  GthreeShaderMaterial *materials[] = { pass->ao, pass->denoise };
  for (guint i = 0; i < G_N_ELEMENTS (materials); i++)
    {
      GthreeShader *shader = gthree_shader_material_get_shader (materials[i]);
      gthree_shader_set_define (shader, "SAMPLES", "16");
      gthree_shader_set_define (shader, "NORMAL_VECTOR_TYPE", "1");
      gthree_shader_set_define (shader, "DEPTH_SWIZZLING", "x");
      gthree_shader_set_define (shader, "DEPTH_VALUE_SOURCE", "0");
      gthree_shader_set_define (shader, "SCREEN_SPACE_RADIUS", "0");
      gthree_shader_set_define (shader, "SCENE_CLIP_BOX", "0");
    }
  GString *vectors = g_string_new ("vec3[SAMPLES](");
  for (int i = 0; i < 16; i++)
    {
      char x[G_ASCII_DTOSTR_BUF_SIZE], y[G_ASCII_DTOSTR_BUF_SIZE], z[G_ASCII_DTOSTR_BUF_SIZE];
      double angle = 4 * G_PI * i / 16;
      double radius = pow (i / 15., 2);
      g_string_append_printf (vectors, "vec3(%s,%s,%s)%s",
                              g_ascii_dtostr (x, sizeof x, cos (angle)),
                              g_ascii_dtostr (y, sizeof y, sin (angle)),
                              g_ascii_dtostr (z, sizeof z, radius), i == 15 ? ")" : ",");
    }
  gthree_shader_set_define (gthree_shader_material_get_shader (pass->denoise), "SAMPLE_VECTORS",
                            vectors->str);
  g_string_free (vectors, TRUE);
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->ao);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (distanceExponent), 1);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (distanceFallOff), 1);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (scale), 1);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tNoise), pass->ao_noise);
  uniforms = gthree_postprocessing_uniforms (pass->denoise);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (pass->ao_target));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tNoise), pass->denoise_noise);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (lumaPhi), 10);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (depthPhi), 2);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (normalPhi), 3);
  GthreeShaderMaterial *all[] = { pass->ao, pass->denoise, pass->composite };
  for (guint i = 0; i < G_N_ELEMENTS (all); i++)
    {
      uniforms = gthree_postprocessing_uniforms (all[i]);
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tNormal),
                                    gthree_render_target_get_texture (pass->gbuffer));
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDepth),
                                    gthree_render_target_get_depth_texture (pass->gbuffer));
    }
  gtao_resize (GTHREE_PASS (pass), 1, 1);
}

static void
gtao_finalize (GObject *object)
{
  GthreeGtaoPass *pass = GTHREE_GTAO_PASS (object);
  g_clear_object (&pass->quad);
  g_clear_object (&pass->scene);
  g_clear_object (&pass->camera);
  g_clear_object (&pass->normal);
  g_clear_object (&pass->ao);
  g_clear_object (&pass->denoise);
  g_clear_object (&pass->composite);
  g_clear_object (&pass->gbuffer);
  g_clear_object (&pass->ao_target);
  g_clear_object (&pass->denoise_target);
  g_clear_object (&pass->ao_noise);
  g_clear_object (&pass->denoise_noise);
  G_OBJECT_CLASS (gthree_gtao_pass_parent_class)->finalize (object);
}

static void
gthree_gtao_pass_class_init (GthreeGtaoPassClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gtao_finalize;
  GTHREE_PASS_CLASS (klass)->render = gtao_render;
  GTHREE_PASS_CLASS (klass)->set_size = gtao_resize;
}

/**
 * gthree_gtao_pass_new:
 * @scene: scene to evaluate
 * @camera: camera to evaluate
 *
 * Computes ground-truth ambient occlusion from a normal/depth prepass and
 * applies edge-aware Poisson denoising. Radius and thickness use scene units.
 * Add after the scene render pass and before bloom and output conversion.
 *
 * Returns: (transfer full): an ambient occlusion pass
 */
GthreePass *
gthree_gtao_pass_new (GthreeScene *scene, GthreeCamera *camera)
{
  GthreeGtaoPass *pass = g_object_new (GTHREE_TYPE_GTAO_PASS, NULL);
  pass->scene = g_object_ref (scene);
  pass->camera = g_object_ref (camera);
  return GTHREE_PASS (pass);
}

float
gthree_gtao_pass_get_radius (GthreeGtaoPass *pass)
{
  return pass->radius;
}
float
gthree_gtao_pass_get_blend_intensity (GthreeGtaoPass *pass)
{
  return pass->intensity;
}
float
gthree_gtao_pass_get_thickness (GthreeGtaoPass *pass)
{
  return pass->thickness;
}
float
gthree_gtao_pass_get_denoise_radius (GthreeGtaoPass *pass)
{
  return pass->denoise_radius;
}
GthreeGtaoOutput
gthree_gtao_pass_get_output (GthreeGtaoPass *pass)
{
  return pass->output;
}
void
gthree_gtao_pass_set_radius (GthreeGtaoPass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->radius = value;
}
void
gthree_gtao_pass_set_blend_intensity (GthreeGtaoPass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= 1);
  pass->intensity = value;
}
void
gthree_gtao_pass_set_thickness (GthreeGtaoPass *pass, float value)
{
  g_return_if_fail (value > 0 && value <= G_MAXFLOAT);
  pass->thickness = value;
}
void
gthree_gtao_pass_set_denoise_radius (GthreeGtaoPass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->denoise_radius = value;
}
void
gthree_gtao_pass_set_output (GthreeGtaoPass *pass, GthreeGtaoOutput value)
{
  g_return_if_fail (value >= GTHREE_GTAO_OUTPUT_COMPOSITE && value <= GTHREE_GTAO_OUTPUT_DEPTH);
  pass->output = value;
}
