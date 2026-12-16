#ifndef RIFT_SCORE_H
#define RIFT_SCORE_H

/* The mixer owns this synthesizer. Not a decoded or pre-rendered track. */
void score_reset(void);
void score_sample(float *left, float *right);
int score_position(void);
int score_length(void);

#endif
