#ifndef COD2_R_MATERIAL_ORDER_H
#define COD2_R_MATERIAL_ORDER_H

/* The order in which surfaces that lie on each other are drawn. Included by r_material.c only.
 *
 * The original compares two materials by sort key and technique set and sorts them again after every frame that
 * loaded something. Its sort is not stable, so where two are equal the order comes from the sort itself: from the
 * program it was built into, from what was loaded between two sorts, and from the number of sorts. The Mac game was
 * built with another sort than the Windows game and shows other surfaces on top.
 *
 * Here the order is the one of the Windows game, for a player who joins a server: the same sort, over the same steps
 * of loading. It is settled with the first picture of the map. What a server loads on this computer before its own
 * player comes in, and what the game loads later, takes a place without moving the others. */

typedef struct {
    Material *material;
    int sortKey;
    int set;
} materialDraw_t;

/* Windows 1.3, gfx_d3d_mp_x86_s.dll: the sort 0x10017bb0 with its partition 0x10017060, called by 0x10016a80. */
static Bool MaterialDraw_Less(const materialDraw_t *a, const materialDraw_t *b)
{
    return a->sortKey != b->sortKey ? a->sortKey < b->sortKey : a->set < b->set;
}

static void MaterialDraw_Swap(materialDraw_t *a, materialDraw_t *b)
{
    materialDraw_t t = *a;
    *a = *b;
    *b = t;
}

static void MaterialDraw_Median(materialDraw_t *first, materialDraw_t *mid, materialDraw_t *last)
{
    if (MaterialDraw_Less(mid, first))
        MaterialDraw_Swap(mid, first);
    if (MaterialDraw_Less(last, mid))
        MaterialDraw_Swap(last, mid);
    if (MaterialDraw_Less(mid, first))
        MaterialDraw_Swap(mid, first);
}

/* Leaves the materials that are equal to the pivot between *equalFirst and *equalEnd. */
static void MaterialDraw_Partition(materialDraw_t *first, materialDraw_t *end, materialDraw_t **equalFirst,
                                   materialDraw_t **equalEnd)
{
    materialDraw_t *mid = first + (end - first) / 2;
    materialDraw_t *last = end - 1;
    materialDraw_t *low, *high, *right, *left;

    if (last - first > 40) {
        ptrdiff_t step = (last - first + 1) / 8;
        MaterialDraw_Median(first, first + step, first + 2 * step);
        MaterialDraw_Median(mid - step, mid, mid + step);
        MaterialDraw_Median(last - 2 * step, last - step, last);
        MaterialDraw_Median(first + step, mid, last - step);
    } else {
        MaterialDraw_Median(first, mid, last);
    }

    low = mid;
    high = mid + 1;
    while (first < low && !MaterialDraw_Less(low - 1, low) && !MaterialDraw_Less(low, low - 1))
        --low;
    while (high < end && !MaterialDraw_Less(high, low) && !MaterialDraw_Less(low, high))
        ++high;

    right = high;
    left = low;
    for (;;) {
        for (; right < end; ++right) {
            if (MaterialDraw_Less(low, right))
                continue;
            if (MaterialDraw_Less(right, low))
                break;
            MaterialDraw_Swap(high++, right);
        }
        for (; first < left; --left) {
            if (MaterialDraw_Less(left - 1, low))
                continue;
            if (MaterialDraw_Less(low, left - 1))
                break;
            MaterialDraw_Swap(--low, left - 1);
        }
        if (left == first && right == end) {
            *equalFirst = low;
            *equalEnd = high;
            return;
        }
        if (left == first) {
            if (high != right)
                MaterialDraw_Swap(low, high);
            ++high;
            MaterialDraw_Swap(low++, right++);
        } else if (right == end) {
            if (--left != --low)
                MaterialDraw_Swap(left, low);
            MaterialDraw_Swap(low, --high);
        } else {
            MaterialDraw_Swap(right++, --left);
        }
    }
}

static void MaterialDraw_Sort(materialDraw_t *first, materialDraw_t *end, ptrdiff_t ideal)
{
    materialDraw_t *next;

    while (end - first > 32 && ideal > 0) {
        materialDraw_t *equalFirst, *equalEnd;
        MaterialDraw_Partition(first, end, &equalFirst, &equalEnd);
        ideal /= 2;
        ideal += ideal / 2;
        if (equalFirst - first < end - equalEnd) {
            MaterialDraw_Sort(first, equalFirst, ideal);
            first = equalEnd;
        } else {
            MaterialDraw_Sort(equalEnd, end, ideal);
            end = equalFirst;
        }
    }

    /* The original turns to a heap sort when a longer range is left here. No stock map comes to that. */
    for (next = first + 1; next < end; ++next) {
        materialDraw_t value = *next;
        materialDraw_t *hole = next;
        for (; hole > first && MaterialDraw_Less(&value, hole - 1); --hole)
            *hole = hole[-1];
        *hole = value;
    }
}

static struct {
    materialDraw_t asked[1024]; /* what the game asked for, in drawing order; the new ones at the end */
    int askedCount;
    int sortedCount;
    Bool isAsked[1024]; /* by hashIndex */
    const MaterialTechniqueSet *sets[1024];
    int setCount;
    Bool forServer;
    Bool loaded;
    Bool settled;
} drawOrder;

static void Material_Asked(const Material *material)
{
    if (drawOrder.settled || drawOrder.forServer || drawOrder.isAsked[material->info.hashIndex])
        return;
    drawOrder.isAsked[material->info.hashIndex] = 1;
    drawOrder.asked[drawOrder.askedCount++].material = (Material *)material;
    rgp.materialLoaded = 1;
}

/* A material the renderer had not loaded yet. The first one of all starts a new order. */
static void Material_New(const Material *material)
{
    if (rgp.materialCount == 0)
        memset(&drawOrder, 0, sizeof(drawOrder));
    Material_Asked(material);
}

/* The original compares the addresses of the technique sets. One that was loaded later lies lower. */
static int MaterialDraw_Set(const MaterialTechniqueSet *set, Bool add)
{
    int i;

    for (i = 0; i < drawOrder.setCount; ++i) {
        if (drawOrder.sets[i] == set)
            return -i;
    }
    if (!add)
        return -(int)ARRAY_COUNT(drawOrder.sets);
    drawOrder.sets[drawOrder.setCount] = set;
    return -drawOrder.setCount++;
}

static int MaterialDraw_CompareNames(const Material *a, const Material *b)
{
    int diff = a->techniqueSet == b->techniqueSet ? 0 : strcmp(a->techniqueSet->name, b->techniqueSet->name);
    return diff ? diff : strcmp(a->info.name, b->info.name);
}

/* What the game did not ask for while the map loaded: behind those with the same key, by name. */
static int MaterialDraw_InsertOthers(materialDraw_t *order, int count)
{
    int i;

    for (i = 0; i < rgp.materialCount; ++i) {
        materialDraw_t value = {rgp.sortedMaterials[i], 0, 0};
        materialDraw_t *hole = order + count;
        if (drawOrder.isAsked[value.material->info.hashIndex])
            continue;
        value.sortKey = value.material->info.sortKey;
        value.set = MaterialDraw_Set(value.material->techniqueSet, 0);
        for (; hole > order; --hole) {
            const Material *before = hole[-1].material;
            if (!MaterialDraw_Less(&value, hole - 1) &&
                (MaterialDraw_Less(hole - 1, &value) || drawOrder.isAsked[before->info.hashIndex] ||
                 MaterialDraw_CompareNames(value.material, before) >= 0))
                break;
            *hole = hole[-1];
        }
        *hole = value;
        ++count;
    }
    return count;
}

static void MaterialDraw_Update(void)
{
    static materialDraw_t order[1024];
    int i, count;

    for (i = 0; i < drawOrder.askedCount; ++i) {
        materialDraw_t *draw = &drawOrder.asked[i];
        draw->sortKey = draw->material->info.sortKey;
        draw->set = MaterialDraw_Set(draw->material->techniqueSet, 1);
    }
    if (drawOrder.sortedCount != drawOrder.askedCount) {
        MaterialDraw_Sort(drawOrder.asked, drawOrder.asked + drawOrder.askedCount, drawOrder.askedCount);
        drawOrder.sortedCount = drawOrder.askedCount;
    }
    drawOrder.settled = drawOrder.loaded;

    memcpy(order, drawOrder.asked, drawOrder.askedCount * sizeof(*order));
    count = MaterialDraw_InsertOthers(order, drawOrder.askedCount);
    for (i = 0; i < count; ++i) {
        rgp.sortedMaterials[i] = order[i].material;
        order[i].material->info.sortedIndex = (unsigned short)i;
    }
}

#endif
