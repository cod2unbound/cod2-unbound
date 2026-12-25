/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
static D3DLIGHT9 webLights[8];
static int webLightEnabled[8];
static const byte *webLitNormals;
static int webBluesFirst;
static const float *webWorldMatrix;
static float webNormalMatrix[3][3];
static DWORD webNormalizeNormals;
static DWORD webAlphaAA; /* D3DRS_ADAPTIVETESS_Y, as r_aaAlpha sets it */

extern void Vec3Cross(const float *, const float *, float *);

/* Row-vector normals use the inverse transpose of the world's linear part. */
static void Web_SetDx7NormalMatrix(const float *world)
{
    Vec3Cross(world + 4, world + 8, webNormalMatrix[0]);
    Vec3Cross(world + 8, world, webNormalMatrix[1]);
    Vec3Cross(world, world + 4, webNormalMatrix[2]);
    float det = world[0] * webNormalMatrix[0][0] + world[1] * webNormalMatrix[0][1] +
                world[2] * webNormalMatrix[0][2];
    float scale = det ? 1.0f / det : 0.0f;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            webNormalMatrix[row][col] *= scale;
}

/* DX7 gridLighting supplies half-intensity ambient and directional lights.
 * The authored texture stage restores their brightness with MODULATE2X. */
static void Web_LightDx7Color(byte color[4], const float normal[3])
{
    float n[3], rgb[3] = {0};
    for (int c = 0; c < 3; ++c)
        n[c] = normal[0] * webNormalMatrix[0][c] + normal[1] * webNormalMatrix[1][c] +
               normal[2] * webNormalMatrix[2][c];
    if (webNormalizeNormals) {
        float length = sqrtf(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
        if (length > 0.0f)
            for (int c = 0; c < 3; ++c)
                n[c] /= length;
    }
    for (int i = 0; i < 8; ++i) {
        if (!webLightEnabled[i]) continue;
        const D3DLIGHT9 *light = &webLights[i];
        float dot = -(n[0]*light->Direction.x + n[1]*light->Direction.y + n[2]*light->Direction.z);
        float diffuse = fmaxf(0, dot);
        rgb[0] += light->Ambient.r + diffuse * light->Diffuse.r;
        rgb[1] += light->Ambient.g + diffuse * light->Diffuse.g;
        rgb[2] += light->Ambient.b + diffuse * light->Diffuse.b;
    }
    for (int c = 0; c < 3; ++c)
        color[c] = (byte)fminf(255, fmaxf(0, color[c] * rgb[c] + 0.5f));
}
