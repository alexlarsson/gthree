#include "marble-course.h"
#include <math.h>
#include <string.h>

typedef struct {
  char kind;
  int body;
  gboolean knocked_out;
  GthreeMesh *mesh;
  graphene_point3d_t home;
  float charge_time, charge_x, charge_z;
} MarbleHazard;

#define TILE 3.2f
#define BASE -5.0f

static char
tile_at (const MarbleCourse *course, int x, int z)
{
  if (z < 0 || z >= course->n_rows || x < 0 || x >= strlen (course->rows[z].tiles))
    return ' ';
  return course->rows[z].tiles[x];
}

enum {
  SLAB,
  ARROW,
  BRIDGE,
  CLIFF,
  LAUNCH,
  RELAY,
  FLAG,
  PRESS,
  POLISHED,
  TREAD,
  TURN_LEFT,
  N_PANELS
};

static float
tile_noise (int x, int y)
{
  guint32 hash = (guint32) x * 1597334677u ^ (guint32) y * 3812015801u;
  hash = (hash ^ (hash >> 16)) * 2246822519u;
  return (hash >> 16) / 65535.f;
}

static float
mottle (int x, int y, int spacing)
{
  int col = x / spacing, row = y / spacing;
  float u = (x % spacing) / (float) spacing, v = (y % spacing) / (float) spacing;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  float top = (1 - u) * tile_noise (col, row) + u * tile_noise (col + 1, row);
  float bottom = (1 - u) * tile_noise (col, row + 1) + u * tile_noise (col + 1, row + 1);
  return top + (bottom - top) * v;
}

static void
set_panel_maps (GthreeMeshStandardMaterial *material)
{
  const int size = 128;
  cairo_surface_t *surface =
      cairo_image_surface_create (CAIRO_FORMAT_ARGB32, size * N_PANELS, size);
  cairo_t *cr = cairo_create (surface);
  for (int i = 0; i < N_PANELS; i++)
    {
      cairo_save (cr);
      cairo_translate (cr, i * size, 0);
      cairo_rectangle (cr, 0, 0, size, size);
      cairo_clip (cr);
      cairo_set_source_rgb (cr, .32, .36, .39);
      cairo_paint (cr);
      cairo_set_source_rgb (cr, .95, .96, .95);
      cairo_rectangle (cr, 1, 1, 126, 126);
      cairo_fill (cr);
      cairo_set_source_rgb (cr, .75, .80, .81);
      cairo_rectangle (cr, 3, 3, 122, 122);
      cairo_stroke (cr);
      if (i == CLIFF || i == BRIDGE)
        {
          for (int y = 12; y < 128; y += i == CLIFF ? 32 : 14)
            {
              cairo_rectangle (cr, 6, y, 116, i == CLIFF ? 2 : 5);
              cairo_fill (cr);
            }
        }
      if (i == TREAD || i == POLISHED)
        {
          cairo_set_source_rgb (cr, .55, .59, .62);
          for (int n = 8; n < 128; n += i == TREAD ? 16 : 6)
            {
              cairo_rectangle (cr, 4, n, 120, i == TREAD ? 5 : 1);
              cairo_fill (cr);
            }
        }
      if (i == ARROW || i == BRIDGE || i == TURN_LEFT)
        {
          if (i == TURN_LEFT)
            {
              cairo_translate (cr, size, 0);
              cairo_rotate (cr, G_PI_2);
            }
          cairo_set_source_rgb (cr, .17, .24, .26);
          cairo_set_line_width (cr, 8);
          for (int y = 35; y < 75; y += 28)
            {
              cairo_move_to (cr, 36, y);
              cairo_line_to (cr, 64, y + 22);
              cairo_line_to (cr, 92, y);
              cairo_stroke (cr);
            }
        }
      if (i == RELAY || i == LAUNCH || i == PRESS)
        {
          cairo_set_source_rgb (cr, .20, .25, .26);
          cairo_set_line_width (cr, 5);
          cairo_arc (cr, 64, 64, 43, 0, 2 * G_PI);
          cairo_stroke (cr);
          if (i == PRESS)
            {
              for (int n = 0; n < 8; n++)
                {
                  cairo_save (cr);
                  cairo_translate (cr, 64, 64);
                  cairo_rotate (cr, n * G_PI / 4);
                  cairo_rectangle (cr, -3, 45, 6, 12);
                  cairo_fill (cr);
                  cairo_restore (cr);
                }
            }
        }
      if (i == FLAG)
        {
          cairo_set_source_rgb (cr, .11, .13, .15);
          for (int y = 0; y < 4; y++)
            for (int x = y % 2; x < 4; x += 2)
              cairo_rectangle (cr, x * 32, y * 32, 32, 32);
          cairo_fill (cr);
        }
      cairo_restore (cr);
    }
  cairo_destroy (cr);
  cairo_surface_flush (surface);
  cairo_surface_t *relief = cairo_image_surface_create (CAIRO_FORMAT_RGB24, size * N_PANELS, size);
  for (int y = 0; y < size; y++)
    {
      guint32 *albedo = (guint32 *) (cairo_image_surface_get_data (surface) +
                                     y * cairo_image_surface_get_stride (surface));
      guint32 *detail = (guint32 *) (cairo_image_surface_get_data (relief) +
                                     y * cairo_image_surface_get_stride (relief));
      for (int x = 0; x < size * N_PANELS; x++)
        {
          float grain = tile_noise (x, y);
          float fleck = mottle (x, y, 4);
          float glaze = mottle (x, y, 23);
          float value = .77f + .11f * glaze + .13f * fleck + .10f * grain;
          guint32 pixel = albedo[x];
          guint r = MIN (255, ((pixel >> 16) & 255) * value);
          guint g = MIN (255, ((pixel >> 8) & 255) * value);
          guint b = MIN (255, (pixel & 255) * value);
          albedo[x] = 0xff000000u | r << 16 | g << 8 | b;
          int edge = MIN (MIN (x % size, size - 1 - x % size), MIN (y, size - 1 - y));
          guint height = 50 + 33 * MIN (edge, 3) + 32 * fleck + 18 * grain;
          guint roughness = 150 + 42 * glaze + 54 * fleck;
          int panel = x / size;
          if (panel == POLISHED)
            roughness = 126 + 36 * fleck;
          if (panel == TREAD)
            roughness = 255;
          guint metalness = panel == POLISHED ? 235 : panel == TREAD ? 0 : 69;
          detail[x] = height << 16 | roughness << 8 | metalness;
        }
    }
  cairo_surface_mark_dirty (surface);
  cairo_surface_mark_dirty (relief);
  g_autoptr(GthreeTexture) texture = gthree_texture_new_from_surface (surface);
  g_autoptr(GthreeTexture) detail = gthree_texture_new_from_surface (relief);
  cairo_surface_destroy (surface);
  cairo_surface_destroy (relief);
  gthree_texture_set_encoding (texture, GTHREE_ENCODING_FORMAT_SRGB);
  gthree_mesh_standard_material_set_map (material, texture);
  gthree_mesh_standard_material_set_bump_map (material, detail);
  gthree_mesh_standard_material_set_bump_scale (material, .035f);
  gthree_mesh_standard_material_set_roughness_map (material, detail);
  gthree_mesh_standard_material_set_metalness_map (material, detail);
}

typedef struct {
  GArray *positions, *colors, *uvs;
  GArray *collision[N_SURFACES];
  PhysicsSurface surface;
} Terrain;

static void
quad (Terrain *terrain, const graphene_point3d_t corners[4], int panel, const float color[3])
{
  const int indices[] = { 0, 1, 2, 0, 2, 3 };
  const float uv[][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
  for (int i = 0; i < 6; i++)
    {
      int j = indices[i];
      float coords[] = { (panel + .005f + .99f * uv[j][0]) / N_PANELS, .005f + .99f * uv[j][1] };
      float position[] = { corners[j].x, corners[j].y, corners[j].z };
      g_array_append_vals (terrain->positions, position, 3);
      g_array_append_vals (terrain->collision[terrain->surface], position, 3);
      g_array_append_vals (terrain->colors, color, 3);
      g_array_append_vals (terrain->uvs, coords, 2);
    }
}

static void
add_attribute (GthreeGeometry *geometry, const char *name, GArray *array, int stride)
{
  g_autoptr(GthreeAttribute) attr = gthree_attribute_new_from_float (name, (float *) array->data,
                                                                     array->len / stride, stride);
  gthree_geometry_add_attribute (geometry, name, attr);
}

static GthreeMesh *
part (GthreeObject *parent, GthreeGeometry *geo, GthreeMaterial *mat, float x, float y, float z)
{
  GthreeMesh *mesh = gthree_mesh_new (geo, mat);
  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), x, y, z);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (mesh), TRUE);
  gthree_object_set_receive_shadow (GTHREE_OBJECT (mesh), TRUE);
  gthree_object_add_child (parent, GTHREE_OBJECT (mesh));
  g_object_unref (mesh);
  return mesh;
}

GthreeMesh *
marble_create_ball (float radius, gboolean rival)
{
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, 256, 128);
  cairo_t *cr = cairo_create (surface);
  cairo_set_source_rgb (cr, rival ? .17 : .97, rival ? .10 : .93, rival ? .22 : .79);
  cairo_paint (cr);
  cairo_set_source_rgb (cr, rival ? .98 : .94, rival ? .53 : .19, .075);
  cairo_rectangle (cr, 0, 49, 256, 30);
  cairo_rectangle (cr, 0, 42, 256, 3);
  cairo_rectangle (cr, 0, 83, 256, 3);
  cairo_fill (cr);
  cairo_set_source_rgb (cr, .10, .12, .15);
  for (int x = 16; x < 256; x += 64)
    {
      cairo_arc (cr, x, 64, 7, 0, 2 * G_PI);
      cairo_fill (cr);
    }
  cairo_destroy (cr);
  g_autoptr(GthreeTexture) tex = gthree_texture_new_from_surface (surface);
  cairo_surface_destroy (surface);
  gthree_texture_set_encoding (tex, GTHREE_ENCODING_FORMAT_SRGB);
  g_autoptr(GthreeMeshPhysicalMaterial) mat = gthree_mesh_physical_material_new ();
  GthreeMeshStandardMaterial *base = GTHREE_MESH_STANDARD_MATERIAL (mat);
  gthree_mesh_standard_material_set_map (base, tex);
  gthree_mesh_standard_material_set_metalness (base, rival ? .72 : .34);
  gthree_mesh_standard_material_set_roughness (base, .22);
  gthree_mesh_physical_material_set_clearcoat (mat, 1);
  gthree_mesh_physical_material_set_clearcoat_roughness (mat, .09);
  g_autoptr(GthreeGeometry) geo = gthree_geometry_new_sphere (radius, 48, 32);
  GthreeMesh *mesh = gthree_mesh_new (geo, GTHREE_MATERIAL (mat));
  gthree_object_set_cast_shadow (GTHREE_OBJECT (mesh), TRUE);
  gthree_object_set_receive_shadow (GTHREE_OBJECT (mesh), TRUE);
  return mesh;
}

static float
height_at (const MarbleCourse *course, float x, int row)
{
  const MarbleRow *r = &course->rows[MIN (row, course->n_rows - 1)];
  float h = r->height + x * r->grade;
  int tile = floorf (x);
  for (int z = row - 1; z <= row; z++)
    for (int col = tile - 1; col <= tile; col++)
      if (tile_at (course, col, z) == 'U')
        {
          float offset = fabsf (x - (col + .5f));
          if (offset <= 1)
            return h + (offset <= .5f ? offset : 1 - offset) * 2.8f;
        }
  return h;
}

static graphene_point3d_t
vertex (const MarbleCourse *course, float x, int z)
{
  return GRAPHENE_POINT3D_INIT ((x - course->origin) * TILE, height_at (course, x, z),
                                (z - course->n_rows * .5f) * TILE);
}

static void
cliff (Terrain *terrain, graphene_point3d_t a, graphene_point3d_t b, gboolean bridge)
{
  float depth_a = bridge ? .75f : a.y - BASE;
  float depth_b = bridge ? .75f : b.y - BASE;
  const float colors[][3] = {
    { .040, .067, .088 }, { .78, .49, .15 }, { .09, .16, .22 }, { .052, .085, .12 }
  };
  float drops_a[] = { 0, .14f, .22f, MIN (1.3f, depth_a), depth_a };
  float drops_b[] = { 0, .14f, .22f, MIN (1.3f, depth_b), depth_b };
  for (int i = 0; i < (bridge ? 3 : 4); i++)
    {
      graphene_point3d_t face[] = { b, a, a, b };
      face[0].y -= drops_b[i];
      face[1].y -= drops_a[i];
      face[2].y -= drops_a[i + 1];
      face[3].y -= drops_b[i + 1];
      if (i < 3)
        quad (terrain, face, CLIFF, colors[i]);
      else
        {
          int bands = ceilf (MAX (face[0].y - BASE, face[1].y - BASE) / TILE);
          graphene_point3d_t a_top = face[1], b_top = face[0];
          for (int band = 1; band <= bands; band++)
            {
              float t = (float) band / bands;
              graphene_point3d_t a_low = a_top, b_low = b_top;
              a_low.y = face[1].y + (BASE - face[1].y) * t;
              b_low.y = face[0].y + (BASE - face[0].y) * t;
              graphene_point3d_t wall[] = { a_top, a_low, b_low, b_top };
              quad (terrain, wall, CLIFF, colors[i]);
              a_top = a_low;
              b_top = b_low;
            }
        }
    }
}

static void
jump_deck (Terrain *terrain, const MarbleCourse *course, const MarbleDeck *deck)
{
  int row = deck->row;
  gboolean lip = deck->kind == '^';
  const float mint[] = { .48f, .90f, .70f };
  for (int half = 0; half < 2; half++)
    {
      float left = deck->column + half * .5f;
      graphene_point3d_t p[] = { vertex (course, left, row), vertex (course, left, row + 1),
                                 vertex (course, left + .5f, row + 1),
                                 vertex (course, left + .5f, row) };
      float bank = lip ? .45f : 0;
      p[0].y = deck->entry;
      p[1].y = deck->exit + (half == 0 ? bank : 0);
      p[2].y = deck->exit + (half == 1 ? bank : 0);
      p[3].y = deck->entry;
      quad (terrain, p, lip ? ARROW : BRIDGE, mint);
      if (half == 0)
        cliff (terrain, p[0], p[1], TRUE);
      if (half == 1)
        cliff (terrain, p[2], p[3], TRUE);
      if (lip)
        cliff (terrain, p[1], p[2], TRUE);
      else if (deck->kind == '/')
        cliff (terrain, p[3], p[0], TRUE);
    }
}

static void
bumper (Terrain *terrain, graphene_point3d_t a, graphene_point3d_t b, float inset)
{
  graphene_point3d_t p[] = { a, b, b, a };
  p[2].x += inset;
  p[3].x += inset;
  if (inset < 0)
    {
      graphene_point3d_t swap = p[0];
      p[0] = p[1];
      p[1] = swap;
      swap = p[2];
      p[2] = p[3];
      p[3] = swap;
    }
  for (int i = 0; i < 4; i++)
    p[i].y += .58f;
  const float ivory[] = { .71f, .82f, .75f };
  const float amber[] = { .98f, .42f, .035f };
  const float rubber[] = { .036f, .06f, .069f };
  quad (terrain, p, terrain->surface == SURFACE_SPRING ? BRIDGE : SLAB,
        terrain->surface == SURFACE_SPRING ? amber : ivory);
  for (int i = 0; i < 4; i++)
    {
      int j = (i + 1) % 4;
      graphene_point3d_t side[] = { p[j], p[i], p[i], p[j] };
      side[2].y -= .58f;
      side[3].y -= .58f;
      quad (terrain, side, CLIFF, rubber);
    }
}

static void
gate (GthreeGroup *group,
      PhysicsWorld *physics,
      graphene_point3d_t center,
      gboolean finish,
      gboolean sideways)
{
  g_autoptr(GthreeMeshStandardMaterial) alloy = gthree_mesh_standard_material_new ();
  g_autoptr(GthreeMeshStandardMaterial) lamp = gthree_mesh_standard_material_new ();
  graphene_vec3_t color;
  gthree_mesh_standard_material_set_color (alloy, graphene_vec3_init (&color, .10, .14, .17));
  gthree_mesh_standard_material_set_metalness (alloy, .72);
  gthree_mesh_standard_material_set_roughness (alloy, .3);
  gthree_mesh_standard_material_set_emissive_color (
      lamp, graphene_vec3_init (&color, finish ? 2.8f : .03f, finish ? 1.05f : 1.45f,
                                finish ? .05f : 1.15f));
  float height = finish ? 2.75f : 1.25f;
  g_autoptr(GthreeGeometry) post = gthree_geometry_new_box (.32f, height, .32f, 1, 1, 1);
  g_autoptr(GthreeGeometry) lens = gthree_geometry_new_box (.32f, .38f, .32f, 1, 1, 1);
  for (int side = -1; side <= 1; side += 2)
    {
      float offset = side * TILE * .6f;
      float x = center.x + (sideways ? 0 : offset);
      float z = center.z + (sideways ? offset : 0);
      float total = height + .19f;
      physics_world_add_box (physics, x, center.y + total / 2, z, .32f, total, .32f, 0, 0, 0, .7f,
                             .75f);
      part (GTHREE_OBJECT (group), post, GTHREE_MATERIAL (alloy), x, center.y + height * .5f, z);
      part (GTHREE_OBJECT (group), lens, GTHREE_MATERIAL (lamp), x, center.y + height, z);
    }
  if (finish)
    {
      float w = sideways ? .26f : TILE * 1.32f, d = sideways ? TILE * 1.32f : .26f;
      g_autoptr(GthreeGeometry) beam = gthree_geometry_new_box (w, .25f, d, 1, 1, 1);
      physics_world_add_box (physics, center.x, center.y + height + .20f, center.z, w, .25f, d, 0,
                             0, 0, .7f, .75f);
      part (GTHREE_OBJECT (group), beam, GTHREE_MATERIAL (lamp), center.x, center.y + height + .20f,
            center.z);
    }
}

static void
hazard (GthreeGroup *group,
        PhysicsWorld *physics,
        MarbleMarkers *markers,
        char kind,
        graphene_point3d_t center)
{
  MarbleHazard h = { .kind = kind, .home = center };
  if (kind == 'O' || kind == 'H')
    {
      g_autoptr(GthreeMesh) mesh = marble_create_ball (.89f, TRUE);
      h.mesh = mesh;
      gthree_object_add_child (GTHREE_OBJECT (group), GTHREE_OBJECT (mesh));
      h.body = physics_world_add_sphere (physics, .89f, 2.2f, center.x, center.y + .89f, center.z,
                                         .65f, .80f);
    }
  else
    {
      gboolean sweeper = kind == 'W';
      float w = sweeper ? 6.4f : 2.1f, hgt = sweeper ? .46f : 2.f, d = sweeper ? .60f : 2.1f;
      g_autoptr(GthreeGeometry) geo = gthree_geometry_new_box (w, hgt, d, 1, 1, 1);
      g_autoptr(GthreeMeshStandardMaterial) mat = gthree_mesh_standard_material_new ();
      graphene_vec3_t color;
      gthree_mesh_standard_material_set_color (mat, graphene_vec3_init (&color, .86, .18, .025));
      gthree_mesh_standard_material_set_roughness (mat, .29);
      gthree_mesh_standard_material_set_metalness (mat, .62);
      float y = center.y + (sweeper ? .44f : -1.1f);
      h.mesh = part (GTHREE_OBJECT (group), geo, GTHREE_MATERIAL (mat), center.x, y, center.z);
      g_autoptr(GthreeMeshStandardMaterial) steel = gthree_mesh_standard_material_new ();
      gthree_mesh_standard_material_set_color (steel, graphene_vec3_init (&color, .13, .16, .17));
      gthree_mesh_standard_material_set_metalness (steel, .82f);
      gthree_mesh_standard_material_set_roughness (steel, .27f);
      g_autoptr(GthreeGeometry) collar = gthree_geometry_new_box (
          sweeper ? .32f : w + .012f, sweeper ? hgt + .02f : .16f, d + .025f, 1, 1, 1);
      for (int side = -1; side <= 1; side += 2)
        part (GTHREE_OBJECT (h.mesh), collar, GTHREE_MATERIAL (steel), sweeper ? side * 2.7f : 0,
              sweeper ? 0 : .60f + side * .17f, 0);
      g_autoptr(GthreeGeometry) hub = gthree_geometry_new_cylinder (sweeper ? .51f : .73f, .12f);
      part (GTHREE_OBJECT (h.mesh), hub, GTHREE_MATERIAL (steel), 0, hgt / 2, 0);
      h.body =
          physics_world_add_box (physics, center.x, y, center.z, w, hgt, d, 0, 0, 0, .7f, .68f);
      physics_world_make_kinematic (physics, h.body);
    }
  g_array_append_val (markers->hazards, h);
}

void
marble_sync_ball (GthreeMesh *mesh, PhysicsWorld *physics, int body)
{
  float x, y, z, qx, qy, qz, qw;
  physics_world_get_position (physics, body, &x, &y, &z);
  physics_world_get_rotation (physics, body, &qx, &qy, &qz, &qw);
  graphene_quaternion_t q;
  graphene_quaternion_init (&q, qx, qy, qz, qw);
  gthree_object_set_quaternion (GTHREE_OBJECT (mesh), &q);
  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), x, y, z);
}

void
marble_respawn_rivals (MarbleMarkers *markers, PhysicsWorld *physics)
{
  for (int i = 0; i < markers->hazards->len; i++)
    {
      MarbleHazard *h = &g_array_index (markers->hazards, MarbleHazard, i);
      if (h->kind != 'O' && h->kind != 'H')
        continue;
      h->knocked_out = FALSE;
      h->charge_time = 0;
      physics_world_respawn (physics, h->body, h->home.x, h->home.y + .89f, h->home.z);
      marble_sync_ball (h->mesh, physics, h->body);
      gthree_object_set_visible (GTHREE_OBJECT (h->mesh), TRUE);
    }
}

void
marble_move_hazards (MarbleMarkers *markers, PhysicsWorld *physics, float elapsed, int player)
{
  for (int i = 0; i < markers->hazards->len; i++)
    {
      MarbleHazard *h = &g_array_index (markers->hazards, MarbleHazard, i);
      if (h->knocked_out)
        continue;
      float y = h->home.y, angle = 0;
      if (h->kind == 'O' || h->kind == 'H')
        {
          float x, z, vx, vy, vz;
          physics_world_get_position (physics, h->body, &x, &y, &z);
          if (y < h->home.y - 5)
            {
              physics_world_remove_body (physics, h->body);
              gthree_object_set_visible (GTHREE_OBJECT (h->mesh), FALSE);
              h->knocked_out = TRUE;
              continue;
            }
          else
            {
              float target = h->home.x + 3.2f * sinf (elapsed * 1.65f + i);
              float target_z = h->home.z;
              if (h->kind == 'H' && player >= 0)
                {
                  float px, py, pz, pvx, pvy, pvz;
                  physics_world_get_position (physics, player, &px, &py, &pz);
                  physics_world_get_linear_velocity (physics, player, &pvx, &pvy, &pvz);
                  if (fabsf (py - y) < 3 && fabsf (pz - h->home.z) < 10 &&
                      fabsf (px - h->home.x) < 9)
                    {
                      target = CLAMP (px + (px > h->home.x ? -2.6f : 2.6f), h->home.x - 3,
                                      h->home.x + 5);
                      target_z += CLAMP (pz - h->home.z + 2.5f, -2.f, 4.6f);
                      if (elapsed >= h->charge_time + 2.8f && pz >= h->home.z - 2 &&
                          hypotf (px - x, pz - z) < 5)
                        {
                          h->charge_x = px + .35f * pvx + (px > x ? 1.8f : -1.8f);
                          h->charge_z = pz + .35f * pvz;
                          h->charge_time = elapsed;
                        }
                    }
                  if (h->charge_time > 0 && elapsed < h->charge_time + .65f)
                    {
                      target = h->charge_x;
                      target_z = h->charge_z;
                    }
                }
              physics_world_get_linear_velocity (physics, h->body, &vx, &vy, &vz);
              physics_world_roll (physics, h->body, CLAMP (24 * (target - x) - 8 * vx, -35, 35),
                                  CLAMP (24 * (target_z - z) - 8 * vz, -35, 35), FALSE);
            }
          marble_sync_ball (h->mesh, physics, h->body);
          continue;
        }
      if (h->kind == 'W')
        {
          angle = elapsed * 1.65f;
          y += .44f;
          gthree_object_set_rotation_xyz (GTHREE_OBJECT (h->mesh), 0, angle * 180 / G_PI, 0);
        }
      else
        y += -1.1f + 1.95f * CLAMP (3 * sinf (elapsed * 2.1f + i), 0, 1);
      physics_world_move_kinematic (physics, h->body, h->home.x, y, h->home.z, angle);
      gthree_object_set_position_xyz (GTHREE_OBJECT (h->mesh), h->home.x, y, h->home.z);
    }
}

void
marble_build_course (const MarbleCourse *course,
                     GthreeGroup *group,
                     PhysicsWorld *physics,
                     MarbleMarkers *markers)
{
  g_autoptr(GArray) positions = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) colors = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) uvs = g_array_new (FALSE, FALSE, sizeof (float));
  Terrain terrain = { .positions = positions, .colors = colors, .uvs = uvs };
  for (int i = 0; i < N_SURFACES; i++)
    terrain.collision[i] = g_array_new (FALSE, FALSE, sizeof (float));
  if (markers->hazards)
    g_array_set_size (markers->hazards, 0);
  else
    markers->hazards = g_array_new (FALSE, FALSE, sizeof (MarbleHazard));
  for (int z = 0; z < course->n_rows; z++)
    for (int x = 0; x < strlen (course->rows[z].tiles); x++)
      {
        char kind = tile_at (course, x, z);
        if (kind == ' ')
          continue;
        int panel = SLAB;
        float tint = (x + z) % 2 ? 1.0f : .70f;
        float color[3];
        for (int i = 0; i < 3; i++)
          color[i] = tint * course->color[i];
        graphene_point3d_t center = vertex (course, x + .5f, z);
        center.z += TILE / 2;
        center.y = (center.y + height_at (course, x + .5f, z + 1)) / 2;
        switch (kind)
          {
          case 'S':
            markers->start = center;
            panel = LAUNCH;
            break;
          case 'f':
          case 'F':
            markers->finish = center;
            panel = FLAG;
            gate (group, physics, center, TRUE, kind == 'f');
            break;
          case 'c':
          case 'C':
            markers->checkpoint = center;
            panel = RELAY;
            gate (group, physics, center, FALSE, kind == 'c');
            break;
          case 'H':
          case 'O':
          case 'X':
          case 'W':
            hazard (group, physics, markers, kind, center);
            panel = PRESS;
            break;
          case '<':
            panel = TURN_LEFT;
            break;
          case 'M':
            panel = POLISHED;
            break;
          case 'T':
            panel = TREAD;
            break;
          case 'v':
          case 'U':
            panel = ARROW;
            break;
          case '|':
            panel = BRIDGE;
            break;
          }
        if (panel == BRIDGE || panel == PRESS)
          {
            color[0] = .94f;
            color[1] = .52f;
            color[2] = .10f;
          }
        else if (panel == POLISHED)
          {
            color[0] = .27f;
            color[1] = .35f;
            color[2] = .40f;
          }
        else if (panel == TREAD)
          {
            color[0] = .060f;
            color[1] = .082f;
            color[2] = .091f;
          }
        else if (panel != SLAB)
          {
            color[0] = .76f;
            color[1] = .90f;
            color[2] = .81f;
          }
        /* Split the tiles through the trough and its shoulders. */
        int slices = 1;
        for (int dz = -1; dz <= 1; dz++)
          for (int dx = -1; dx <= 1; dx++)
            if (tile_at (course, x + dx, z + dz) == 'U')
              slices = 2;
        for (int j = 0; j < slices; j++)
          {
            float left = x + (float) j / slices, right = x + (float) (j + 1) / slices;
            graphene_point3d_t p[] = { vertex (course, left, z), vertex (course, left, z + 1),
                                       vertex (course, right, z + 1), vertex (course, right, z) };
            if (kind == 'l' || kind == '<')
              for (int k = 0; k < 4; k++)
                p[k].y = course->lower;
            terrain.surface = panel == TREAD      ? SURFACE_RUBBER
                              : panel == POLISHED ? SURFACE_METAL
                                                  : SURFACE_STONE;
            quad (&terrain, p, panel, color);
            terrain.surface = SURFACE_STONE;
            if (kind == 'B')
              {
                gboolean left = tile_at (course, x - 1, z) == ' ';
                graphene_point3d_t a = p[left ? 0 : 3], b = p[left ? 1 : 2];
                b.x += left ? TILE * .75f : -TILE * .75f;
                terrain.surface = SURFACE_SPRING;
                bumper (&terrain, a, b, left ? .38f : -.38f);
                terrain.surface = SURFACE_STONE;
              }
            if (kind == 'r' && j == 0 && tile_at (course, x - 1, z) == ' ')
              bumper (&terrain, p[0], p[1], .32f);
            if (kind == 'r' && j == slices - 1 && tile_at (course, x + 1, z) == ' ')
              bumper (&terrain, p[3], p[2], -.32f);
            if (j == 0 && tile_at (course, x - 1, z) == ' ')
              cliff (&terrain, p[0], p[1], kind == '|');
            if (tile_at (course, x, z + 1) == ' ')
              cliff (&terrain, p[1], p[2], kind == '|');
            if (j == slices - 1 && tile_at (course, x + 1, z) == ' ')
              cliff (&terrain, p[2], p[3], kind == '|');
            if (tile_at (course, x, z - 1) == ' ')
              cliff (&terrain, p[3], p[0], kind == '|');
          }
      }

  for (int i = 0; i < course->decks->len; i++)
    jump_deck (&terrain, course, &g_array_index (course->decks, MarbleDeck, i));
  for (int i = 0; i < N_SURFACES; i++)
    {
      GArray *vertices = terrain.collision[i];
      if (vertices->len)
        physics_world_add_terrain (physics, (const float *) vertices->data, vertices->len / 3, i);
      g_array_unref (vertices);
    }
  float left = G_MAXFLOAT, right = -G_MAXFLOAT, bottom = G_MAXFLOAT, top = -G_MAXFLOAT;
  const float *v = (const float *) positions->data;
  for (int i = 0; i < positions->len; i += 3)
    {
      float u = (v[i] - v[i + 2]) / G_SQRT2;
      float h = (2 * v[i + 1] - v[i] - v[i + 2]) / sqrtf (6);
      left = MIN (left, u);
      right = MAX (right, u);
      bottom = MIN (bottom, h);
      top = MAX (top, h);
    }
  graphene_rect_init (&markers->overview, left, bottom, right - left, top - bottom);
  g_autoptr(GthreeGeometry) geo = gthree_geometry_new ();
  add_attribute (geo, "position", positions, 3);
  add_attribute (geo, "color", colors, 3);
  add_attribute (geo, "uv", uvs, 2);
  gthree_geometry_compute_vertex_normals (geo);
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  set_panel_maps (material);
  gthree_mesh_standard_material_set_roughness (material, .65);
  gthree_mesh_standard_material_set_metalness (material, 1);
  gthree_material_set_vertex_colors (GTHREE_MATERIAL (material), TRUE);
  part (GTHREE_OBJECT (group), geo, GTHREE_MATERIAL (material), 0, 0, 0);
  marble_move_hazards (markers, physics, 0, -1);
}
