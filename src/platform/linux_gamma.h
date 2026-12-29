#ifndef COD2_LINUX_GAMMA_H
#define COD2_LINUX_GAMMA_H

void LinuxGamma_SetRamp(const unsigned short *entries);
int LinuxGamma_Apply(void *deviceObject);
void LinuxGamma_Release(void);

#endif
