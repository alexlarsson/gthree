#pragma once

#include <gthree/gthree.h>
#include "physics.h"

typedef struct {
  float height, grade;
  char *tiles;
} MarbleRow;

typedef struct {
  int row, column;
  float entry, exit;
  char kind;
} MarbleDeck;

typedef struct {
  char *name, *id;
  float origin, lower;
  int width;
  GArray *decks;
  int time_limit;
  float color[3];
  MarbleRow *rows;
  int n_rows;
} MarbleCourse;

typedef struct {
  graphene_point3d_t start, checkpoint, finish;
  GArray *hazards;
  graphene_rect_t overview;
} MarbleMarkers;

extern MarbleCourse *marble_courses;
extern int n_marble_courses;
void marble_load_levels (void);
void marble_free_levels (void);

void marble_build_course (const MarbleCourse *course,
                          GthreeGroup *group,
                          PhysicsWorld *physics,
                          MarbleMarkers *markers);
GthreeMesh *marble_create_ball (float radius, gboolean rival);
void marble_respawn_rivals (MarbleMarkers *markers, PhysicsWorld *physics);
void marble_move_hazards (MarbleMarkers *markers, PhysicsWorld *physics, float elapsed, int player);

void marble_sync_ball (GthreeMesh *mesh, PhysicsWorld *physics, int body);
