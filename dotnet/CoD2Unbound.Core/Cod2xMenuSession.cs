namespace CoD2Unbound.Core;

public enum Cod2xMenuAction { Check, Download, Copy, Remove }

/// One operation per settings window. UI state belongs to the calling thread. Disk and network work
/// can finish after the view changes. The worker never keeps a control or a window handle.
public sealed class Cod2xMenuSession(Cod2xStorage files, string game, bool offline, ReleaseDownload? source = null)
{
    public const string Title = "CoD2x menus and icons";
#if COD2_CODX_147
    public const string Explanation = "Get menus, icons, fonts and translations from the CoD2x project (6.7 MB) or copy them from a Windows game folder with CoD2x.";
#else
    public const string Explanation = "CoD2x’s own menus and icons, which can’t ship with the app: download them from the CoD2x project (2.6 MB) or copy them from a Windows game folder with CoD2x.";
#endif
    public const string Copy = "Copy From Folder…";
    public const string Cancelled = "Download cancelled. You can try again whenever you’re ready.";
    private static readonly Lazy<ReleaseDownload> Remote = new(() => new(ReleaseDownload.CreateClient()));
    private CancellationTokenSource? active;
    public string Game => game;
    public bool Installed { get; private set; }
    public string? Message { get; private set; }
    public bool Busy => active != null;
    public bool CanCancel { get; private set; }
    public string Detail => Message is null ? Explanation : Explanation + "\n" + Message;
    public void Cancel() => active?.Cancel();

    public async Task RunAsync(Cod2xMenuAction action, string? folder = null)
    {
        if (Busy) return;
        using var stop = new CancellationTokenSource();
        active = stop;
        CanCancel = action is Cod2xMenuAction.Download or Cod2xMenuAction.Copy;
        Message = action switch
        {
            Cod2xMenuAction.Download => "Downloading…",
            Cod2xMenuAction.Copy => "Copying…",
            _ => null
        };
        try
        {
            var status = await Task.Run(async () =>
            {
                var token = stop.Token;
                switch (action)
                {
                    case Cod2xMenuAction.Download:
                        if (offline) throw new HttpRequestException();
                        using (var stream = new MemoryStream(Cod2xFiles.ReleaseSize))
                        {
                            await (source ?? Remote.Value).CopyCod2xAsync(stream, token).ConfigureAwait(false);
                            Cod2xFiles.InstallRelease(files, stream, token);
                        }
                        break;
                    case Cod2xMenuAction.Copy:
                        if (string.IsNullOrEmpty(folder)) throw new FileNotFoundException();
                        Cod2xFiles.InstallFromDll(files, files.ReadDll(folder), token);
                        break;
                    case Cod2xMenuAction.Remove:
                        Cod2xFiles.Remove(files);
                        break;
                }
                return Cod2xFiles.Status(files, game);
            }, stop.Token);
            Installed = status.Installed;
            Message = status.Message == "Not installed" || status.Message == "Installed · " + Cod2xFiles.Version ? null : status.Message;
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested) { Message = Cancelled; }
        catch (Exception error) when (error is IOException or InvalidDataException or HttpRequestException
            or OperationCanceledException or UnauthorizedAccessException or ArgumentException)
        {
            Message = action switch
            {
                Cod2xMenuAction.Remove => "Couldn’t remove the files.",
                Cod2xMenuAction.Download when error is InvalidDataException =>
                    $"The download didn’t match CoD2x {Cod2xFiles.Version}, so it wasn’t used.",
                Cod2xMenuAction.Download => "Couldn’t download. Check your connection and try again.",
                Cod2xMenuAction.Copy when error is FileNotFoundException or InvalidDataException =>
                    "This folder doesn’t have CoD2x installed.",
                _ => "Couldn’t read that folder."
            };
        }
        finally
        {
            active = null;
            CanCancel = false;
        }
    }
}
