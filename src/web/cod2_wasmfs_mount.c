#if defined(WEB_WASMFS)
#include <emscripten/emscripten.h>
#include <emscripten/wasmfs.h>
#include <errno.h>
#include <pthread.h>

static void *mount_opfs(void *unused)
{
    (void)unused;
    backend_t backend = wasmfs_create_opfs_backend();
    int status = backend ? wasmfs_create_directory("/opfs", 0777, backend) : -EIO;
    MAIN_THREAD_EM_ASM({ Module['opfsMounted']($0); }, status);
    return NULL;
}

/* The OPFS backend starts its own I/O worker. Its caller must let the browser
 * event loop service worker startup, including on the very first launch. */
EMSCRIPTEN_KEEPALIVE int cod2_mount_opfs(void)
{
    pthread_t thread;
    pthread_attr_t attributes;
    int status = pthread_attr_init(&attributes);
    if (status != 0)
        return status;
    status = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    if (status == 0)
        status = pthread_create(&thread, &attributes, mount_opfs, NULL);
    pthread_attr_destroy(&attributes);
    return status;
}
#endif
