#pragma once

#include <graphene.h>
#include <glib.h>

typedef struct {
  GArray *samples;
  char *path;
  unsigned int cursor;
} MarbleReplay;

void marble_replay_open (MarbleReplay *replay, const char *course_id);
void marble_replay_clear (MarbleReplay *replay);
void marble_replay_record (GArray *run,
                           float time,
                           graphene_point3d_t p,
                           const graphene_quaternion_t *rotation,
                           gboolean cut,
                           gboolean force);
float marble_replay_time (const MarbleReplay *replay);
gboolean marble_replay_finish (MarbleReplay *replay, GArray *run);
gboolean marble_replay_pose (MarbleReplay *replay,
                             float time,
                             graphene_point3d_t *position,
                             graphene_quaternion_t *rotation);
GArray *marble_replay_new_run (void);
