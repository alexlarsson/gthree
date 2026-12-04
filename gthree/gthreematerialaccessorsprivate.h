#pragma once

#define GTHREE_MATERIAL_SCALAR_ACCESSORS(Type, prefix, type, name, field, prop)                    \
  type prefix##_get_##name (Type *material)                                                        \
  {                                                                                                \
    Type##Private *priv = prefix##_get_instance_private (material);                                \
    return priv->field;                                                                            \
  }                                                                                                \
  void prefix##_set_##name (Type *material, type value)                                            \
  {                                                                                                \
    Type##Private *priv = prefix##_get_instance_private (material);                                \
    if (priv->field == value)                                                                      \
      return;                                                                                      \
    priv->field = value;                                                                           \
    gthree_material_set_needs_update (GTHREE_MATERIAL (material));                                 \
    g_object_notify_by_pspec (G_OBJECT (material), obj_props[prop]);                               \
  }

#define GTHREE_MATERIAL_TEXTURE_ACCESSORS(Type, prefix, name, field, prop)                         \
  GthreeTexture *prefix##_get_##name (Type *material)                                              \
  {                                                                                                \
    Type##Private *priv = prefix##_get_instance_private (material);                                \
    return priv->field;                                                                            \
  }                                                                                                \
  void prefix##_set_##name (Type *material, GthreeTexture *value)                                  \
  {                                                                                                \
    Type##Private *priv = prefix##_get_instance_private (material);                                \
    if (!g_set_object (&priv->field, value))                                                       \
      return;                                                                                      \
    gthree_material_set_needs_update (GTHREE_MATERIAL (material));                                 \
    g_object_notify_by_pspec (G_OBJECT (material), obj_props[prop]);                               \
  }

#define GTHREE_MATERIAL_VECTOR_ACCESSORS(Type, prefix, vec, name, field, prop)                     \
  const graphene_##vec##_t *prefix##_get_##name (Type *material)                                   \
  {                                                                                                \
    Type##Private *priv = prefix##_get_instance_private (material);                                \
    return &priv->field;                                                                           \
  }                                                                                                \
  void prefix##_set_##name (Type *material, const graphene_##vec##_t *value)                       \
  {                                                                                                \
    Type##Private *priv = prefix##_get_instance_private (material);                                \
    g_return_if_fail (value != NULL);                                                              \
    if (graphene_##vec##_equal (&priv->field, value))                                              \
      return;                                                                                      \
    priv->field = *value;                                                                          \
    gthree_material_set_needs_update (GTHREE_MATERIAL (material));                                 \
    g_object_notify_by_pspec (G_OBJECT (material), obj_props[prop]);                               \
  }
