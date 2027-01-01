/* Menu pictures are remote input. Check the actual socket destination,
   including each new connection made after a redirect. */
#ifndef COD2X_IMAGE_ADDRESS147_H
#define COD2X_IMAGE_ADDRESS147_H
static inline int Cod2x_PublicPictureAddress(const unsigned char *a, int size, int port)
{
    if (port != 80 && port != 443)
        return 0;
    if (size == 16) {
        /* Global unicast only. Exclude transition and documentation ranges. */
        return (a[0] & 0xe0) == 0x20 &&
            !(a[0] == 0x20 && (a[1] == 2 || (a[1] == 1 &&
              (a[2] <= 1 || (a[2] == 0x0d && a[3] == 0xb8))))) &&
            !(a[0] == 0x3f && a[1] == 0xff && (a[2] & 0xf0) == 0);
    }
    if (size != 4 || !a[0] || a[0] >= 224 || a[0] == 10 || a[0] == 127)
        return 0;
    if (a[0] == 100 && (a[1] & 192) == 64)
        return 0;
    if (a[0] == 169 && a[1] == 254)
        return 0;
    if (a[0] == 172 && (a[1] & 240) == 16)
        return 0;
    if (a[0] == 192 && (!a[1] || a[1] == 168 || (a[1] == 88 && a[2] == 99)))
        return 0;
    if (a[0] == 198 && ((a[1] & 254) == 18 || (a[1] == 51 && a[2] == 100)))
        return 0;
    return !(a[0] == 203 && !a[1] && a[2] == 113);
}
#endif
