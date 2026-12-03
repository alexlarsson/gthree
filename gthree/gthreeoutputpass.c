#include "gthreeprivate.h"
#include "gthreepostprocessingprivate.h"
#include "gthreerenderer.h"

struct _GthreeOutputPass {
  GthreePass parent;
  GthreePass *quad;
  GthreeShaderMaterial *material;
};

typedef struct {
  GthreePassClass parent_class;
} GthreeOutputPassClass;

G_DEFINE_TYPE (GthreeOutputPass, gthree_output_pass, GTHREE_TYPE_PASS)

static void
gthree_output_pass_init (GthreeOutputPass *pass)
{
  GthreeUniformsDefinition definitions[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "toneMappingExposure", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  pass->material = gthree_postprocessing_material ("output", "output_frag.glsl", definitions,
                                                   G_N_ELEMENTS (definitions));
  gthree_material_set_tone_mapped (GTHREE_MATERIAL (pass->material), FALSE);
  pass->quad = gthree_fullscreen_quad_pass_new (GTHREE_MATERIAL (pass->material));
}

static void
gthree_output_pass_finalize (GObject *object)
{
  GthreeOutputPass *pass = GTHREE_OUTPUT_PASS (object);
  g_clear_object (&pass->quad);
  g_clear_object (&pass->material);
  G_OBJECT_CLASS (gthree_output_pass_parent_class)->finalize (object);
}

static void
gthree_output_pass_render (GthreePass *base,
                           GthreeRenderer *renderer,
                           GthreeRenderTarget *write_buffer,
                           GthreeRenderTarget *read_buffer,
                           float delta_time,
                           gboolean render_to_screen,
                           gboolean mask_active)
{
  GthreeOutputPass *pass = GTHREE_OUTPUT_PASS (base);
  GthreeUniforms *uniforms =
      gthree_shader_get_uniforms (gthree_shader_material_get_shader (pass->material));
  const char *functions[] = { NULL,
                              "LinearToneMapping",
                              "ReinhardToneMapping",
                              "CineonToneMapping",
                              "ACESFilmicToneMapping",
                              "AgXToneMapping",
                              "NeutralToneMapping" };
  GthreeToneMapping mapping = gthree_renderer_get_tone_mapping (renderer);
  GthreeShader *shader = gthree_shader_material_get_shader (pass->material);
  if (mapping <= GTHREE_TONE_MAPPING_NONE || mapping >= G_N_ELEMENTS (functions))
    gthree_shader_remove_define (shader, "OUTPUT_TONE_MAPPING");
  else
    gthree_shader_set_define (shader, "OUTPUT_TONE_MAPPING", functions[mapping]);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (toneMappingExposure),
                              gthree_renderer_get_tone_mapping_exposure (renderer));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (tDiffuse),
                                gthree_render_target_get_texture (read_buffer));
  gthree_postprocessing_draw (pass->quad, pass->material, renderer,
                              render_to_screen ? NULL : write_buffer);
}

static void
gthree_output_pass_class_init (GthreeOutputPassClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  object_class->finalize = gthree_output_pass_finalize;
  GTHREE_PASS_CLASS (klass)->render = gthree_output_pass_render;
}

/**
 * gthree_output_pass_new:
 *
 * Converts linear HDR input to sRGB using the renderer's tone mapping and
 * exposure. Add after HDR effects. Tone mapping is performed explicitly even
 * when writing to a render target. Earlier scene passes retain linear HDR
 * values in the composer's intermediate buffers.
 *
 * Returns: (transfer full): an output pass
 */
GthreePass *
gthree_output_pass_new (void)
{
  return g_object_new (GTHREE_TYPE_OUTPUT_PASS, NULL);
}
