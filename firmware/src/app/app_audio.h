/*
 * app_audio.h — UAC1 playback path: iso OUT → buffer ring → WM8904.
 */

#ifndef APP_AUDIO_H
#define APP_AUDIO_H

#include <stdbool.h>

void APP_Audio_Init(void);

/* CONFIGURED / deconfigure hooks (register/deregister the audio function
 * driver event handler). */
void APP_Audio_USBConfigured(void);
void APP_Audio_USBDeconfigured(void);

/* Main-loop task: codec open retry + stream re-priming after stalls. */
void APP_Audio_Task(void);

#endif /* APP_AUDIO_H */
