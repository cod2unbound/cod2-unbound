#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <setupapi.h>
#include <initguid.h>
#include <devpkey.h>
#include <devguid.h>
#include <fcntl.h>
#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "win_graphics_probe.h"
#include "win_paths.h"

#if COD2_CODX
#define GRAPHICS_RECORD "graphics-start-cod2x.txt"
#else
#define GRAPHICS_RECORD "graphics-start-original.txt"
#endif

int Win_GraphicsProbePending;

static const char *const stageNames[] = {
    "starting", "d3d9-loaded", "adapter-chosen", "device-created", "shaders-ready", "first-present", "first-map"
};
static const char *const errorNames[] = { "none", "d3d9-unavailable", "no-usable-adapter", "device-refused" };

static struct {
    DWORD pid;
    unsigned long long created;
    WinGraphicsStage stage;
    WinGraphicsError error;
    int requestedMode, activeMode, allowedModes, transparencyMsaa;
    unsigned adapterCount, adapterOrdinal;
    char description[257];
    unsigned vendor, device;
    int identified, dateKnown, hybrid, mapDrawn;
    ULARGE_INTEGER driverVersion;
    SYSTEMTIME driverDate;
    D3DPRESENT_PARAMETERS requested, attempted;
    D3DSURFACE_DESC actual;
    D3DCAPS9 caps;
    int capsKnown;
} probe;

static const char *ModeName(int mode, const char *unspecified)
{
    return mode == 1 ? "dx9" : mode == 2 ? "dx7" : unspecified;
}

static void WriteBuffer(FILE *file, const char *key, UINT width, UINT height, D3DFORMAT format,
                        D3DMULTISAMPLE_TYPE samples)
{
    if (width && height)
        fprintf(file, "%s=%ux%u,%u,%u\n", key, width, height, (unsigned)format, (unsigned)samples);
}

static void WriteProbe(void)
{
    if (!probe.created)
        return;

    char temporary[128];
    snprintf(temporary, sizeof(temporary), GRAPHICS_RECORD ".%lu.%llu.tmp", (unsigned long)probe.pid, probe.created);
    wchar_t *path = Win_OSPath(GRAPHICS_RECORD, 1);
    wchar_t *scratch = Win_OSPath(temporary, 1);
    if (!path || !scratch)
        goto done;

    /* Only a complete snapshot replaces the prior stage. CREATE_NEW also avoids
     * opening a pre-existing link at the temporary name. */
    HANDLE handle = CreateFileW(scratch, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE)
        goto done;
    int fd = _open_osfhandle((intptr_t)handle, _O_BINARY | _O_WRONLY);
    FILE *file = fd >= 0 ? _fdopen(fd, "wb") : NULL;
    if (!file) {
        if (fd >= 0)
            _close(fd);
        else
            CloseHandle(handle);
        DeleteFileW(scratch);
        goto done;
    }

    fprintf(file, "graphics-start=1\npid=%lu\ncreated=%llu\nrequested=%s\nactive=%s\nstage=%s\nerror=%s\n",
            (unsigned long)probe.pid, probe.created, ModeName(probe.requestedMode, "auto"),
            ModeName(probe.activeMode, "unknown"), stageNames[probe.stage], errorNames[probe.error]);
    if (probe.stage >= WIN_GRAPHICS_D3D9_LOADED)
        fprintf(file, "adapter-count=%u\n", probe.adapterCount);
    if (probe.stage >= WIN_GRAPHICS_ADAPTER_CHOSEN)
        fprintf(file, "adapter-ordinal=%u\n", probe.adapterOrdinal);
    if (probe.identified) {
        ULONGLONG version = probe.driverVersion.QuadPart;
        fprintf(file, "description=%s\nvendor=%04x\ndevice=%04x\ndriver-version=%u.%u.%u.%u\nhybrid=%d\n",
                probe.description, probe.vendor & 0xffff, probe.device & 0xffff,
                (unsigned)(version >> 48), (unsigned)(version >> 32) & 0xffff,
                (unsigned)(version >> 16) & 0xffff, (unsigned)version & 0xffff, probe.hybrid);
    }
    if (probe.dateKnown)
        fprintf(file, "driver-date=%04u-%02u-%02u\n", (unsigned)probe.driverDate.wYear,
                (unsigned)probe.driverDate.wMonth, (unsigned)probe.driverDate.wDay);

    if (probe.capsKnown) {
        const D3DCAPS9 *caps = &probe.caps;
#define CAP(name, field) fprintf(file, "cap-" name "=%08lx\n", (unsigned long)caps->field)
        CAP("caps2", Caps2);
        CAP("caps3", Caps3);
        CAP("presentation-intervals", PresentationIntervals);
        CAP("device", DevCaps);
        CAP("primitive-misc", PrimitiveMiscCaps);
        CAP("raster", RasterCaps);
        CAP("depth-compare", ZCmpCaps);
        CAP("source-blend", SrcBlendCaps);
        CAP("destination-blend", DestBlendCaps);
        CAP("alpha-compare", AlphaCmpCaps);
        CAP("texture", TextureCaps);
        CAP("texture-filter", TextureFilterCaps);
        CAP("cubemap-filter", CubeTextureFilterCaps);
        CAP("texture-address", TextureAddressCaps);
        CAP("stencil", StencilCaps);
        CAP("texture-op", TextureOpCaps);
        CAP("vertex-processing", VertexProcessingCaps);
        CAP("device2", DevCaps2);
        CAP("stretch-rect-filter", StretchRectFilterCaps);
#undef CAP
        fprintf(file, "pixel-shader=%u.%u\nvertex-shader=%u.%u\n"
                      "max-texture=%lux%lu\nmax-texture-stages=%lu\nmax-texture-samplers=%lu\n"
                      "max-lights=%lu\nmax-clip-planes=%lu\nmax-anisotropy=%lu\nmax-streams=%lu\n",
                (unsigned)D3DSHADER_VERSION_MAJOR(caps->PixelShaderVersion),
                (unsigned)D3DSHADER_VERSION_MINOR(caps->PixelShaderVersion),
                (unsigned)D3DSHADER_VERSION_MAJOR(caps->VertexShaderVersion),
                (unsigned)D3DSHADER_VERSION_MINOR(caps->VertexShaderVersion),
                (unsigned long)caps->MaxTextureWidth, (unsigned long)caps->MaxTextureHeight,
                (unsigned long)caps->MaxTextureBlendStages, (unsigned long)caps->MaxSimultaneousTextures,
                (unsigned long)caps->MaxActiveLights, (unsigned long)caps->MaxUserClipPlanes,
                (unsigned long)caps->MaxAnisotropy, (unsigned long)caps->MaxStreams);
    }

    if (probe.activeMode)
        fprintf(file, "renderer-mode-mask=%d\ntransparency-msaa=%d\n", probe.allowedModes, probe.transparencyMsaa);

    WriteBuffer(file, "buffer-requested", probe.requested.BackBufferWidth, probe.requested.BackBufferHeight,
                probe.requested.BackBufferFormat, probe.requested.MultiSampleType);
    WriteBuffer(file, "buffer-attempted", probe.attempted.BackBufferWidth, probe.attempted.BackBufferHeight,
                probe.attempted.BackBufferFormat, probe.attempted.MultiSampleType);
    WriteBuffer(file, "buffer-actual", probe.actual.Width, probe.actual.Height, probe.actual.Format,
                probe.actual.MultiSampleType);

    int complete = fputs("end=1\n", file) >= 0 && !ferror(file);
    if (fclose(file) != 0)
        complete = 0;
    if (!complete || !MoveFileExW(scratch, path, MOVEFILE_REPLACE_EXISTING))
        DeleteFileW(scratch);
done:
    free(path);
    free(scratch);
}

/* Query the installed driver's INF date for a uniquely matched present PCI
 * display adapter. Instance IDs, subsystem IDs and display names stay in memory. */
static void ReadDriverDate(const D3DADAPTER_IDENTIFIER9 *id, int *otherAdapter)
{
    HMODULE setup = LoadLibraryExW(L"setupapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!setup)
        return;
    __typeof__(&SetupDiGetClassDevsW) devices = (void *)GetProcAddress(setup, "SetupDiGetClassDevsW");
    __typeof__(&SetupDiEnumDeviceInfo) next = (void *)GetProcAddress(setup, "SetupDiEnumDeviceInfo");
    __typeof__(&SetupDiGetDeviceRegistryPropertyW) hardware =
        (void *)GetProcAddress(setup, "SetupDiGetDeviceRegistryPropertyW");
    __typeof__(&SetupDiGetDevicePropertyW) property = (void *)GetProcAddress(setup, "SetupDiGetDevicePropertyW");
    __typeof__(&SetupDiDestroyDeviceInfoList) release = (void *)GetProcAddress(setup, "SetupDiDestroyDeviceInfoList");
    if (!devices || !next || !hardware || !property || !release)
        goto done;
    HDEVINFO entries = devices(&GUID_DEVCLASS_DISPLAY, NULL, NULL, DIGCF_PRESENT);
    if (entries == INVALID_HANDLE_VALUE)
        goto done;

    wchar_t selected[64];
    int length = swprintf(selected, sizeof(selected) / sizeof(*selected), L"PCI\\VEN_%04X&DEV_%04X",
                          (unsigned)id->VendorId, (unsigned)id->DeviceId);
    if (id->SubSysId && length > 0) {
        int added = swprintf(selected + length, sizeof(selected) / sizeof(*selected) - length,
                             L"&SUBSYS_%08X", (unsigned)id->SubSysId);
        length = added > 0 ? length + added : -1;
    }
    FILETIME date = {0};
    unsigned matches = 0;
    for (DWORD index = 0; index < 64 && length > 0; ++index) {
        SP_DEVINFO_DATA info = { .cbSize = sizeof(info) };
        if (!next(entries, index, &info))
            break;
        wchar_t ids[1024] = {0};
        DWORD kind;
        if (!hardware(entries, &info, SPDRP_HARDWAREID, &kind, (BYTE *)ids, sizeof(ids) - sizeof(*ids), NULL) ||
            kind != REG_MULTI_SZ || _wcsnicmp(ids, L"PCI\\VEN_", 8))
            continue;

        if (_wcsnicmp(ids, selected, length) == 0) {
            DEVPROPTYPE type;
            if (++matches == 1 &&
                (!property(entries, &info, &DEVPKEY_Device_DriverDate, &type, (BYTE *)&date, sizeof(date), NULL, 0) ||
                 type != DEVPROP_TYPE_FILETIME))
                memset(&date, 0, sizeof(date));
        } else {
            *otherAdapter = 1;
        }
    }
    if (matches == 1 && (date.dwLowDateTime || date.dwHighDateTime))
        probe.dateKnown = FileTimeToSystemTime(&date, &probe.driverDate);

    release(entries);
done:
    FreeLibrary(setup);
}

/* MinGW's headers omit these D3DKMT structures. Match the Windows SDK ABI
 * for just the open, query and close calls used here. */
static int IsHybridIntegrated(const D3DADAPTER_IDENTIFIER9 *id)
{
    typedef struct { WCHAR name[32]; UINT handle; LUID luid; UINT source; } OpenAdapter;
    typedef struct { UINT handle, type; void *data; UINT size; } AdapterQuery;
    enum { AdapterType = 14, HybridIntegrated = 1 << 5, SoftwareDevice = 1 << 2 };
    HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
    if (!gdi)
        return 0;
    LONG (WINAPI *openAdapter)(OpenAdapter *) = (void *)GetProcAddress(gdi, "D3DKMTOpenAdapterFromGdiDisplayName");
    LONG (WINAPI *queryAdapter)(const AdapterQuery *) = (void *)GetProcAddress(gdi, "D3DKMTQueryAdapterInfo");
    LONG (WINAPI *closeAdapter)(const UINT *) = (void *)GetProcAddress(gdi, "D3DKMTCloseAdapter");
    if (!openAdapter || !queryAdapter || !closeAdapter)
        return 0;

    /* A switchable driver can advertise a render adapter different from the
     * GDI output. Require the device IDs to agree before using that output. */
    char selected[64];
    snprintf(selected, sizeof(selected), "PCI\\VEN_%04lX&DEV_%04lX", (unsigned long)id->VendorId,
             (unsigned long)id->DeviceId);
    for (DWORD index = 0; index < 64; ++index) {
        DISPLAY_DEVICEA display = { .cb = sizeof(display) };
        if (!EnumDisplayDevicesA(NULL, index, &display, 0))
            break;
        if (strncmp(display.DeviceName, id->DeviceName, sizeof(display.DeviceName)) ||
            _strnicmp(display.DeviceID, selected, strlen(selected)))
            continue;
        OpenAdapter adapter = {0};
        if (!MultiByteToWideChar(CP_ACP, 0, display.DeviceName, -1, adapter.name, 32) || openAdapter(&adapter) < 0)
            return 0;
        UINT flags = 0;
        AdapterQuery query = { adapter.handle, AdapterType, &flags, sizeof(flags) };
        int known = queryAdapter(&query) >= 0;
        closeAdapter(&adapter.handle);
        return known && (flags & (HybridIntegrated | SoftwareDevice)) == HybridIntegrated;
    }
    return 0;
}

void Win_GraphicsProbeBegin(int requestedMode)
{
    FILETIME created, exited, kernel, user;
    memset(&probe, 0, sizeof(probe));
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        probe.pid = GetCurrentProcessId();
        probe.created = ((unsigned long long)created.dwHighDateTime << 32) | created.dwLowDateTime;
    }
    probe.requestedMode = requestedMode;
    Win_GraphicsProbePending = probe.created != 0;
    WriteProbe();
}

void Win_GraphicsProbeStage(WinGraphicsStage stage)
{
    if (stage > probe.stage) {
        probe.stage = stage;
        probe.error = WIN_GRAPHICS_NO_ERROR;
        WriteProbe();
    }
}

void Win_GraphicsProbeError(WinGraphicsError error)
{
    if (probe.stage < WIN_GRAPHICS_DEVICE_CREATED) {
        probe.error = error;
        WriteProbe();
    }
}

void Win_GraphicsProbeAdapter(void *d3dObject, unsigned ordinal)
{
    IDirect3D9 *d3d = d3dObject;
    probe.adapterCount = IDirect3D9_GetAdapterCount(d3d);
    probe.adapterOrdinal = ordinal;
    probe.identified = probe.dateKnown = probe.hybrid = 0;
    probe.capsKnown = 0;
    memset(&probe.actual, 0, sizeof(probe.actual));
    probe.activeMode = 0;
    D3DADAPTER_IDENTIFIER9 id = {0};
    if (ordinal < probe.adapterCount) {
        Win_GraphicsProbeStage(WIN_GRAPHICS_ADAPTER_CHOSEN);
        if (SUCCEEDED(IDirect3D9_GetAdapterIdentifier(d3d, ordinal, 0, &id))) {
            probe.identified = 1;
            probe.vendor = id.VendorId;
            probe.device = id.DeviceId;
            probe.driverVersion.QuadPart = id.DriverVersion.QuadPart;
            /* Keep this a bounded display label, excluding control, path,
             * markup and record delimiter characters from the driver. */
            id.Description[sizeof(id.Description) - 1] = 0;
            size_t i = 0;
            if (!strpbrk(id.Description, ":/\\@")) {
                for (; i + 1 < sizeof(probe.description) && id.Description[i]; ++i) {
                    unsigned char c = (unsigned char)id.Description[i];
                    probe.description[i] = ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || strchr(" ._(),+-", c)) ? c : ' ';
                }
            }
            probe.description[i] = 0;

            int otherAdapter = 0;
            ReadDriverDate(&id, &otherAdapter);
            probe.hybrid = otherAdapter && IsHybridIntegrated(&id);
        }
    }
    WriteProbe();
}

void Win_GraphicsProbeRequest(const void *presentation)
{
    probe.attempted = *(const D3DPRESENT_PARAMETERS *)presentation;
    if (!probe.requested.BackBufferWidth)
        probe.requested = probe.attempted;
    WriteProbe();
}

void Win_GraphicsProbeDevice(void *deviceObject)
{
    /* Publish the device boundary before any new call into the driver. */
    Win_GraphicsProbeStage(WIN_GRAPHICS_DEVICE_CREATED);
    IDirect3DDevice9 *device = deviceObject;
    IDirect3DSurface9 *surface = NULL;
    if (device && SUCCEEDED(IDirect3DDevice9_GetBackBuffer(device, 0, 0, D3DBACKBUFFER_TYPE_MONO, &surface))) {
        IDirect3DSurface9_GetDesc(surface, &probe.actual);
        IDirect3DSurface9_Release(surface);
        WriteProbe();
    }
}

void Win_GraphicsProbeCaps(const void *caps)
{
    probe.caps = *(const D3DCAPS9 *)caps;
    probe.capsKnown = 1;
    WriteProbe();
}

void Win_GraphicsProbeMode(int activeMode, int allowedModes, int transparencyMsaa)
{
    probe.activeMode = activeMode;
    probe.allowedModes = allowedModes;
    probe.transparencyMsaa = transparencyMsaa;
    WriteProbe();
}

void Win_GraphicsProbeMapDrawn(void)
{
    if (probe.stage < WIN_GRAPHICS_FIRST_MAP)
        probe.mapDrawn = 1;
}

void Win_GraphicsProbePresent(int successful)
{
    if (successful && probe.stage >= WIN_GRAPHICS_SHADERS_READY && probe.stage < WIN_GRAPHICS_FIRST_MAP) {
        Win_GraphicsProbeStage(WIN_GRAPHICS_FIRST_PRESENT);
        if (probe.mapDrawn) {
            Win_GraphicsProbeStage(WIN_GRAPHICS_FIRST_MAP);
            Win_GraphicsProbePending = 0;
        }
    }
    probe.mapDrawn = 0;
}
#if COD2_WIN_GRAPHICS_FIXTURES

void Win_GraphicsProbeForceFailure(int afterDevice)
{
    const char *failure = getenv("COD2_UNBOUND_TEST_GRAPHICS_FAILURE");
    if (!failure || strcmp(failure, afterDevice ? "after-device" : "before-device"))
        return;

    if (!afterDevice)
        Win_GraphicsProbeError(WIN_GRAPHICS_DEVICE_REFUSED);
    ExitProcess(3);
}
#endif
