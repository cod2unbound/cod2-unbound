/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
/* The question how much of something is visible. WebGL 2 does not count: it
 * says whether any of what was drawn could be seen. So one query here is a row
 * of questions. Each pair of Issue calls asks the next one, and GetData gives
 * the number that said yes. The answers come at the earliest when the game has
 * returned to the browser: whoever asks must not wait for them. */
enum { WEB_QUERY_PARTS = 16 };

#define WEB_GL_ANY_SAMPLES_PASSED 0x8C2F
#define WEB_GL_QUERY_RESULT 0x8866
#define WEB_GL_QUERY_RESULT_AVAILABLE 0x8867

extern void glGenQueries(int count, GLuint *names);
extern void glDeleteQueries(int count, const GLuint *names);
extern void glBeginQuery(GLenum target, GLuint name);
extern void glEndQuery(GLenum target);
extern void glGetQueryObjectuiv(GLuint name, GLenum what, GLuint *value);

typedef struct {
    void **vtable;
    ULONG refCount;
    GLuint names[WEB_QUERY_PARTS];
    int asked; /* questions of this round that were asked */
    Bool active;
} QueryStub;

static HRESULT Q_QueryInterface(const void *t, const IID *i, void **p)
{
    (void)i;
    *p = (void *)t;
    return 0;
}

static ULONG Q_AddRef(const void *t)
{
    return ++((QueryStub *)t)->refCount;
}

static ULONG Q_Release(const void *t)
{
    QueryStub *q = (QueryStub *)t;
    ULONG count = --q->refCount;
    if (!count) {
        glDeleteQueries(WEB_QUERY_PARTS, q->names);
        free(q);
    }
    return count;
}

static HRESULT Q_GetDevice(const void *t, void **d)
{
    (void)t;
    (void)d;
    return 0;
}

static int Q_GetType(const void *t)
{
    (void)t;
    return 9; /* D3DQUERYTYPE_OCCLUSION */
}

static UINT Q_GetDataSize(const void *t)
{
    (void)t;
    return sizeof(DWORD);
}

static HRESULT Q_Issue(const void *t, DWORD flags)
{
    QueryStub *q = (QueryStub *)t;
    if (flags == 2 && !q->active) {
        if (q->asked == WEB_QUERY_PARTS)
            q->asked = 0;
        glBeginQuery(WEB_GL_ANY_SAMPLES_PASSED, q->names[q->asked]);
        q->active = 1;
    } else if (flags == 1 && q->active) {
        glEndQuery(WEB_GL_ANY_SAMPLES_PASSED);
        q->active = 0;
        q->asked++;
    } else {
        return (HRESULT)0x8876086c;
    }
    return 0;
}

static HRESULT Q_GetData(const void *t, void *data, DWORD size, DWORD flags)
{
    const QueryStub *q = (const QueryStub *)t;
    DWORD seen = 0;
    (void)flags;
    if (!data || size != sizeof(DWORD))
        return (HRESULT)0x8876086c;
    if (q->active || q->asked != WEB_QUERY_PARTS)
        return 1;
    for (int part = WEB_QUERY_PARTS - 1; part >= 0; --part) {
        GLuint value = 0;
        glGetQueryObjectuiv(q->names[part], WEB_GL_QUERY_RESULT_AVAILABLE, &value);
        if (!value)
            return 1;
        glGetQueryObjectuiv(q->names[part], WEB_GL_QUERY_RESULT, &value);
        seen += value != 0;
    }
    memcpy(data, &seen, sizeof(seen));
    return 0;
}

static void Q_D1(void *t)
{
    (void)t;
}

static void Q_D0(void *t)
{
    free(t);
}

static void *query_stub_vtbl[] = {
    (void *)Q_QueryInterface, (void *)Q_AddRef, (void *)Q_Release,
    (void *)Q_GetDevice, (void *)Q_GetType, (void *)Q_GetDataSize,
    (void *)Q_Issue, (void *)Q_GetData,
    (void *)Q_D1, (void *)Q_D0
};

static HRESULT Q_Create(D3DQUERYTYPE type, void **out)
{
    if (out)
        *out = NULL;
    if (type != 9)
        return (HRESULT)0x8876086a;
    if (!out)
        return 0;
    QueryStub *q = (QueryStub *)calloc(1, sizeof(QueryStub));
    if (!q)
        return (HRESULT)0x8007000e;
    q->vtable = query_stub_vtbl;
    q->refCount = 1;
    glGenQueries(WEB_QUERY_PARTS, q->names);
    *out = q;
    return 0;
}
