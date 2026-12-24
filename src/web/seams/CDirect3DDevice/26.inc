/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
/* WebGL 2 has the queries of the Mac's OpenGL under other names. It does not
 * count: the answer is 1 when any sample was visible, and 0 when none was. It
 * comes at the earliest when the game has returned to the browser. */
#define GL_SAMPLES_PASSED_ARB 0x8C2F /* GL_ANY_SAMPLES_PASSED */
#define GL_QUERY_RESULT_ARB 0x8866
#define GL_QUERY_RESULT_AVAILABLE_ARB 0x8867
#define glGenQueriesARB glGenQueries
#define glDeleteQueriesARB glDeleteQueries
#define glBeginQueryARB glBeginQuery
#define glEndQueryARB glEndQuery
#define glGetQueryObjectuivARB glGetQueryObjectuiv

extern void glGenQueries(int count, GLuint *names);
extern void glDeleteQueries(int count, const GLuint *names);
extern void glBeginQuery(GLenum target, GLuint name);
extern void glEndQuery(GLenum target);
extern void glGetQueryObjectuiv(GLuint name, GLenum what, GLuint *value);
extern void glFlush(void);
