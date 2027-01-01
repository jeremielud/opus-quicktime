#ifndef COMPONENT_H
#define COMPONENT_H
#include <QuickTime/QuickTime.h>
#include "source.h"
#define kXiphDataRef 'XiPc'          /* our data reference type: xiph_ref, then the original reference */
/* Argument i (1..n) of a component call with n arguments: one long-sized slot each, stored in reverse. */
#define PARAM(t, i, n) (*(t *)&params->params[(n) - (i)])
/* PowerPC is big-endian: a short argument sits in the low half of its slot. */
#define PARAM_SHORT(i, n) ((short)PARAM(long, i, n))

typedef struct { OSType type; UInt32 div; } xiph_ref;   /* div: sample rate reduction, 1 = none */
typedef struct { DataHandler dh; int64_t size; } datafile;
OSErr datafile_open(datafile *d, Handle ref, OSType type);
void  datafile_close(datafile *d);
long  datafile_read(void *ctx, int64_t pos, void *buf, long n);
#endif
