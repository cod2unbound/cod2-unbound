#ifndef COD2_WIN_FILM_H
#define COD2_WIN_FILM_H

#include "platform/cod2x_film_gl.h"

const char *Win_D3D9_ApplyFilm(void *device, const Cod2xFilmPass *pass);
void Win_D3D9_ReleaseFilm(void);

#endif
