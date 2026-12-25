/* Compile with cc -std=c99 tests/browser/s3tc_decode.c and run the executable. */
#include "../../src/web/s3tc_decode.h"
#include <assert.h>

int main(void)
{
    /* Black/white endpoints in three-colour mode; select index 3 then 2. */
    uint8_t bc1[] = {0, 0, 255, 255, 11, 0, 0, 0};
    uint8_t *rgba = Web_DecodeS3TC(WEB_BC1_RGBA, 2, 1, 1, sizeof bc1, bc1);
    assert(rgba && rgba[3] == 0 && rgba[4] == 128 && rgba[7] == 255);
    free(rgba);
    rgba = Web_DecodeS3TC(WEB_BC1_RGB, 2, 1, 1, sizeof bc1, bc1);
    assert(rgba && rgba[0] == 0 && rgba[3] == 255);
    free(rgba);

    /* Red to black in four-colour mode, selecting both interpolants. */
    uint8_t red[] = {0, 248, 0, 0, 14, 0, 0, 0};
    rgba = Web_DecodeS3TC(WEB_BC1_RGBA, 2, 1, 1, sizeof red, red);
    assert(rgba && rgba[0] == 171 && rgba[4] == 84);
    free(rgba);

    /* Each block has a different alpha. Width 5 crosses into a partial block. */
    uint8_t bc2[64] = {0};
    for (int i = 0; i < 4; ++i) {
        memset(bc2 + 16*i, 0x11*i, 8);
        bc2[16*i+9] = 0xf8;
    }
    rgba = Web_DecodeS3TC(WEB_BC2, 5, 3, 2, sizeof bc2, bc2);
    assert(rgba);
    for (int z = 0; z < 2; ++z)
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 5; ++x) {
                unsigned char *p = rgba + 4*((z*3+y)*5+x);
                assert(p[0] == 255 && p[1] == 0 && p[2] == 0);
                assert(p[3] == 17*(2*z + (x==4)));
            }
    free(rgba);
    assert(!Web_DecodeS3TC(WEB_BC2, 5, 3, 2, sizeof bc2-1, bc2));

    /* Indices 6, 7, 2, 1 exercise both alpha palette modes. */
    uint8_t bc3[16] = {20, 120, 0xbe, 2};
    for (int pass = 0; pass < 2; ++pass) {
        rgba = Web_DecodeS3TC(WEB_BC3, 4, 1, 1, sizeof bc3, bc3);
        assert(rgba);
        if (!pass) {
            assert(rgba[3] == 0 && rgba[7] == 255 && rgba[11] == 40 && rgba[15] == 120);
        } else {
            assert(rgba[3] == 48 && rgba[7] == 34 && rgba[11] == 106 && rgba[15] == 20);
        }
        free(rgba);
        bc3[0] = 120;
        bc3[1] = 20;
    }
    return 0;
}
