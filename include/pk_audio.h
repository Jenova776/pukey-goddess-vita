#ifndef PK_AUDIO_H
#define PK_AUDIO_H

/* Saida de audio do Vita: mixer em thread propria (sceAudioOut MAIN, 48 kHz estereo) com vozes que tocam
 * USoundWave UEBA direto do IoStore (pk_ueba). Taxas != 48 kHz sao reamostradas (linear); mono vira estereo. */

#include "pk_iostore.h"

#define PK_AUDIO_RATE   48000
#define PK_AUDIO_GRAIN  1024
#define PK_AUDIO_VOICES 19   /* 16 para tudo + PK_AUDIO_KEEP so para falas e trilhas */
#define PK_AUDIO_KEEP 3

int  pk_audio_init(PkIoStore *ios);
void pk_audio_shutdown(void);

/* barramentos de volume do usuario (SC_Master/SC_BGM/SC_SE/SC_Voice do jogo): ganho final = voz x geral x barramento */
enum { PK_AUDIO_BUS_MASTER = 0, PK_AUDIO_BUS_BGM, PK_AUDIO_BUS_SE, PK_AUDIO_BUS_VOICE, PK_AUDIO_BUS_COUNT };

/* uasset_path: caminho do USoundWave no IoStore. Retorna id da voz (>0) ou <0. pk_audio_play = barramento SE. */
int  pk_audio_play(const char *uasset_path, float volume, int loop);
int  pk_audio_play_bus(const char *uasset_path, float volume, int loop, int bus);
/* igual, comecando na posicao em que a voz 'from' esta (modulo a duracao): bKeepPlaybackPosition do BCS_BGMPlayParams */
int  pk_audio_play_from(const char *uasset_path, float volume, int loop, int bus, int from);
/* Set/ClearVoiceEffect: perfil Abyss no barramento de voz (pk_voicefx.h) */
void pk_audio_voice_effect(int on, float fade);
void pk_audio_set_bus_gain(int bus, float gain);
void pk_audio_stop(int voice);
void pk_audio_set_volume(int voice, float volume);
/* 1 = congela as vozes que estao tocando, menos a trilha (as abertas depois tocam); 0 = seguem de onde pararam */
void pk_audio_pause(int on);
int  pk_audio_is_playing(int voice);
/* segundos ja tocados; -1 = nao esta tocando (ou ainda abrindo) */
float pk_audio_time(int voice);

/* Diagnostico: maior tempo (us) gasto para mixar um grao (limite ~21333 us). */
unsigned pk_audio_worst_mix_us(void);
unsigned pk_audio_avg_mix_us(void);
unsigned pk_audio_recent_mix_us(void);   /* media por grao desde a ultima chamada (linha [PERF]) */

#endif /* PK_AUDIO_H */
