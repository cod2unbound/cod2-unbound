using System.Collections.Immutable;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    ZpamDownload? hostingZpam;
    delegate void HostingResponse(nint dialog, int response, nint data);

    nint HostingZpam(bool installed)
    {
        var line = hosted.ZpamLine;
        var title = line == ZpamLine.Four ? "zPAM 4" : "zPAM 3";
        var service = launcher.Hosting;
        var download = hostingZpam ??= new(new HostingZpamSource(service), service.Files);
        var state = download.State(line);
        var rows = new List<nint>
        {
            Text("Competitive servers use zPAM. The server checks for updates and players’ games fetch maps from cod2x.me.", "muted")
        };
        if (installed)
            rows.Add(Text($"{title} installed", "success"));
        else if (service.LoopbackOnly)
            rows.Add(Text($"{title} is missing. Downloads are unavailable in local-only mode.", "warning"));
        else if (state is { Phase: ZpamDownloadPhase.Missing, Release: { } release })
            rows.Add(Row(Text($"{release.Asset}  ·  {HostingCustom.Size(release.Bytes)}", "code"), Space(),
                Button("Get zPAM…", async () =>
                {
                    if (await AskAsync($"Download zPAM {release.Version}?",
                        $"Get {release.Asset} ({HostingCustom.Size(release.Bytes)}) from the zPAM project on GitHub and check its checksum before installing it for your servers.", "Download"))
                        await RunZpamAsync(download, line, true);
                })));
        else
        {
            if (state.Problem is { } problem) rows.Add(Text(problem, "warning"));
            rows.Add(Row(Text($"{title} is required. Check the project’s releases on GitHub.", "muted"), Space(),
                Button(state.Problem is null ? "Check for zPAM" : "Try Again", () => RunZpamAsync(download, line, false))));
        }
        return Stack([.. rows]);
    }

    async Task RunZpamAsync(ZpamDownload download, ZpamLine line, bool install)
    {
        if (launcher.Hosting.LoopbackOnly) return;
        using var stop = new CancellationTokenSource();
        nint dialog = gtk_dialog_new();
        gtk_window_set_transient_for(dialog, win);
        gtk_window_set_modal(dialog, true);
        gtk_window_set_title(dialog, "Competitive rules");
        nint status = Text(install ? "Getting zPAM…" : "Checking GitHub for zPAM…", "muted");
        gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Text("zPAM", "heading"), status));
        nint cancel = gtk_dialog_add_button(dialog, "Cancel", -6);
        bool open = true;
        void Cancel()
        {
            if (!open || stop.IsCancellationRequested) return;
            gtk_widget_set_sensitive(cancel, false);
            gtk_label_set_text(status, "Cancelling…");
            stop.Cancel();
        }
        On(dialog, "response", (HostingResponse)((_, _, _) => Cancel()));
        On(dialog, "delete-event", (CloseCallback)((_, _, _) => { Cancel(); return 1; }));
        On(dialog, "destroy", (Click)((_, _) => { open = false; stop.Cancel(); }));
        try
        {
            gtk_widget_show_all(dialog);
            Task work = Task.Run(() => install ? download.GetAsync(line, stop.Token) : download.LookUpAsync(line, stop.Token));
            while (await Task.WhenAny(work, Task.Delay(200)) != work)
            {
                if (open && !stop.IsCancellationRequested &&
                    download.State(line) is { Release: { } release, Received: var bytes })
                    gtk_label_set_text(status, bytes < release.Bytes
                        ? $"{HostingCustom.Size(bytes)} of {HostingCustom.Size(release.Bytes)}"
                        : "Verifying and installing zPAM…");
            }
            await work;
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested) { }
        finally
        {
            if (open) gtk_widget_destroy(dialog);
        }
    }

    sealed class HostingZpamSource(LinuxHosting service) : IZpamDownloadSource
    {
        static readonly ReleaseDownload Remote = new(ReleaseDownload.CreateClient());
        public string? InstalledVersion(ZpamLine line) => service.Files.InstalledVersion(line);

        public async ValueTask<ImmutableArray<byte>> ListAsync(CancellationToken cancellationToken)
        {
            if (service.LoopbackOnly) throw new IOException("Online checks are disabled.");
            return await Remote.ReadZpamListingAsync(cancellationToken).ConfigureAwait(false);
        }

        public async ValueTask<Stream> DownloadAsync(ZpamRelease release, Action<long> progress, CancellationToken cancellationToken)
        {
            if (service.LoopbackOnly) throw new IOException("Downloads are disabled.");
            if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
            using var folder = LinuxGameFiles.CreatePrivateDirectory(Path.Join(service.Root, "zpam"));
            string path = Path.Join(LinuxGameFiles.Descriptor(folder), $".download-{Guid.NewGuid():N}");
            var archive = new FileStream(path, new FileStreamOptions
            {
                Mode = FileMode.CreateNew, Access = FileAccess.ReadWrite, Share = FileShare.None,
                UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite, Options = FileOptions.Asynchronous
            });
            try
            {
                // Keep only the open descriptor, even if the transfer is interrupted.
                File.Delete(path);
                await Remote.CopyZpamAsync(release, archive, progress, cancellationToken).ConfigureAwait(false);
                archive.Position = 0;
                return archive;
            }
            catch
            {
                await archive.DisposeAsync().ConfigureAwait(false);
                throw;
            }
        }
    }
}
