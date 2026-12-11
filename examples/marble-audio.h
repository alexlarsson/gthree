#pragma once
#include "physics.h"

void marble_audio_open (void);
void marble_audio_contact (PhysicsContact contact);
void marble_audio_result (int won);
void marble_audio_quiet (void);
void marble_audio_close (void);
