/* SPDX-License-Identifier: MIT */
#include "epd_speaker.h"

#include <rtthread.h>

#include "audio_server.h"
#include "quickjs.h"

#define MAX_VOLUME 15
/* Samples of a write. */
#define CHUNK 480u
/* Kept in the SDK's cache: more than the longest stall of a thread above this one. */
#define AHEAD_MS 200u
#define CACHE_MS 300u
/* From the SDK's cache to the speaker: two DMA buffers of 10 ms. */
#define PIPELINE_MS 20
#define STACK_BYTES 3072u
/* Above the main thread, which draws, and below the audio server. */
#define PRIORITY (RT_THREAD_PRIORITY_MIDDLE - 2)

static epd_speaker_track track;
static rt_sem_t wake;
/* The last request; the thread drops what it does when `request` changes. */
static volatile uint32_t request;
static volatile bool wanted;
static volatile uint32_t start_ms;
static volatile uint8_t loudness;
/* rt_tick_get() in milliseconds when the first sample was heard, as of the last write. */
static volatile uint32_t heard_ms;
static volatile bool playing;

typedef struct {
  uint32_t at; /* sample */
  int32_t value;
  int32_t index;
} decoder;

static int16_t decode(decoder *state) {
  static const int8_t turn[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  static const uint16_t steps[89] = {
      7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,
      25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,
      88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,   253,   279,
      307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,
      1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,
      3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487,
      12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
  const unsigned code = track.data[state->at / 2u] >> (state->at % 2u * 4u) & 15u;
  const int32_t step = steps[state->index];
  int32_t change = step >> 3;
  if ((code & 1u) != 0u) change += step >> 2;
  if ((code & 2u) != 0u) change += step >> 1;
  if ((code & 4u) != 0u) change += step;
  state->value += (code & 8u) != 0u ? -change : change;
  if (state->value > INT16_MAX) state->value = INT16_MAX;
  if (state->value < INT16_MIN) state->value = INT16_MIN;
  state->index += turn[code & 7u];
  if (state->index < 0) state->index = 0;
  if (state->index > 88) state->index = 88;
  ++state->at;
  return (int16_t)state->value;
}

static uint32_t now_ms(void) {
  return (uint32_t)((uint64_t)rt_tick_get() * 1000u / RT_TICK_PER_SECOND);
}

static int on_event(audio_server_callback_cmt_t command, void *data, uint32_t reserved) {
  (void)command;
  (void)data;
  (void)reserved;
  return 0;
}

/* All of it, unless another request comes. */
static bool write(audio_client_t client, int16_t *samples, uint32_t count, uint32_t serial) {
  for (;;) {
    if (request != serial)
      return false;
    const int accepted = audio_write(client, (uint8_t *)samples, count * sizeof(*samples));
    if (accepted > 0)
      return true;
    if (accepted < -1)
      return false;
    rt_thread_mdelay(5);
  }
}

static void play(uint32_t serial) {
  static int16_t samples[CHUNK];
  const uint32_t rate = track.rate, total = track.bytes * 2u;
  audio_parameter_t format = {.write_samplerate = rate,
                              .write_bits_per_sample = 16,
                              .write_channnel_num = 1,
                              .write_cache_size = rate * 2u * CACHE_MS / 1000u};
  (void)audio_server_set_private_volume(AUDIO_TYPE_LOCAL_MUSIC, loudness);
  const audio_client_t client =
      audio_open2(AUDIO_TYPE_LOCAL_MUSIC, AUDIO_TX, &format, on_event, NULL, AUDIO_DEVICE_SPEAKER);
  if (client == NULL) {
    rt_kprintf("[speaker] audio_open failed\n");
    return;
  }
  decoder state = {0};
  bool running = false;
  while (request == serial && state.at < total) {
    uint32_t bytes = 0;
    (void)audio_ioctl(client, AUDIO_IOCTL_BYTES_IN_CACHE, &bytes);
    const uint32_t cached = bytes / (rate * 2u / 1000u);
    if (cached >= AHEAD_MS) {
      rt_thread_mdelay(5);
      continue;
    }
    uint32_t quiet = 0;
    if (!running) {
      /* What is written now is heard after the cache: silence until then. */
      const int32_t early = (int32_t)(start_ms - now_ms()) - (int32_t)cached - PIPELINE_MS;
      const int32_t gap = early * (int32_t)(rate / 1000u);
      quiet = gap <= 0 ? 0u : gap >= (int32_t)CHUNK ? CHUNK : (uint32_t)gap;
      running = quiet < CHUNK;
      for (int32_t late = gap; late < 0 && state.at < total; ++late)
        (void)decode(&state);
    }
    const uint32_t before = state.at;
    for (uint32_t i = 0; i < CHUNK; ++i)
      samples[i] = i < quiet || state.at >= total ? 0 : decode(&state);
    if (running) {
      heard_ms = now_ms() + cached + PIPELINE_MS + quiet / (rate / 1000u) - before / (rate / 1000u);
      playing = true;
    }
    if (!write(client, samples, CHUNK, serial))
      break;
  }
  playing = false;
  if (request == serial)
    rt_thread_mdelay(AHEAD_MS + PIPELINE_MS);
  (void)audio_close(client);
}

static void run(void *context) {
  (void)context;
  uint32_t served = 0;
  for (;;) {
    (void)rt_sem_take(wake, RT_WAITING_FOREVER);
    const uint32_t serial = request;
    if (serial == served || !wanted)
      continue;
    served = serial;
    play(serial);
  }
}

static bool ask(bool play_it) {
  if (wake == RT_NULL) {
    if (!play_it)
      return true;
    wake = rt_sem_create("speaker", 0, RT_IPC_FLAG_FIFO);
    const rt_thread_t thread =
        wake == RT_NULL ? RT_NULL
                        : rt_thread_create("speaker", run, RT_NULL, STACK_BYTES, PRIORITY, 10);
    if (thread == RT_NULL)
      return false;
    (void)rt_thread_startup(thread);
  }
  wanted = play_it;
  ++request;
  return rt_sem_release(wake) == RT_EOK;
}

void epd_speaker_set_track(const epd_speaker_track *next) { track = *next; }

bool epd_speaker_play(uint32_t at_ms, uint8_t volume) {
  if (track.data == NULL || track.bytes == 0u)
    return false;
  start_ms = at_ms;
  loudness = volume > MAX_VOLUME ? MAX_VOLUME : volume;
  return ask(true);
}

void epd_speaker_stop(void) { (void)ask(false); }

bool epd_speaker_position(int32_t *at_ms, int32_t *late_ms) {
  *at_ms = (int32_t)(now_ms() - heard_ms);
  *late_ms = (int32_t)(heard_ms - start_ms);
  return playing;
}

/* ---- JavaScript ---------------------------------------------------------------- */

static JSValue js_play(JSContext *js, JSValueConst self, int argc, JSValueConst *argv) {
  (void)self;
  double at = 0;
  int32_t volume = 0;
  if (argc < 2 || JS_ToFloat64(js, &at, argv[0]) != 0 || JS_ToInt32(js, &volume, argv[1]) != 0)
    return JS_EXCEPTION;
  if (!(at >= 0) || at > UINT32_MAX || volume < 0 || volume > MAX_VOLUME)
    return JS_ThrowRangeError(js, "play takes a time in milliseconds and a volume of 0 to 15");
  return JS_NewBool(js, epd_speaker_play((uint32_t)at, (uint8_t)volume));
}

static JSValue js_stop(JSContext *js, JSValueConst self, int argc, JSValueConst *argv) {
  (void)js;
  (void)self;
  (void)argc;
  (void)argv;
  epd_speaker_stop();
  return JS_UNDEFINED;
}

void epd_speaker_guest_ready(void *context, struct JSContext *js) {
  (void)context;
  JSValue global = JS_GetGlobalObject(js);
  JSValue speaker = JS_NewObject(js);
  if (JS_IsException(speaker) ||
      JS_SetPropertyStr(js, speaker, "play", JS_NewCFunction(js, js_play, "play", 2)) < 0 ||
      JS_SetPropertyStr(js, speaker, "stop", JS_NewCFunction(js, js_stop, "stop", 0)) < 0 ||
      JS_SetPropertyStr(js, global, "epaperSpeaker", speaker) < 0)
    rt_kprintf("[speaker] globalThis.epaperSpeaker is missing\n");
  JS_FreeValue(js, global);
}
