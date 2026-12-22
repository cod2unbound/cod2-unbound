#include "common_types.h"
#include "imports.h"
#include <string.h>

int XModelGetStaticBounds(const XModel *model, vec3_t *axis, vec_t *mins, vec_t *maxs);
XModel *XModelLoad(const char *name, Alloc_t Alloc, Alloc_t AllocColl);

extern void MatrixTransformVector(const float *in1, const float (*in2)[3], float *out);
extern void QuatMultiply(const float *in1, const float *in2, float *out);
extern XModelParts *XModelPartsFindData(const char *name);
extern void XModelPartsSetData(const char *name, XModelParts *modelParts, Alloc_t Alloc);
extern XModelSurfs *XModelSurfsFindData(const char *name);
extern void XModelSurfsSetData(const char *name, XModelSurfs *modelSurfs, Alloc_t Alloc);
extern XSurface *XModelReadSurface(XModel *model, int *partBits, const byte **pos, Alloc_t Alloc);
extern void XModelFree(XModel *model);
extern trXSkin_t *R_LoadXSkins(XModel *model);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern int FS_ReadFile(const char *qpath, void **buffer);
extern void FS_FreeFile(void *buffer);
extern void Com_Printf(const char *fmt, ...);
extern unsigned int SL_GetString_(const char *str, unsigned int user, int type);
extern unsigned int SL_GetStringOfLen(const char *str, unsigned int user, unsigned int len, int type);

extern float floorf(float x);
extern float sqrtf(float x);
extern refexport_t re;

int XModelGetStaticBounds(const XModel *model, vec3_t *axis, vec_t *mins, vec_t *maxs)
{
    int i, k, j;
    XModelCollSurf *csurf;
    vec3_t corner;
    vec3_t rotated;

    if (!model->numCollSurfs) {
        return 0;
    }

    mins[0] = 3.4028234663852886e+38f;
    mins[1] = 3.4028234663852886e+38f;
    mins[2] = 3.4028234663852886e+38f;
    maxs[0] = -3.4028234663852886e+38f;
    maxs[1] = -3.4028234663852886e+38f;
    maxs[2] = -3.4028234663852886e+38f;

    if (model->numCollSurfs <= 0) {
        return 1;
    }

    for (i = 0; i < model->numCollSurfs; i++) {
        csurf = &model->collSurfs[i];

        for (k = 0; k < 8; k++) {

            if (k & 1) {
                corner[0] = csurf->mins[0];
            } else {
                corner[0] = csurf->maxs[0];
            }

            if (k & 2) {
                corner[1] = csurf->mins[1];
            } else {
                corner[1] = csurf->maxs[1];
            }

            if (k & 4) {
                corner[2] = csurf->mins[2];
            } else {
                corner[2] = csurf->maxs[2];
            }

            MatrixTransformVector(corner, axis, rotated);

            for (j = 1; j < 4; j++) {
                if (mins[j - 1] > rotated[j - 1]) {
                    mins[j - 1] = rotated[j - 1];
                }
                if (rotated[j - 1] > maxs[j - 1]) {
                    maxs[j - 1] = rotated[j - 1];
                }
            }
        }
    }

    return 1;
}

#if defined(COD2_X64)
/* The original believed every count in a model's files, which a map or a mod can
   bring along: it read past the end of a short file and wrote past its own
   blocks. These walk a file as the loader does, before anything is taken from
   it. A file that fails is treated like one that is missing. */

/* Past `count` texts, or NULL when they do not end inside the file. */
static const byte *XModelFile_SkipTexts(const byte *pos, const byte *end, int count)
{
    while (count-- > 0) {
        pos = memchr(pos, 0, (size_t)(end - pos));
        if (!pos)
            return NULL;
        pos++;
    }
    return pos;
}

static int XModelFile_Short(const byte *pos)
{
    short value;
    memcpy(&value, pos, 2);
    return value;
}

/* The surface names of every level of detail. */
static qboolean XModelFile_LodsFit(const XModelConfig *config, const byte *pos, const byte *end)
{
    int i;

    for (i = 0; i < 4; i++) {
        int count;

        if (config->entries[i].filename[0] == '\0')
            continue;
        if (end - pos < 2)
            return 0;
        count = XModelFile_Short(pos);
        if (count < 0)
            return 0;
        pos = XModelFile_SkipTexts(pos + 2, end, count);
        if (!pos)
            return 0;
    }
    return 1;
}

static qboolean XModelFile_PartsFit(const byte *pos, const byte *end)
{
    int children, roots, i;

    if (end - pos < 6)
        return 0;
    children = XModelFile_Short(pos + 2);
    roots = XModelFile_Short(pos + 4);
    pos += 6;
    if (children < 0 || roots < 0 || children + roots < 1)
        return 0;
    if (children + roots > 127)
        return children + roots <= 0x7fff; /* the loader names this one itself */
    if (end - pos < children * 19)
        return 0;
    /* A bone hangs on one before it; on itself, the walk up to the root never ends. */
    for (i = 0; i < children; i++, pos += 19) {
        if (pos[0] >= roots + i)
            return 0;
    }
    pos = XModelFile_SkipTexts(pos, end, children + roots);
    return pos && end - pos >= children + roots;
}

#    if !(COD2_APPLE_SDK && defined(DEDICATED))
/* The highest bone a set of part bits names, or -1. */
static int XModelSurfs_HighestBone(const XModelSurfs *surfs)
{
    const unsigned int *bits = (const unsigned int *)&surfs->partBits;
    int bone;

    for (bone = 127; bone >= 0; bone--) {
        if (bits[bone >> 5] & (1u << (bone & 31)))
            break;
    }
    return bone;
}

/* Surfaces another model loaded: at least as many as this one has names for?
   The list ends in a null entry. */
static qboolean XModelSurfs_Has(const XModelSurfs *surfs, int count)
{
    XSurface *const *list = (XSurface *const *)surfs->surfs;
    int i;

    for (i = 0; i < count; i++) {
        if (!list[i])
            return 0;
    }
    return 1;
}

static qboolean XModelFile_SurfsFit(const byte *pos, const byte *end, int surfCount)
{
    while (surfCount-- > 0) {
        int vertCount, triCount, bone, i;

        if (end - pos < 7)
            return 0;
        vertCount = XModelFile_Short(pos + 1);
        triCount = XModelFile_Short(pos + 3);
        bone = XModelFile_Short(pos + 5);
        pos += 7;
        /* The draw buffers hold 0x154a vertices of one surface, and the copy of
           the triangles always takes a pair. An odd count of them is rounded up
           in the same 16 bits. */
        if (vertCount < 0 || vertCount > 0x154a || triCount < 1 || triCount == 0x7fff)
            return 0;
        if (bone == -1) {
            int room;

            if (end - pos < 2)
                return 0;
            room = XModelFile_Short(pos);
            pos += 2;
            for (i = 0; i < vertCount; i++) {
                int weights;

                if (end - pos < 63)
                    return 0;
                weights = pos[48];
                bone = XModelFile_Short(pos + 49);
                if (bone < 0 || bone > 127)
                    return 0;
                pos += 63;
                room -= weights;
                if (weights) {
                    if (end - pos < 1 + weights * 16)
                        return 0;
                    for (pos++; weights > 0; weights--, pos += 16) {
                        bone = XModelFile_Short(pos);
                        if (bone < 0 || bone > 127)
                            return 0;
                    }
                }
            }
            if (room < 0)
                return 0;
        } else {
            if (bone < 0 || bone > 127 || end - pos < vertCount * 60)
                return 0;
            pos += vertCount * 60;
        }
        if (end - pos < triCount * 6)
            return 0;
        for (i = 0; i < triCount * 3; i++, pos += 2) {
            unsigned short index;
            memcpy(&index, pos, 2);
            if (index >= vertCount)
                return 0;
        }
    }
    return 1;
}
#    endif
#endif

XModel *XModelLoad(const char *name, Alloc_t Alloc, Alloc_t AllocColl)
{
    XModelConfig config;
    int nameLens[4];
    char filename[64];
    char partsFilename[64];
    void *buf;
    void *partsBuf;
    int i, j;
    XModel *model;
    const byte *pos;
    const byte *bufEnd = NULL;
    int size;
    XModelParts *modelParts;
    char *lodFilename;
    int lodIndex;
    const char *modelName;
    short modelNumSurfs;

    union {
        short s;
        int i;
        float f;
    } u;

    if (Com_sprintf(filename, 64, "xmodel/%s", name) < 0) {
        Com_Printf("^1ERROR: filename '%s' too long\n", filename);
        model = NULL;
        goto done;
    }

    i = FS_ReadFile(filename, &buf);
    if (i < 0) {
        Com_Printf("^1ERROR: xmodel '%s' not found\n", name);
        model = NULL;
        goto done;
    }

    if (i == 0) {
        Com_Printf("^1ERROR: xmodel '%s' has 0 length\n", name);
        goto version_error;
    }

    pos = (const byte *)buf;
    bufEnd = pos + i;
    if (i < 27)
        goto truncated_config;

    u.s = *(short *)pos;
    if (u.s != 0x14) {
#if defined(COD2_X64)
        Com_Printf("^1ERROR: xmodel '%s' out of date (version %d, expecting %d).\n", name, (int)(signed short)u.s, 0x14);
#else
        Com_Printf("^1ERROR: xmodel '%s' out of date (version %d, expecting %d).", name, (int)(signed short)u.s, 0x14);
#endif
    version_error:
        FS_FreeFile(buf);
        model = NULL;
        goto done;
    }

    config.flags = *(unsigned char *)(pos + 2);

    memcpy(&config.mins[0], pos + 3, 4);
    memcpy(&config.mins[1], pos + 7, 4);
    memcpy(&config.mins[2], pos + 11, 4);
    memcpy(&config.maxs[0], pos + 15, 4);
    memcpy(&config.maxs[1], pos + 19, 4);
    memcpy(&config.maxs[2], pos + 23, 4);

    {
        const byte *cur = pos + 27;

        for (i = 0; i < 4; i++) {
            const byte *nameEnd;
            size_t nameLen;

            if (bufEnd - cur < 4)
                goto truncated_config;
            memcpy(&config.entries[i].dist, cur, 4);
            cur += 4;
            nameEnd = memchr(cur, 0, (size_t)(bufEnd - cur));
            if (!nameEnd)
                goto truncated_config;

            nameLen = (size_t)(nameEnd - cur);
            if (nameLen >= sizeof(config.entries[i].filename))
                nameLen = sizeof(config.entries[i].filename) - 1;
            memcpy(config.entries[i].filename, cur, nameLen);
            config.entries[i].filename[nameLen] = '\0';
            cur = nameEnd + 1;
        }

#if defined(COD2_X64)
        if (bufEnd - cur < 8) /* the count of collision parts follows */
#else
        if (bufEnd - cur < 4)
#endif
            goto truncated_config;
        memcpy(&config.collLod, cur, 4);
        cur += 4;

        size = 0;
        for (j = 0; j < 4; j++) {
            nameLens[j] = strlen(config.entries[j].filename) + 1;
            size += nameLens[j];
        }

        size += sizeof(XModel);
        model = (XModel *)Alloc(size);
        model->memUsage = size;

        {
            int numCS;
            memcpy(&numCS, cur, 4);
            cur += 4;

#if defined(COD2_X64)
            /* Disk records have a triangle count followed by 36 bytes of
             * bounds, bone index, contents and flags; no native pointer. */
            if (numCS < 0 ||
                (size_t)numCS > (size_t)0x7fffffff / sizeof(XModelCollSurf) ||
                cur > bufEnd || (size_t)numCS > (size_t)(bufEnd - cur) / 40) {
#else
            if (numCS < 0 ||
                (size_t)numCS > (size_t)0x7fffffff / sizeof(XModelCollSurf) ||
                (cur + (long long)numCS * (long long)sizeof(XModelCollSurf)) > bufEnd) {
#endif
                Com_Printf("^1ERROR: xmodel '%s' has invalid numCollSurfs %d\n", name, numCS);
                FS_FreeFile(buf);
                model = NULL;
                goto done;
            }
            model->numCollSurfs = numCS;

            if (numCS != 0) {

                model->collSurfs = (XModelCollSurf *)AllocColl(numCS * sizeof(XModelCollSurf));

                if (model->numCollSurfs > 0) {
                    float epsilon = 0.0010000000474974513f;
                    for (i = 0; i < model->numCollSurfs; i++) {
                        XModelCollSurf *surf = &model->collSurfs[i];
                        int numTris;

#if defined(COD2_X64)
                        /* Each remaining surface needs its count and metadata,
                         * even when previous surfaces consumed triangle data. */
                        if (cur > bufEnd || (size_t)(bufEnd - cur) < 40) {
                            Com_Printf("^1ERROR: xmodel '%s' has invalid numCollSurfs %d\n", name, numCS);
                            FS_FreeFile(buf);
                            model = NULL;
                            goto done;
                        }
#endif
                        memcpy(&numTris, cur, 4);
                        cur += 4;

#if defined(COD2_X64)
                        if (numTris < 0 ||
                            (size_t)numTris > (size_t)0x7fffffff / sizeof(XModelCollTri) ||
                            (size_t)numTris > ((size_t)(bufEnd - cur) - 36) / 48) {
#else
                        if (numTris < 0 ||
                            (size_t)numTris > (size_t)0x7fffffff / sizeof(XModelCollTri) ||
                            (cur + (long long)numTris * (long long)sizeof(XModelCollTri)) > bufEnd) {
#endif
                            Com_Printf("^1ERROR: xmodel '%s' has invalid numCollTris %d\n", name, numTris);
                            FS_FreeFile(buf);
                            model = NULL;
                            goto done;
                        }
                        surf->numCollTris = numTris;

                        surf->collTris = (XModelCollTri *)AllocColl(numTris * sizeof(XModelCollTri));

                        if (surf->numCollTris > 0) {
                            for (j = 0; j < surf->numCollTris; j++) {
                                XModelCollTri *tri = &surf->collTris[j];

                                memcpy(&tri->plane[0], cur, 4);
                                cur += 4;
                                memcpy(&tri->plane[1], cur, 4);
                                cur += 4;
                                memcpy(&tri->plane[2], cur, 4);
                                cur += 4;
                                memcpy(&tri->plane[3], cur, 4);
                                cur += 4;
                                memcpy(&tri->svec[0], cur, 4);
                                cur += 4;
                                memcpy(&tri->svec[1], cur, 4);
                                cur += 4;
                                memcpy(&tri->svec[2], cur, 4);
                                cur += 4;
                                memcpy(&tri->svec[3], cur, 4);
                                cur += 4;
                                memcpy(&tri->tvec[0], cur, 4);
                                cur += 4;
                                memcpy(&tri->tvec[1], cur, 4);
                                cur += 4;
                                memcpy(&tri->tvec[2], cur, 4);
                                cur += 4;
                                memcpy(&tri->tvec[3], cur, 4);
                                cur += 4;
                            }
                        }

                        {
                            float tmp;
                            memcpy(&tmp, cur, 4);
                            surf->mins[0] = tmp - epsilon;
                            cur += 4;
                            memcpy(&tmp, cur, 4);
                            surf->mins[1] = tmp - epsilon;
                            cur += 4;
                            memcpy(&tmp, cur, 4);
                            surf->mins[2] = tmp - epsilon;
                            cur += 4;
                            memcpy(&tmp, cur, 4);
                            surf->maxs[0] = tmp + epsilon;
                            cur += 4;
                            memcpy(&tmp, cur, 4);
                            surf->maxs[1] = tmp + epsilon;
                            cur += 4;
                            memcpy(&tmp, cur, 4);
                            surf->maxs[2] = tmp + epsilon;
                            cur += 4;
                        }

                        memcpy(&surf->boneIdx, cur, 4);
                        cur += 4;

                        {
                            int contents;
                            memcpy(&contents, cur, 4);
                            cur += 4;
                            surf->contents = contents & 0xdffffffb;
                        }

                        memcpy(&surf->surfFlags, cur, 4);
                        cur += 4;

                        model->contents |= surf->contents;
                    }
                }
            }
        }

#if defined(COD2_X64)
        if (!XModelFile_LodsFit(&config, cur, bufEnd))
            goto truncated_config;
#endif

        lodFilename = (char *)model + sizeof(XModel);
        model->numLods = 0;

        for (i = 0; i < 4; i++) {
            strcpy(lodFilename, config.entries[i].filename);
            model->lodInfo[i].filename = lodFilename;

            if (*lodFilename == '\0') {
                model->lodInfo[i].surfNames = NULL;
                goto next_lod;
            }

            model->numLods += 1;

            {
                short ns;
                memcpy(&ns, cur, 2);
                cur += 2;

                model->lodInfo[i].numsurfs = ns;

                model->lodInfo[i].surfNames = (short unsigned int *)Alloc(ns * 2);
                model->memUsage += ns * 2;

                if (model->lodInfo[i].numsurfs > 0) {
                    for (j = 0; j < model->lodInfo[i].numsurfs; j++) {
                        int len;
                        const char *str = (const char *)cur;
                        len = strlen(str) + 1;
                        cur += len;
                        model->lodInfo[i].surfNames[j] = (unsigned short)SL_GetString_(str, 0, 8);
                    }
                }
            }

        next_lod:
            model->lodInfo[i].dist = config.entries[i].dist;
            lodFilename += nameLens[i];
        }

        {
            const char *partsName = model->lodInfo[0].filename;

            modelParts = XModelPartsFindData(partsName);
            if (!modelParts) {

                if (Com_sprintf(partsFilename, 64, "xmodelparts/%s", partsName) < 0) {
                    Com_Printf("^1ERROR: filename '%s' too long\n", partsFilename);
                    goto cannot_find_parts;
                }

                i = FS_ReadFile(partsFilename, &partsBuf);
                if (i < 0) {
                    Com_Printf("^1ERROR: xmodelparts '%s' not found\n", partsName);
                    goto cannot_find_parts;
                }

                if (i == 0) {
                    Com_Printf("^1ERROR: xmodelparts '%s' has 0 length\n", partsName);
                    FS_FreeFile(partsBuf);
                cannot_find_parts:
                    Com_Printf("^1ERROR: Cannot find xmodelparts '%s'.\n", partsName);
                    modelParts = NULL;
                    goto have_parts;
                }

#if defined(COD2_X64)
                if (*(const short *)partsBuf == 0x14 &&
                    !XModelFile_PartsFit((const byte *)partsBuf, (const byte *)partsBuf + i)) {
                    Com_Printf("^1ERROR: xmodelparts '%s' is damaged\n", partsName);
                    FS_FreeFile(partsBuf);
                    goto cannot_find_parts;
                }
#endif

                {
                    const byte *partsPos = (const byte *)partsBuf;
                    short ver;
                    memcpy(&ver, partsPos, 2);
                    if (ver != 0x14) {
                        FS_FreeFile(partsBuf);
#if defined(COD2_X64)
                        Com_Printf("^1ERROR: xmodelparts '%s' out of date (version %d, expecting %d).\n", partsName, (int)ver, 0x14);
#else
                        Com_Printf("^1ERROR: xmodelparts '%s' out of date (version %d, expecting %d).", partsName, (int)ver, 0x14);
#endif
                        goto cannot_find_parts;
                    }

                    {
                        short numRootBones;
                        short numNonRootBones;
                        short totalBones;
                        int numNonRoot;
                        short unsigned int *boneNames;
                        XBoneHierarchy *hierarchy;
                        const byte *filePos;

                        memcpy(&numRootBones, partsPos + 2, 2);
                        memcpy(&numNonRootBones, partsPos + 4, 2);
                        numNonRoot = (int)(signed short)numNonRootBones;
                        filePos = partsPos + 6;

                        totalBones = numRootBones + numNonRootBones;

                        if ((int)(signed short)totalBones > 127) {
                            FS_FreeFile(partsBuf);
                            Com_Printf("^1ERROR: xmodel '%s' has more than %d bones\n", partsName, 127);
                            goto cannot_find_parts;
                        }

                        boneNames = (short unsigned int *)Alloc((int)(signed short)totalBones * 2);
                        model->memUsage += (int)(signed short)totalBones * 2;

                        {
                            /* x86: names(4) + parentList[numRootBones+3] = numRootBones+7.
                             * On x64 the names pointer grows 4->8, so add that delta. */
                            int hierSize = (int)(signed short)numRootBones + 7 + ((int)sizeof(void *) - 4);
                            hierarchy = (XBoneHierarchy *)Alloc(hierSize);
                            model->memUsage += hierSize;
                        }

                        hierarchy->names = boneNames;

                        {
                            /* x86 header was 0x44 before the skel.mat[totalBones] array; on
                             * x64 the four pointer fields push it to sizeof(XModelParts)-32.
                             * Self-adjusting form (sizeof includes mat[1]) matches both ABIs.
                             * The old 0x44 under-allocated 0x14 on x64 -> skel matrices
                             * overflowed into adjacent hunk blocks (material data corruption). */
                            int partsSize = (int)sizeof(XModelParts) + ((int)(signed short)totalBones - 1) * (int)sizeof(DObjAnimMat);
                            modelParts = (XModelParts *)Alloc(partsSize);
                            model->memUsage += partsSize;
                        }

                        modelParts->hierarchy = hierarchy;

                        if (numRootBones != 0) {
                            modelParts->quats = (short int *)Alloc((int)(signed short)numRootBones * 8);
                            model->memUsage += (int)(signed short)numRootBones * 8;
                            modelParts->trans = (float *)Alloc((int)(signed short)numRootBones * 16);
                            model->memUsage += (int)(signed short)numRootBones * 16;
                        } else {
                            modelParts->quats = NULL;
                            modelParts->trans = NULL;
                        }

                        modelParts->partClassification = (unsigned char *)Alloc((int)(signed short)totalBones);
                        model->memUsage += (int)(signed short)totalBones;

                        modelParts->numBones = totalBones;
                        modelParts->numRootBones = numNonRootBones;

                        {
                            int numParented = (int)(signed short)totalBones - numNonRoot;
                            short *quats = modelParts->quats;
                            float *transArr = modelParts->trans;
                            unsigned char *parentList = hierarchy->parentList;

                            for (i = 0; i < numParented; i++) {
                                short qx, qy, qz;
                                int rem;

                                parentList[i] = (unsigned char)((i + numNonRoot) - (int)filePos[0]);

                                memcpy(&transArr[i * 3 + 0], filePos + 1, 4);
                                memcpy(&transArr[i * 3 + 1], filePos + 5, 4);
                                memcpy(&transArr[i * 3 + 2], filePos + 9, 4);

                                memcpy(&qx, filePos + 13, 2);
                                memcpy(&qy, filePos + 15, 2);
                                memcpy(&qz, filePos + 17, 2);
                                filePos += 19;

                                quats[i * 4 + 0] = qx;
                                quats[i * 4 + 1] = qy;
                                quats[i * 4 + 2] = qz;

                                rem = 0x3fff0001 - (int)qx * (int)qx - (int)qy * (int)qy - (int)qz * (int)qz;
                                if (rem > 0) {
                                    quats[i * 4 + 3] = (short)(int)floorf(sqrtf((float)rem) + 0.5f);
                                } else {
                                    quats[i * 4 + 3] = 0;
                                }
                            }
                        }

                        {
                            int totalB = (int)(signed short)totalBones;
                            for (i = 0; i < totalB; i++) {
                                int slen = strlen((const char *)filePos) + 1;
                                boneNames[i] = (unsigned short)SL_GetStringOfLen((const char *)filePos, 0, slen, 10);
                                filePos += slen;
                            }
                        }

                        memcpy(modelParts->partClassification, filePos, (int)(signed short)totalBones);
#if defined(COD2_X64)
                        /* The hit tables have HITLOC_NUM entries. */
                        for (i = 0; i < (int)(signed short)totalBones; i++) {
                            if (modelParts->partClassification[i] >= HITLOC_NUM) {
                                Com_Printf("^3WARNING: xmodelparts '%s' has an unknown hit group %i\n", partsName,
                                           modelParts->partClassification[i]);
                                do {
                                    if (modelParts->partClassification[i] >= HITLOC_NUM)
                                        modelParts->partClassification[i] = 0;
                                } while (++i < (int)(signed short)totalBones);
                            }
                        }
                        FS_FreeFile(partsBuf);
#endif

                        {
                            DObjAnimMat *matBase = (DObjAnimMat *)&((XModelParts *)modelParts)->skel.mat[0].quat[0];
                            int numFree = (int)(signed short)numNonRootBones;
                            int numParented = (int)(signed short)totalBones - (int)(signed short)numNonRootBones;
                            short *quatData = modelParts->quats;
                            float *transArr = modelParts->trans;
                            unsigned char *parentList = hierarchy->parentList;
                            float scale = 3.0518509447574615e-05f;
                            float fone = 1.0f;
                            float two = 2.0f;
                            int bi;

                            for (bi = 0; bi < numFree; bi++) {
                                matBase[bi].quat[0] = 0.0f;
                                matBase[bi].quat[1] = 0.0f;
                                matBase[bi].quat[2] = 0.0f;
                                matBase[bi].quat[3] = 1.0f;
                                matBase[bi].trans[0] = 0.0f;
                                matBase[bi].trans[1] = 0.0f;
                                matBase[bi].trans[2] = 0.0f;
                                matBase[bi].transWeight = 2.0f;
                            }

                            for (bi = 0; bi < numParented; bi++) {
                                DObjAnimMat *mat = &matBase[numFree + bi];
                                DObjAnimMat *parentMat = (DObjAnimMat *)((byte *)mat - ((int)parentList[bi] << 5));
                                float q[4];

                                q[0] = (float)(short)quatData[bi * 4 + 0] * scale;
                                q[1] = (float)(short)quatData[bi * 4 + 1] * scale;
                                q[2] = (float)(short)quatData[bi * 4 + 2] * scale;
                                q[3] = (float)(short)quatData[bi * 4 + 3] * scale;

                                QuatMultiply(q, (float *)parentMat, (float *)mat);

                                {
                                    float len2 = mat->quat[0] * mat->quat[0] + mat->quat[1] * mat->quat[1] + mat->quat[2] * mat->quat[2] + mat->quat[3] * mat->quat[3];
                                    if (len2 == 0.0f) {
                                        mat->quat[3] = fone;
                                        mat->transWeight = two;
                                    } else {
                                        mat->transWeight = two / len2;
                                    }
                                }

                                {
                                    float scale2 = parentMat->transWeight;
                                    float sx = scale2 * parentMat->quat[0];
                                    float sy = scale2 * parentMat->quat[1];
                                    float sz = scale2 * parentMat->quat[2];

                                    float xx = sx * parentMat->quat[0];
                                    float xy = sx * parentMat->quat[1];
                                    float xz = sx * parentMat->quat[2];
                                    float xw = sx * parentMat->quat[3];

                                    float yy = sy * parentMat->quat[1];
                                    float yz = sy * parentMat->quat[2];
                                    float yw = sy * parentMat->quat[3];

                                    float zz = sz * parentMat->quat[2];
                                    float zw = sz * parentMat->quat[3];

                                    float lt0 = transArr[bi * 3 + 0];
                                    float lt1 = transArr[bi * 3 + 1];
                                    float lt2 = transArr[bi * 3 + 2];

                                    mat->trans[0] = (fone - (yy + zz)) * lt0 + (xy - zw) * lt1 + (xz + yw) * lt2 + parentMat->trans[0];
                                    mat->trans[1] = (xy + zw) * lt0 + (fone - (xx + zz)) * lt1 + (yz - xw) * lt2 + parentMat->trans[1];
                                    mat->trans[2] = (xz - yw) * lt0 + (yz + xw) * lt1 + (fone - (xx + yy)) * lt2 + parentMat->trans[2];
                                }
                            }
                        }

                        {
                            int *bits1 = (int *)&((XModelParts *)modelParts)->skel.animPartBits[0];
                            int *bits2 = (int *)&((XModelParts *)modelParts)->skel.skelPartBits[0];
                            bits1[0] = -1;
                            bits1[1] = -1;
                            bits1[2] = -1;
                            bits1[3] = -1;
                            bits2[0] = -1;
                            bits2[1] = -1;
                            bits2[2] = -1;
                            bits2[3] = -1;
                        }

                        XModelPartsSetData(partsName, modelParts, Alloc);
                    }
                }
            }
        }

    have_parts:
        model->parts = (void (*)())modelParts;

        if (!modelParts) {

            FS_FreeFile(buf);
            XModelFree(model);
            model = NULL;
            goto done;
        }

#if defined(COD2_X64)
        {
            int bones = modelParts->numBones;
            qboolean fits = bufEnd - cur >= bones * 24;

            for (i = 0; i < model->numCollSurfs; i++) {
                if (model->collSurfs[i].boneIdx < 0 || model->collSurfs[i].boneIdx >= bones)
                    fits = 0;
            }
            if (!fits) {
                Com_Printf("^1ERROR: xmodel '%s' does not fit the %i bones of '%s'\n", name, bones,
                           model->lodInfo[0].filename);
                FS_FreeFile(buf);
                XModelFree(model);
                model = NULL;
                goto done;
            }
        }
#endif

        {
            int numBones = (int)(signed short)modelParts->numBones;
            int boneInfoSize = numBones * 40;
            XBoneInfo *boneInfo;

            boneInfo = (XBoneInfo *)Alloc(boneInfoSize);
            model->memUsage += boneInfoSize;

            if (numBones > 0) {
                float half = 0.5f;
                for (i = 0; i < numBones; i++) {

                    memcpy(&boneInfo[i].bounds[0][0], cur, 4);
                    cur += 4;
                    memcpy(&boneInfo[i].bounds[0][1], cur, 4);
                    cur += 4;
                    memcpy(&boneInfo[i].bounds[0][2], cur, 4);
                    cur += 4;
                    memcpy(&boneInfo[i].bounds[1][0], cur, 4);
                    cur += 4;
                    memcpy(&boneInfo[i].bounds[1][1], cur, 4);
                    cur += 4;
                    memcpy(&boneInfo[i].bounds[1][2], cur, 4);
                    cur += 4;

                    boneInfo[i].offset[0] = (boneInfo[i].bounds[0][0] + boneInfo[i].bounds[1][0]) * half;
                    boneInfo[i].offset[1] = (boneInfo[i].bounds[0][1] + boneInfo[i].bounds[1][1]) * half;
                    boneInfo[i].offset[2] = (boneInfo[i].bounds[0][2] + boneInfo[i].bounds[1][2]) * half;

                    {
                        float dx = boneInfo[i].bounds[1][0] - boneInfo[i].offset[0];
                        float dy = boneInfo[i].bounds[1][1] - boneInfo[i].offset[1];
                        float dz = boneInfo[i].bounds[1][2] - boneInfo[i].offset[2];
                        boneInfo[i].radiusSquared = dx * dx + dy * dy + dz * dz;
                    }
                }
            }

            model->boneInfo = boneInfo;
        }

        FS_FreeFile(buf);

        model->mins[0] = config.mins[0];
        model->mins[1] = config.mins[1];
        model->mins[2] = config.mins[2];
        model->maxs[0] = config.maxs[0];
        model->maxs[1] = config.maxs[1];
        model->maxs[2] = config.maxs[2];

        model->collLod = (short)config.collLod;
        model->flags = config.flags;

#if COD2_APPLE_SDK && defined(DEDICATED)
        /* Dedicated models keep CPU bones and collision, but never render surfaces. */
        goto done;
#else
        if (!re.XModelAllowReadSurface) {
            goto done;
        }

        for (lodIndex = 0; lodIndex < 4; lodIndex++) {
            const char *lodName = model->lodInfo[lodIndex].filename;
            if (*lodName == '\0') {
                break;
            }

            modelName = model->name;
            modelNumSurfs = model->lodInfo[lodIndex].numsurfs;

            {
                XModelSurfs *modelSurfs = XModelSurfsFindData(lodName);

                if (!modelSurfs) {

                    if (Com_sprintf(filename, 64, "xmodelsurfs/%s", lodName) < 0) {
                        Com_Printf("^1ERROR: filename '%s' too long\n", filename);
                        goto cannot_find_surfs;
                    }

                    i = FS_ReadFile(filename, &buf);
                    if (i < 0) {
                        Com_Printf("^1ERROR: xmodelsurf '%s' not found\n", lodName);
                        goto cannot_find_surfs;
                    }

                    if (i == 0) {
                        Com_Printf("^1ERROR: xmodelsurf '%s' has 0 length\n", lodName);
                        FS_FreeFile(buf);
                    cannot_find_surfs:
                        Com_Printf("^1ERROR: Cannot find 'xmodelsurfs '%s'.\n", lodName);
                        modelSurfs = NULL;
                        goto have_surfs;
                    }

#if defined(COD2_X64)
                    if (i < 4) {
                        Com_Printf("^1ERROR: xmodelsurfs '%s' is damaged\n", lodName);
                        FS_FreeFile(buf);
                        goto cannot_find_surfs;
                    }
#endif

                    {
                        const byte *surfsPos = (const byte *)buf;
                        short surfsVer;
                        memcpy(&surfsVer, surfsPos, 2);
                        surfsPos += 2;

                        if (surfsVer != 0x14) {
                            FS_FreeFile(buf);
#if defined(COD2_X64)
                            Com_Printf("^1ERROR: xmodelsurfs '%s' out of date (version %d, expecting %d).\n", lodName, (int)(signed short)surfsVer, 0x14);
#else
                            Com_Printf("^1ERROR: xmodelsurfs '%s' out of date (version %d, expecting %d).", lodName, (int)(signed short)surfsVer, 0x14);
#endif
                            goto cannot_find_surfs;
                        }

                        {
                            short fileNumSurfs;
                            memcpy(&fileNumSurfs, surfsPos, 2);
                            surfsPos += 2;

                            if (modelNumSurfs != fileNumSurfs) {
                                FS_FreeFile(buf);
#if defined(COD2_X64)
                                Com_Printf("^1ERROR: File conflict (between non-iwd and iwd file) on xmodelsurfs '%s' for xmodel '%s'.\nRename the export file to fix.\n", lodName, modelName);
#else
                                Com_Printf("^1ERROR: File conflict (between non-iwd and iwd file) on xmo", lodName, modelName);
#endif
                                goto cannot_find_surfs;
                            }

#if defined(COD2_X64)
                            if (!XModelFile_SurfsFit(surfsPos, (const byte *)buf + i, modelNumSurfs)) {
                                Com_Printf("^1ERROR: xmodelsurfs '%s' is damaged\n", lodName);
                                FS_FreeFile(buf);
                                goto cannot_find_surfs;
                            }
#endif

                            {
                                /* x86 header was 0x14 (surfs ptr + int[4] partBits) and the
                                 * surf-pointer array used 4-byte slots. On x64 the header is
                                 * sizeof(XModelSurfs) (0x18) and each XSurface* is 8 bytes. */
                                int surfsAllocSize = (int)sizeof(XModelSurfs) + (int)(signed short)modelNumSurfs * (int)sizeof(XSurface *);
                                XSurface **surfPtrs;

#if defined(COD2_X64)
                                /* One null entry more, for XModelSurfs_Has. */
                                modelSurfs = (XModelSurfs *)Alloc(surfsAllocSize + (int)sizeof(XSurface *));
#else
                                modelSurfs = (XModelSurfs *)Alloc(surfsAllocSize);
#endif
                                model->memUsage += surfsAllocSize;

                                surfPtrs = (XSurface **)((byte *)modelSurfs + sizeof(XModelSurfs));
                                modelSurfs->surfs = surfPtrs;

                                if ((int)(signed short)modelNumSurfs > 0) {
                                    int *partBits = (int *)((byte *)&modelSurfs->partBits);
                                    for (j = 0; j < (int)(signed short)modelNumSurfs; j++) {
                                        surfPtrs[j] = XModelReadSurface(model, partBits, &surfsPos, Alloc);
                                    }
                                }

                                FS_FreeFile(buf);
                                XModelSurfsSetData(lodName, modelSurfs, Alloc);
                            }
                        }
                    }
                }

            have_surfs:
#if defined(COD2_X64)
                if (modelSurfs && (!XModelSurfs_Has(modelSurfs, modelNumSurfs) ||
                                   XModelSurfs_HighestBone(modelSurfs) >= modelParts->numBones)) {
                    Com_Printf("^1ERROR: xmodelsurfs '%s' does not fit xmodel '%s'\n", lodName, name);
                    modelSurfs = NULL;
                }
#endif
                model->lodInfo[lodIndex].surfs = modelSurfs;
                if (!modelSurfs) {

                    XModelFree(model);
                    model = NULL;
                    goto done;
                }
            }
        }

        model->xskins = R_LoadXSkins(model);
#endif
    }

done:
    return model;

truncated_config:
    Com_Printf("^1ERROR: xmodel '%s' has a truncated configuration\n", name);
    FS_FreeFile(buf);
    return NULL;
}
