#ifndef COD2_CONFINED_H
#define COD2_CONFINED_H

/* For the programs that read a stranger's file for the launcher (demofacts, mapplan): the file is opened, then
 * everything the system lets a program give up is given up, and only then is the first byte read. */

#include <stddef.h>
#include <stdio.h>

/* The file named by an argument, and only if it is a file on a disk. NULL when it cannot be opened. */
FILE *Confined_Open(int argument, char **argv);

/* No other file, no network, no child process, no more than this much memory, output and time of the processor.
 * 0 when the system refused. */
int Confined_GiveUpRights(size_t memory, size_t output, int seconds);

/* A failure ends the program without a window of the system's. */
void Confined_Begin(void);

/* Writes to the standard output as it is, without changed line ends. 0 when it failed. */
int Confined_Write(const char *text, size_t length);

#endif
