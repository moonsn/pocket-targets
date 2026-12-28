/* SPDX-License-Identifier: Apache-2.0 */

/* Changed from boards/sf32lb57-epd-gyd7n6/bsp_audio.c of
 * OpenSiFli/SiFli-EPD-Platform at 9ecfa95c: without its volume tables. */

#include "bsp_board.h"

#ifdef AUDIO
#include <rtthread.h>

#define AMPLIFIER_PIN 54 /* CTRL of the NS4150B */

/* The SDK's audio server calls these around playback. */
void audio_hardware_pa_init(void);
void audio_hardware_pa_start(uint32_t samplerate, uint32_t reserved);
void audio_hardware_pa_stop(void);

void audio_hardware_pa_init(void)
{
    BSP_GPIO_Set(AMPLIFIER_PIN, 0, 1);
}

void audio_hardware_pa_start(uint32_t samplerate, uint32_t reserved)
{
    (void)samplerate;
    (void)reserved;
    BSP_GPIO_Set(AMPLIFIER_PIN, 1, 1);
    rt_thread_mdelay(120); /* typical startup */
}

void audio_hardware_pa_stop(void)
{
    BSP_GPIO_Set(AMPLIFIER_PIN, 0, 1);
    rt_thread_mdelay(80); /* minimum time in shutdown */
}
#endif
