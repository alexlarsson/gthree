#include <graphene-gobject.h>
#include "gthreematerialaccessorsprivate.h"
#include "gthreeshadowmaterial.h"
#include "gthreeprivate.h"

typedef struct {
  graphene_vec3_t color;
} GthreeShadowMaterialPrivate;

enum {
  PROP_0,
  PROP_COLOR,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeShadowMaterial, gthree_shadow_material, GTHREE_TYPE_MESH_MATERIAL)

GthreeShadowMaterial *
gthree_shadow_material_new (void)
{
  return g_object_new (gthree_shadow_material_get_type (), NULL);
}

static void
gthree_shadow_material_init (GthreeShadowMaterial *self)
{
  GthreeShadowMaterialPrivate *priv =
      gthree_shadow_material_get_instance_private (GTHREE_SHADOW_MATERIAL (self));
  graphene_vec3_init (&priv->color, 0, 0, 0);
  gthree_material_set_is_transparent (GTHREE_MATERIAL (self), TRUE);
}

static GthreeShader *
gthree_shadow_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("shadow");
}

static void
gthree_shadow_material_real_set_uniforms (GthreeMaterial *material,
                                          GthreeUniforms *uniforms,
                                          GthreeCamera *camera,
                                          GthreeRenderer *renderer)
{
  GthreeShadowMaterialPrivate *priv =
      gthree_shadow_material_get_instance_private (GTHREE_SHADOW_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_shadow_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (color), &priv->color);
}

static gboolean
gthree_shadow_material_needs_lights (GthreeMaterial *material)
{
  return TRUE;
}

static void
gthree_shadow_material_set_property (GObject *obj,
                                     guint prop_id,
                                     const GValue *value,
                                     GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_COLOR:
      gthree_shadow_material_set_color (GTHREE_SHADOW_MATERIAL (obj), g_value_get_boxed (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_shadow_material_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_COLOR:
      g_value_set_boxed (value, gthree_shadow_material_get_color (GTHREE_SHADOW_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_shadow_material_class_init (GthreeShadowMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->set_property = gthree_shadow_material_set_property;
  gobject_class->get_property = gthree_shadow_material_get_property;

  GTHREE_MATERIAL_CLASS (klass)->get_shader = gthree_shadow_material_real_get_shader;
  GTHREE_MATERIAL_CLASS (klass)->set_uniforms = gthree_shadow_material_real_set_uniforms;
  GTHREE_MATERIAL_CLASS (klass)->needs_lights = gthree_shadow_material_needs_lights;
  GTHREE_MATERIAL_CLASS (klass)->needs_view_matrix = gthree_shadow_material_needs_lights;
  obj_props[PROP_COLOR] =
      g_param_spec_boxed ("color", "Color", "Color", GRAPHENE_TYPE_VEC3,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GTHREE_MATERIAL_VECTOR_ACCESSORS (GthreeShadowMaterial,
                                  gthree_shadow_material,
                                  vec3,
                                  color,
                                  color,
                                  PROP_COLOR)
