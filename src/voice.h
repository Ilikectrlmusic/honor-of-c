#ifndef RIFT_VOICE_H
#define RIFT_VOICE_H

typedef struct {
    const short *pcm;
    int frames;
} Speech;

/* Only the main mixer may acquire a speech clip. The fallback span may be
   overwritten by the next acquisition; a line keeps the same span until done. */
int voice_init(void);
Speech voice_line(int event);
void voice_start(void);
void voice_stop(void);

#ifdef RIFT_CAPTURE
int voice_wait(unsigned milliseconds);
int voice_live_count(void);
#endif
#endif
