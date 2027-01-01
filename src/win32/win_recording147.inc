/* One local file per operation. Veto a permanent delete before the shell
   can start it, even on a drive where the player disabled the bin. */
#include <shobjidl.h>

typedef struct {
    IFileOperationProgressSink iface;
    LONG refs;
    int recycled;
} RecordingProgress;

static ULONG STDMETHODCALLTYPE BinAdd(IFileOperationProgressSink *self)
{
    return InterlockedIncrement(&((RecordingProgress *)self)->refs);
}

static ULONG STDMETHODCALLTYPE BinRelease(IFileOperationProgressSink *self)
{
    LONG left = InterlockedDecrement(&((RecordingProgress *)self)->refs);
    if (!left)
        free(self);
    return left;
}

static HRESULT STDMETHODCALLTYPE BinQuery(IFileOperationProgressSink *self, REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &IID_IFileOperationProgressSink))
        return E_NOINTERFACE;
    BinAdd(self);
    *out = self;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE BinBefore(IFileOperationProgressSink *self, DWORD flags, IShellItem *item)
{
    (void)self;
    (void)item;
    return (flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) ? S_OK : E_ABORT;
}

static HRESULT STDMETHODCALLTYPE BinAfter(IFileOperationProgressSink *self, DWORD flags, IShellItem *item,
                                          HRESULT result, IShellItem *recycled)
{
    (void)flags;
    (void)item;
    ((RecordingProgress *)self)->recycled = SUCCEEDED(result) && recycled;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE BinOK(IFileOperationProgressSink *self)
{
    (void)self;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE BinDone(IFileOperationProgressSink *self, HRESULT result)
{
    (void)result;
    return BinOK(self);
}

static HRESULT STDMETHODCALLTYPE BinUpdate(IFileOperationProgressSink *self, UINT total, UINT done)
{
    (void)total;
    (void)done;
    return BinOK(self);
}

/* This sink belongs only to DeleteItem. No other operations are queued. */
static IFileOperationProgressSinkVtbl recordingBin = {
    .QueryInterface = BinQuery, .AddRef = BinAdd, .Release = BinRelease,
    .StartOperations = BinOK, .FinishOperations = BinDone, .UpdateProgress = BinUpdate,
    .ResetTimer = BinOK, .PauseTimer = BinOK, .ResumeTimer = BinOK,
    .PreDeleteItem = BinBefore, .PostDeleteItem = BinAfter
};

int Sys_TrashRecording(const char *path)
{
    wchar_t *file = Win_OSPath(path, 1);
    if (!file)
        return 0;
    int ok = 0;
    if (SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) {
        IShellItem *item = NULL;
        IFileOperation *operation = NULL;
        RecordingProgress *progress = calloc(1, sizeof(*progress));
        if (progress) {
            progress->iface.lpVtbl = &recordingBin;
            progress->refs = 1;
            DWORD flags = FOF_ALLOWUNDO | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING |
                FOF_NOCONFIRMATION | FOF_NO_CONNECTED_ELEMENTS | FOFX_EARLYFAILURE | FOFX_RECYCLEONDELETE;
            if (SUCCEEDED(SHCreateItemFromParsingName(file, NULL, &IID_IShellItem, (void **)&item)) &&
                SUCCEEDED(CoCreateInstance(&CLSID_FileOperation, NULL, CLSCTX_INPROC_SERVER,
                                           &IID_IFileOperation, (void **)&operation)) &&
                SUCCEEDED(operation->lpVtbl->SetOperationFlags(operation, flags)) &&
                SUCCEEDED(operation->lpVtbl->DeleteItem(operation, item, &progress->iface))) {
                operation->lpVtbl->PerformOperations(operation);
                ok = progress->recycled;
            }
            if (operation)
                operation->lpVtbl->Release(operation);
            if (item)
                item->lpVtbl->Release(item);
            BinRelease(&progress->iface);
        }
        CoUninitialize();
    }
    free(file);
    return ok;
}
