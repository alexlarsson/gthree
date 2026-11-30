#include <gthree/gthree.h>

static void
array_ownership (void)
{
  const float values[] = { 1, 2, 3, 4, 5, 6 };
  g_autoptr(GthreeAttributeArray) array = gthree_attribute_array_new_from_float (values, 2, 3);
  g_autoptr(GthreeAttribute) attribute = gthree_attribute_new_from_float ("position", values, 2, 3);
  GValue boxed = G_VALUE_INIT;

  g_assert_cmpint (gthree_attribute_array_get_count (array), ==, 2);
  g_assert_true (gthree_attribute_array_peek_float (array) != values);
  g_value_init (&boxed, GTHREE_TYPE_ATTRIBUTE_ARRAY);
  g_value_set_boxed (&boxed, array);
  g_assert_true (g_value_get_boxed (&boxed) == array);
  g_clear_pointer (&array, gthree_attribute_array_unref);
  g_assert_cmpfloat (gthree_attribute_array_peek_float (g_value_get_boxed (&boxed))[5], ==, 6);
  g_value_unset (&boxed);
  g_assert_cmpfloat (gthree_attribute_peek_float_at (attribute, 1)[2], ==, 6);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/public-api/array-ownership", array_ownership);
  return g_test_run ();
}
