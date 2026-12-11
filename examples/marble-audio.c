#include "marble-audio.h"
#include <glib.h>

#ifdef HAVE_SDL2
#include <SDL.h>
#include <math.h>

static SDL_AudioDeviceID device;
static float speed, volume, resonance, strike, pitch;
static float ring, envelope, level;
static Uint32 seed = 41;
static const float finish_notes[] = { 523.25f, 659.25f, 783.99f, 1046.5f };
static const float timeout_notes[] = { 349.23f, 293.66f, 196.f };
static const float *notes;
static int note_count, note_frame;

static float
rolling_sample (float random)
{
  static float fraction, previous, next, displacement, velocity, mean;
  /* Sample surface irregularities by distance, then let the contact resonate. */
  fraction += speed / (48000.f * .008f);
  if (fraction >= 1)
    {
      fraction -= floorf (fraction);
      previous = next;
      next = random;
    }
  float profile = previous + (next - previous) * fraction;
  velocity += resonance * (profile - displacement - .95f * velocity);
  displacement += resonance * velocity;
  mean += .0045f * (displacement - mean);
  return displacement - mean;
}

static void
mix (void *data, Uint8 *stream, int length)
{
  float *samples = (float *) stream;
  if (strike > 0)
    {
      envelope = fmaxf (envelope, strike);
      ring = 0;
      strike = 0;
    }
  for (int i = 0; i < length / (int) sizeof (float); i++)
    {
      seed = seed * 1664525u + 1013904223u;
      float random = (seed >> 8) / 8388608.f - 1.f;
      level += (volume - level) * (volume > level ? .002f : .0006f);
      float roll = level * rolling_sample (random);
      float impact = envelope * (.62f * sinf (ring) + .25f * sinf (ring * 2.71f) + .1f * random);
      ring += pitch * (2 * G_PI / 48000.f);
      envelope *= .9988f;
      float cue = 0;
      if (notes)
        {
          int beat = note_frame / 9600;
          float t = (note_frame % 9600) / 48000.f;
          float phase = 2 * G_PI * notes[beat] * t;
          float gain = MIN (1.f, t * 140) * expf (-12 * t) * MIN (1.f, (.2f - t) * 100);
          cue = .27f * gain * (sinf (phase) + .23f * sinf (2 * phase));
          if (++note_frame >= note_count * 9600)
            notes = NULL;
        }
      samples[i] = CLAMP (roll + impact + cue, -1.f, 1.f);
    }
}

void
marble_audio_open (void)
{
  if (SDL_InitSubSystem (SDL_INIT_AUDIO) != 0)
    return;
  SDL_AudioSpec want = { 0 };
  want.freq = 48000;
  want.channels = 1;
  want.format = AUDIO_F32SYS;
  want.samples = 512;
  want.callback = mix;
  device = SDL_OpenAudioDevice (NULL, 0, &want, NULL, 0);
  if (device)
    SDL_PauseAudioDevice (device, 0);
}

void
marble_audio_contact (PhysicsContact c)
{
  if (!device)
    return;
  SDL_LockAudioDevice (device);
  speed = c.speed;
  float hz = c.surface == SURFACE_METAL ? 330.f : c.surface == SURFACE_RUBBER ? 128.f : 218.f;
  resonance = (2 * G_PI / 48000.f) * hz;
  volume = c.grounded && speed > .08f ? .19f * sqrtf (MIN (speed / 12.f, 1.f)) : 0;
  if (c.impact > .55f)
    {
      float strength = MIN (.62f, c.impact * .060f);
      if (strength >= strike)
        {
          strike = strength;
          pitch = c.wall_hit ? 1880 : c.surface == SURFACE_RUBBER ? 210 : 740;
        }
    }
  SDL_UnlockAudioDevice (device);
}

void
marble_audio_result (int won)
{
  if (!device)
    return;
  SDL_LockAudioDevice (device);
  notes = won ? finish_notes : timeout_notes;
  note_count = won ? G_N_ELEMENTS (finish_notes) : G_N_ELEMENTS (timeout_notes);
  note_frame = 0;
  volume = strike = 0;
  SDL_UnlockAudioDevice (device);
}

void
marble_audio_quiet (void)
{
  if (!device)
    return;
  SDL_LockAudioDevice (device);
  volume = strike = 0;
  SDL_UnlockAudioDevice (device);
}

void
marble_audio_close (void)
{
  if (device)
    SDL_CloseAudioDevice (device);
  SDL_QuitSubSystem (SDL_INIT_AUDIO);
}
#else
void
marble_audio_result (int won)
{
}
void
marble_audio_open (void)
{
}
void
marble_audio_contact (PhysicsContact contact)
{
}
void
marble_audio_quiet (void)
{
}
void
marble_audio_close (void)
{
}
#endif
