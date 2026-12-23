#if defined(COD2_X64)
#include "PC/qcommon/port_debug.h"
#endif
#include "common_types.h"
#include "imports.h"
#include <stddef.h>
#include <stdio.h>

extern byte *clc_ptr;
extern byte *cl_ptr;
extern byte *net_profile_dvar;
#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
extern int clc_x64_lastChallenge;
#endif

#define CLC_CHALLENGE_OFF offsetof(clientConnection_t, challenge)
#define CLC_RELIABLEACK_OFF offsetof(clientConnection_t, reliableAcknowledge)
#define CLC_RELIABLECMDS_OFF offsetof(clientConnection_t, reliableCommands)
#define CLC_SERVERMSGSEQ_OFF offsetof(clientConnection_t, serverMessageSequence)
#define CLC_SERVERCMDSEQ_OFF offsetof(clientConnection_t, serverCommandSequence)
#define CLC_SERVERCMDS_OFF offsetof(clientConnection_t, serverCommands)
#define CLC_NETCHAN_OFF offsetof(clientConnection_t, netchan)
#define CLC_NETCHAN_PPROF_OFF (offsetof(clientConnection_t, netchan) + offsetof(netchan_t, pProf))
#define CLC_POOBPROF_OFF offsetof(clientConnection_t, pOOBProf)

#define CL_SERVERID_OFF 0x8628

#define RELIABLECMD_SIZE 1024

extern Bool Netchan_TransmitNextFragment(netchan_t *chan);
extern Bool Netchan_Transmit(netchan_t *chan, int length, const byte *data);
extern void NetProf_PrepProfiling(netProfileInfo_t **pProf);
extern void NetProf_AddPacket(netProfileStream_t *stream, int iLength, qboolean bFragment);
extern void NetProf_UpdateStatistics(netProfileStream_t *stream);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern void CL_DrawString(int x, int y, const char *str, int color, int size);
extern Bool NET_SendPacket(netsrc_t sock, int length, const void *data, netadr_t to);
static int cl_decode_count = 0;

void CL_Netchan_Decode(byte *data, int size);
void CL_Netchan_TransmitNextFragment(netchan_t *chan);
void CL_Netchan_Transmit(netchan_t *chan, byte *data, int length);
void CL_Netchan_AddOOBProfilePacket(int iLength);
void CL_Netchan_SendOOBPacket(int iLength, const void *pData, netadr_t to);
void CL_Netchan_PrintProfileStats(qboolean bPrintToConsole);

void CL_Netchan_Decode(byte *data, int size)
{
    byte *clc_base;
    int reliableAcknowledge;
    const char *string;
    byte key;
    int challenge;
    int index;
    int i;
#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
    static int x64DecodeTraceCount;
    byte beforeTrace[16];
    int beforeTraceLen;
#endif

    clc_base = *(byte **)clc_ptr;

    reliableAcknowledge = ((clientConnection_t *)clc_base)->reliableAcknowledge;
    string = ((clientConnection_t *)clc_base)->reliableCommands[reliableAcknowledge & 0x7f];

    key = (byte)(((clientConnection_t *)clc_base)->serverMessageSequence);
    challenge = ((clientConnection_t *)clc_base)->challenge;
#if defined(COD2_X64)
    /* Mac 1.3 0x18feca: zero is the valid challenge for a listen connection.
       Reusing an earlier remote challenge corrupts its server messages. */
#else
#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
    if (!challenge) {
        challenge = clc_x64_lastChallenge;
    }
#endif
#endif
    key ^= (byte)challenge;

    index = 0;
#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
    beforeTraceLen = size < (int)sizeof(beforeTrace) ? size : (int)sizeof(beforeTrace);
    for (i = 0; i < beforeTraceLen; ++i) {
        beforeTrace[i] = data[i];
    }
#endif
    for (i = 0; i < size; i++) {
        byte ch;

        if (string[index] == '\0') {
            ch = (unsigned char)string[0];
            index = 1;
        } else {
            ch = (unsigned char)string[index];
            index++;
        }

        key ^= (byte)(ch << (i & 1));

        data[i] ^= key;
    }

#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
#if defined(COD2_X64)
    if (COD2_NATIVE_TRACE_ENABLED() && x64DecodeTraceCount < 12) {
#else
    if (x64DecodeTraceCount < 12) {
#endif
        FILE *f = fopen("x64_netchan_trace.txt", "a");
        if (f) {
            fprintf(f,
                    "cldec[%d] size=%d relAck=%d seq=%d challenge=%d keyEnd=%02x string=\"%.48s\" before:",
                    x64DecodeTraceCount,
                    size,
                    reliableAcknowledge,
                    ((clientConnection_t *)clc_base)->serverMessageSequence,
                    challenge,
                    key,
                    string);
            for (i = 0; i < beforeTraceLen; ++i) {
                fprintf(f, " %02x", beforeTrace[i]);
            }
            fprintf(f, " after:");
            for (i = 0; i < beforeTraceLen; ++i) {
                fprintf(f, " %02x", data[i]);
            }
            fprintf(f, "\n");
            fclose(f);
        }
        x64DecodeTraceCount++;
    }
#endif
}

void CL_Netchan_TransmitNextFragment(netchan_t *chan)
{
    Netchan_TransmitNextFragment(chan);
}

void CL_Netchan_Transmit(netchan_t *chan, byte *data, int length)
{
    byte *clc_base;
    int serverCommandSequence;
    const char *string;
    byte key;
    int index;
    int dataSize;
    byte *encodeData;
    int i;

    dataSize = length - 9;
    encodeData = data + 9;

    clc_base = *(byte **)clc_ptr;

    serverCommandSequence = ((clientConnection_t *)clc_base)->serverCommandSequence;
    string = ((clientConnection_t *)clc_base)->serverCommands[serverCommandSequence & 0x7f];

    key = (byte)((*(clientActive_t **)cl_ptr)->serverId);
    key ^= (byte)(((clientConnection_t *)clc_base)->challenge);
    key ^= (byte)(*(int *)(clc_base + CLC_SERVERMSGSEQ_OFF));

    index = 0;
    for (i = 0; i < dataSize; i++) {
        byte ch;

        if (string[index] == '\0') {
            ch = (unsigned char)string[0];
            index = 1;
        } else {
            ch = (unsigned char)string[index];
            index++;
        }

        key ^= (byte)(ch << (i & 1));

        encodeData[i] ^= key;
    }

    Netchan_Transmit(chan, length, data);
}

void CL_Netchan_AddOOBProfilePacket(int iLength)
{
    byte *clc_base;
    netProfileInfo_t *pOOBProf;

    if (((const dvar_t *)*(byte **)net_profile_dvar)->current.integer == 0)   /* was dvar+8 (x86 current offset; x64 is 16) */
        return;

    clc_base = *(byte **)clc_ptr;
    NetProf_PrepProfiling(&((clientConnection_t *)clc_base)->pOOBProf);
    pOOBProf = ((clientConnection_t *)clc_base)->pOOBProf;
    NetProf_AddPacket(&pOOBProf->send, iLength, 0);
}

void CL_Netchan_SendOOBPacket(int iLength, const void *pData, netadr_t to)
{
    byte *clc_base;

    if (*(int *)pData != -1) {
        Com_Printf("CL_Netchan_SendOOBPacket used to send non-OOB packet.\n");
    }

    clc_base = *(byte **)clc_ptr;
    NetProf_PrepProfiling(&((clientConnection_t *)clc_base)->pOOBProf);

    NET_SendPacket(NS_CLIENT1, iLength, pData, to);

    if (((const dvar_t *)*(byte **)net_profile_dvar)->current.integer == 0)   /* was dvar+8 (x86 current offset; x64 is 16) */
        return;

    NetProf_PrepProfiling(&((clientConnection_t *)clc_base)->pOOBProf);
    NetProf_AddPacket(&((clientConnection_t *)clc_base)->pOOBProf->send, iLength, 0);
}

#if COD2_RECONCILED
extern int Dvar_GetInt(const char *dvarName);

static void CL_Netchan_ProfileLine(const char *line, qboolean console, int *y, int step)
{
    if (console) {
        Com_Printf("%s\n", line);
    } else {
        *y += step;
        CL_DrawString(0x20, *y, line, 0, Dvar_GetInt("cl_profileTextHeight"));
    }
}

void CL_Netchan_PrintProfileStats(qboolean bPrintToConsole)
{
    char line[1024];
    int y = 0x5a;
    int sent = 0;
    int received = 0;
    clientConnection_t *connection = *(clientConnection_t **)clc_ptr;
    netProfileInfo_t *profile = connection->netchan.pProf;
    netProfileInfo_t *oob = connection->pOOBProf;

    if (profile) {
        NetProf_UpdateStatistics(&profile->send);
        NetProf_UpdateStatistics(&profile->recieve);
    }
    if (oob) {
        NetProf_UpdateStatistics(&oob->send);
        NetProf_UpdateStatistics(&oob->recieve);
    }

    if (bPrintToConsole)
        Com_Printf("\n\n");
    Com_sprintf(line, sizeof(line), "====================");
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0);
    Com_sprintf(line, sizeof(line), "Client Network Profile:");
    if (bPrintToConsole) {
        Com_Printf("%s\n\n", line);
    } else {
        CL_Netchan_ProfileLine(line, 0, &y, 0xa);
        y += 0xa;
    }
    Com_sprintf(line, sizeof(line), "      Source    bps   max   min frag%%");
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0xa);

    connection = *(clientConnection_t **)clc_ptr;
    oob = connection->pOOBProf;
    if (oob) {
        sent = oob->send.iBytesPerSecond;
        received = oob->recieve.iBytesPerSecond;
        Com_sprintf(line, sizeof(line), "    OOB Sent: %5i %5i %5i    -",
                    sent, oob->send.iLargestPacket, oob->send.iSmallestPacket);
    } else {
        Com_sprintf(line, sizeof(line), "    OOB Sent:     0     0     0    -");
    }
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0xa);
    if (oob) {
        Com_sprintf(line, sizeof(line), "OOB Recieved: %5i %5i %5i    -",
                    received, oob->recieve.iLargestPacket, oob->recieve.iSmallestPacket);
    } else {
        Com_sprintf(line, sizeof(line), "OOB Recieved:     0     0     0    -");
    }
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0xa);

    connection = *(clientConnection_t **)clc_ptr;
    profile = connection->netchan.pProf;
    if (profile) {
        sent += profile->send.iBytesPerSecond;
        received += profile->recieve.iBytesPerSecond;
        Com_sprintf(line, sizeof(line), "        Sent: %5i %5i %5i  %3i%%",
                    profile->send.iBytesPerSecond, profile->send.iLargestPacket,
                    profile->send.iSmallestPacket, profile->send.iFragmentPercentage);
    } else {
        Com_sprintf(line, sizeof(line), "        Sent:     0     0     0    0%");
    }
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0xa);
    if (profile) {
        Com_sprintf(line, sizeof(line), "    Recieved: %5i %5i %5i  %3i%%",
                    profile->recieve.iBytesPerSecond, profile->recieve.iLargestPacket,
                    profile->recieve.iSmallestPacket, profile->recieve.iFragmentPercentage);
    } else {
        Com_sprintf(line, sizeof(line), "    Recieved:     0     0     0    0%");
    }
    /* Mac 0x1903f0/0x19041d draws this row once, then the total. */
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0xa);
    Com_sprintf(line, sizeof(line), "       Total: %5i", sent + received);
    CL_Netchan_ProfileLine(line, bPrintToConsole, &y, 0xa);
}
#else
void CL_Netchan_PrintProfileStats(qboolean bPrintToConsole)
{
    char szLine[1024];
    int iYPos;
    int iTotalBPSSent;
    int iTotalBPSRecieved;
    byte *clc_base;
    netProfileInfo_t *pOOBProf;
    netProfileInfo_t *pProf;

    clc_base = *(byte **)clc_ptr;

    pProf = ((clientConnection_t *)clc_base)->netchan.pProf;
    if (pProf != NULL) {
        NetProf_UpdateStatistics(&pProf->send);
        NetProf_UpdateStatistics(&pProf->recieve);
    }

    pOOBProf = ((clientConnection_t *)clc_base)->pOOBProf;
    if (pOOBProf != NULL) {
        NetProf_UpdateStatistics(&pOOBProf->send);
        NetProf_UpdateStatistics(&pOOBProf->recieve);
    }

    if (bPrintToConsole) {
        Com_Printf("\n\n");
    }

    Com_sprintf(szLine, 0x400, "====================");
    if (bPrintToConsole) {
        Com_Printf("%s\n", szLine);
        iYPos = 0x50;
    } else {
        CL_DrawString(0x20, 0x5a, szLine, 0, 0xa);
        iYPos = 0x5a;
    }

    Com_sprintf(szLine, 0x400, "Client Network Profile:");
    if (bPrintToConsole) {
        Com_Printf("%s\n\n", szLine);
    } else {
        CL_DrawString(0x20, iYPos + 0xa, szLine, 0, 0xa);
        iYPos += 0x14;
    }

    Com_sprintf(szLine, 0x400, "      Source    bps   max   min frag%%");
    if (bPrintToConsole) {
        Com_Printf("%s\n", szLine);
    } else {
        iYPos += 0xa;
        CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
    }

    clc_base = *(byte **)clc_ptr;
    pOOBProf = ((clientConnection_t *)clc_base)->pOOBProf;
    if (pOOBProf != NULL) {
        iTotalBPSSent = pOOBProf->send.iBytesPerSecond;
        iTotalBPSRecieved = pOOBProf->recieve.iBytesPerSecond;

        Com_sprintf(szLine, 0x400, "    OOB Sent: %5i %5i %5i    -",
                    iTotalBPSSent,
                    pOOBProf->send.iLargestPacket,
                    pOOBProf->send.iSmallestPacket);
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }

        Com_sprintf(szLine, 0x400, "OOB Recieved: %5i %5i %5i    -",
                    pOOBProf->recieve.iBytesPerSecond,
                    pOOBProf->recieve.iLargestPacket,
                    pOOBProf->recieve.iSmallestPacket);
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }
    } else {

        Com_sprintf(szLine, 0x400, "    OOB Sent:     0     0     0    -");
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }

        Com_sprintf(szLine, 0x400, "OOB Recieved:     0     0     0    -");
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }

        iTotalBPSSent = 0;
        iTotalBPSRecieved = 0;
    }

    clc_base = *(byte **)clc_ptr;
    pProf = ((clientConnection_t *)clc_base)->netchan.pProf;
    if (pProf != NULL) {
        iTotalBPSSent += pProf->send.iBytesPerSecond;
        iTotalBPSRecieved += pProf->recieve.iBytesPerSecond;

        Com_sprintf(szLine, 0x400, "        Sent: %5i %5i %5i  %3i%%",
                    pProf->send.iBytesPerSecond,
                    pProf->send.iLargestPacket,
                    pProf->send.iSmallestPacket,
                    pProf->send.iFragmentPercentage);
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }

        Com_sprintf(szLine, 0x400, "    Recieved: %5i %5i %5i  %3i%%",
                    pProf->recieve.iBytesPerSecond,
                    pProf->recieve.iLargestPacket,
                    pProf->recieve.iSmallestPacket,
                    pProf->recieve.iFragmentPercentage);
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }
    } else {

        Com_sprintf(szLine, 0x400, "        Sent:     0     0     0    0%");
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }

        Com_sprintf(szLine, 0x400, "    Recieved:     0     0     0    0%");
        if (bPrintToConsole) {
            Com_Printf("%s\n", szLine);
        } else {
            iYPos += 0xa;
            CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
        }
    }

    iYPos += 0xa;
    if (!bPrintToConsole) {
        CL_DrawString(0x20, iYPos, szLine, 0, 0xa);
    }

    Com_sprintf(szLine, 0x400, "       Total: %5i",
                iTotalBPSSent + iTotalBPSRecieved);
    if (bPrintToConsole) {
        Com_Printf("%s\n", szLine);
    } else {
        CL_DrawString(0x20, iYPos + 0xa, szLine, 0, 0xa);
    }
}
#endif
