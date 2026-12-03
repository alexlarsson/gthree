#include "gthreeprivate.h"
#include <math.h>
#include "gthreepostprocessingprivate.h"

#define N_MIPS 5

struct _GthreeUnrealBloomPass {
  GthreePass parent;
  GthreePass *quad;
  GthreeShaderMaterial *high;
  GthreeShaderMaterial *blur[N_MIPS];
  GthreeShaderMaterial *composite;
  GthreeRenderTarget *bright;
  GthreeRenderTarget *horizontal[N_MIPS];
  GthreeRenderTarget *vertical[N_MIPS];
  int width, height;
  float strength, radius, threshold;
};
typedef struct {
  GthreePassClass parent_class;
} GthreeUnrealBloomPassClass;
G_DEFINE_TYPE (GthreeUnrealBloomPass, gthree_unreal_bloom_pass, GTHREE_TYPE_PASS)

static void
bloom_resize (GthreePass *base, int width, int height)
{
  GthreeUnrealBloomPass *pass = GTHREE_UNREAL_BLOOM_PASS (base);
  pass->width = width;
  pass->height = height;
  width = MAX (1, (width + 1) / 2);
  height = MAX (1, (height + 1) / 2);
  gthree_render_target_set_size (pass->bright, width, height);
  for (int i = 0; i < N_MIPS; i++)
    {
      graphene_vec2_t size;
      gthree_render_target_set_size (pass->horizontal[i], width, height);
      gthree_render_target_set_size (pass->vertical[i], width, height);
      gthree_uniforms_setq_vec2 (gthree_postprocessing_uniforms (pass->blur[i]),
                                 GTHREE_QUARK (invSize),
                                 graphene_vec2_init (&size, 1.f / width, 1.f / height));
      width = MAX (1, (width + 1) / 2);
      height = MAX (1, (height + 1) / 2);
    }
}

static void
bloom_render (GthreePass *base,
              GthreeRenderer *renderer,
              GthreeRenderTarget *write,
              GthreeRenderTarget *read,
              float delta,
              gboolean screen,
              gboolean mask)
{
  GthreeUnrealBloomPass *pass = GTHREE_UNREAL_BLOOM_PASS (base);
  if (pass->width != gthree_render_target_get_width (read) ||
      pass->height != gthree_render_target_get_height (read))
    bloom_resize (base, gthree_render_target_get_width (read),
                  gthree_render_target_get_height (read));
  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->high);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (threshold), pass->threshold);
  if (!gthree_postprocessing_draw (pass->quad, pass->high, renderer, pass->bright))
    return;
  GthreeTexture *input = gthree_render_target_get_texture (pass->bright);
  for (int i = 0; i < N_MIPS; i++)
    {
      graphene_vec2_t direction;
      uniforms = gthree_postprocessing_uniforms (pass->blur[i]);
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (colorTexture), input);
      gthree_uniforms_setq_vec2 (uniforms, GTHREE_QUARK (direction),
                                 graphene_vec2_init (&direction, 1, 0));
      if (!gthree_postprocessing_draw (pass->quad, pass->blur[i], renderer, pass->horizontal[i]))
        return;
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (colorTexture),
                                    gthree_render_target_get_texture (pass->horizontal[i]));
      gthree_uniforms_setq_vec2 (uniforms, GTHREE_QUARK (direction),
                                 graphene_vec2_init (&direction, 0, 1));
      if (!gthree_postprocessing_draw (pass->quad, pass->blur[i], renderer, pass->vertical[i]))
        return;
      input = gthree_render_target_get_texture (pass->vertical[i]);
    }
  uniforms = gthree_postprocessing_uniforms (pass->composite);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read));
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (strength), pass->strength);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (radius), pass->radius);
  gthree_postprocessing_draw (pass->quad, pass->composite, renderer, screen ? NULL : write);
}

static void
gthree_unreal_bloom_pass_init (GthreeUnrealBloomPass *pass)
{
  GthreeUniformsDefinition high[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "threshold", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  GthreeUniformsDefinition blur[] = {
    { "colorTexture", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "invSize", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "direction", GTHREE_UNIFORM_TYPE_VECTOR2, NULL },
    { "centerWeight", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "gaussianOffsets", GTHREE_UNIFORM_TYPE_FLOAT_ARRAY, NULL },
    { "gaussianWeights", GTHREE_UNIFORM_TYPE_FLOAT_ARRAY, NULL },
  };
  GthreeUniformsDefinition composite[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "blurTexture1", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "blurTexture2", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "blurTexture3", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "blurTexture4", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "blurTexture5", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "strength", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "radius", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  pass->strength = 1;
  pass->threshold = 1;
  pass->quad = gthree_fullscreen_quad_pass_new (NULL);
  pass->bright = gthree_postprocessing_target (1, 1);
  pass->high = gthree_postprocessing_material ("bloom_high", "unreal_bloom_high_frag.glsl", high,
                                               G_N_ELEMENTS (high));
  pass->composite = gthree_postprocessing_material (
      "bloom_composite", "unreal_bloom_composite_frag.glsl", composite, G_N_ELEMENTS (composite));
  for (int i = 0; i < N_MIPS; i++)
    {
      int radius = 6 + 4 * i;
      float coefficients[22];
      float sigma = radius / 3.f;
      for (int j = 0; j < radius; j++)
        coefficients[j] = 0.39894f * expf (-0.5f * j * j / (sigma * sigma)) / sigma;
      g_autoptr(GArray) offsets = g_array_new (FALSE, FALSE, sizeof (float));
      g_autoptr(GArray) weights = g_array_new (FALSE, FALSE, sizeof (float));
      for (int j = 1; j < radius; j += 2)
        {
          float a = coefficients[j];
          float b = j + 1 < radius ? coefficients[j + 1] : 0;
          float weight = a + b;
          float offset = (j * a + (j + 1) * b) / weight;
          g_array_append_val (offsets, offset);
          g_array_append_val (weights, weight);
        }
      pass->blur[i] = gthree_postprocessing_material ("bloom_blur", "unreal_bloom_blur_frag.glsl",
                                                      blur, G_N_ELEMENTS (blur));
      GthreeShader *shader = gthree_shader_material_get_shader (pass->blur[i]);
      g_autofree char *pairs = g_strdup_printf ("%u", offsets->len);
      gthree_shader_set_define (shader, "KERNEL_PAIRS", pairs);
      GthreeUniforms *uniforms = gthree_postprocessing_uniforms (pass->blur[i]);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (centerWeight), coefficients[0]);
      gthree_uniforms_setq_float_array (uniforms, GTHREE_QUARK (gaussianOffsets), offsets);
      gthree_uniforms_setq_float_array (uniforms, GTHREE_QUARK (gaussianWeights), weights);
      pass->horizontal[i] = gthree_postprocessing_target (1, 1);
      pass->vertical[i] = gthree_postprocessing_target (1, 1);
      g_autofree char *name = g_strdup_printf ("blurTexture%d", i + 1);
      gthree_uniforms_set_texture (gthree_postprocessing_uniforms (pass->composite), name,
                                   gthree_render_target_get_texture (pass->vertical[i]));
    }
  bloom_resize (GTHREE_PASS (pass), 1, 1);
}

static void
bloom_finalize (GObject *object)
{
  GthreeUnrealBloomPass *pass = GTHREE_UNREAL_BLOOM_PASS (object);
  g_clear_object (&pass->quad);
  g_clear_object (&pass->bright);
  g_clear_object (&pass->high);
  g_clear_object (&pass->composite);
  for (int i = 0; i < N_MIPS; i++)
    {
      g_clear_object (&pass->blur[i]);
      g_clear_object (&pass->horizontal[i]);
      g_clear_object (&pass->vertical[i]);
    }
  G_OBJECT_CLASS (gthree_unreal_bloom_pass_parent_class)->finalize (object);
}

static void
gthree_unreal_bloom_pass_class_init (GthreeUnrealBloomPassClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = bloom_finalize;
  GTHREE_PASS_CLASS (klass)->render = bloom_render;
  GTHREE_PASS_CLASS (klass)->set_size = bloom_resize;
}

/**
 * gthree_unreal_bloom_pass_new:
 * @strength: bloom strength, at least zero
 * @radius: blend between narrow and broad bloom, from zero to one
 * @threshold: luminance threshold in linear HDR values
 *
 * Returns: (transfer full): a bloom pass with five progressively blurred levels
 */
GthreePass *
gthree_unreal_bloom_pass_new (float strength, float radius, float threshold)
{
  GthreeUnrealBloomPass *pass = g_object_new (GTHREE_TYPE_UNREAL_BLOOM_PASS, NULL);
  gthree_unreal_bloom_pass_set_strength (pass, strength);
  gthree_unreal_bloom_pass_set_radius (pass, radius);
  gthree_unreal_bloom_pass_set_threshold (pass, threshold);
  return GTHREE_PASS (pass);
}

float
gthree_unreal_bloom_pass_get_strength (GthreeUnrealBloomPass *pass)
{
  return pass->strength;
}
float
gthree_unreal_bloom_pass_get_radius (GthreeUnrealBloomPass *pass)
{
  return pass->radius;
}
float
gthree_unreal_bloom_pass_get_threshold (GthreeUnrealBloomPass *pass)
{
  return pass->threshold;
}
void
gthree_unreal_bloom_pass_set_strength (GthreeUnrealBloomPass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->strength = value;
}
void
gthree_unreal_bloom_pass_set_radius (GthreeUnrealBloomPass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= 1);
  pass->radius = value;
}
void
gthree_unreal_bloom_pass_set_threshold (GthreeUnrealBloomPass *pass, float value)
{
  g_return_if_fail (value >= 0 && value <= G_MAXFLOAT);
  pass->threshold = value;
}
