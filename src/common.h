#ifndef COMMON_H
#define COMMON_H
#define kOpusFormat    'Opus'
#define kFabricant     'OpQT'
/* PARAM(type, i, n): argument i (1..n) of a component call with n arguments, one per long-sized slot.
   32-bit: stored in reverse, instance last. 64-bit: stored in order, instance first. */
#if __LP64__
#define PARAM(t, i, n) (*(t *)&params->params[i])
#else
#define PARAM(t, i, n) (*(t *)&params->params[(n) - (i)])
#endif
#endif
