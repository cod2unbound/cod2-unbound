using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed class LinuxConfigImportFiles : IConfigImportFiles
{
    private static readonly Lazy<ConfigImportCatalogAdapter> Catalog = new(() => new(ConfigCatalog.LoadBundled()));

    internal static async ValueTask<ConfigImportSession> ReviewAsync(ConfigImportInput input, ConfigDialect dialect,
        string displayName, CancellationToken token = default)
    {
        var loader = new ConfigImportLoader(Catalog.Value, new LinuxConfigImportFiles());
        var bundle = await loader.LoadAsync(input, dialect, token).ConfigureAwait(false);
        return new(bundle, dialect, Catalog.Value, displayName, ConfigImportPlatform.Linux, ConfigImportPlatform.Linux);
    }

    internal static ValueTask<ConfigImportReceipt> ApplyAsync(ConfigImportSession review, ConfigStudioSession studio,
        CancellationToken token = default) => review.ApplyAsync(new Destination(studio), token);

    private sealed class Destination(ConfigStudioSession studio) : IConfigImportStore
    {
        public ConfigDialect Dialect => studio.Dialect;
        public ValueTask<ConfigImportReceipt> CommitReviewedAsync(ConfigImportWrite write, CancellationToken cancellationToken) =>
            studio.CommitReviewedImportAsync(write, cancellationToken);
    }

    public async ValueTask<ConfigImportLocalFile> ResolveFileAsync(Uri file, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        string path = LocalPath(file);
        if (Path.GetDirectoryName(path) is not { } parent || ConfigImportLoader.IsCredentialFile(Path.GetFileName(path)))
            throw new ConfigImportException(ConfigImportFailure.OutsideRoot);
        var root = await ResolveFolderAsync(new Uri(parent), cancellationToken).ConfigureAwait(false);
        return new(root, Path.GetFileName(path));
    }

    public ValueTask<Uri> ResolveFolderAsync(Uri folder, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        try
        {
            using var directory = LinuxGameFiles.OpenDirectory(LocalPath(folder));
            return ValueTask.FromResult(folder);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { throw Failure(error); }
    }

    public async ValueTask<ImmutableArray<byte>> ReadAsync(Uri root, string relativePath, int maximumBytes,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (ConfigImportLoader.IsCredentialFile(relativePath))
            throw new ConfigImportException(ConfigImportFailure.OutsideRoot);
        try
        {
            using var input = LinuxGameFiles.Open(LocalPath(root), relativePath);
            long length = input.Length;
            if (length > maximumBytes)
                throw new ConfigImportException(ConfigImportFailure.TooLarge);
            byte[] data = new byte[(int)length];
            await input.ReadExactlyAsync(data, cancellationToken).ConfigureAwait(false);
            if (input.ReadByte() != -1)
                throw new ConfigImportException(ConfigImportFailure.TooLarge);
            return ImmutableCollectionsMarshal.AsImmutableArray(data);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { throw Failure(error); }
    }

    private static string LocalPath(Uri uri) => uri.IsAbsoluteUri && uri.IsFile && uri.Host.Length == 0 &&
        Path.IsPathFullyQualified(uri.LocalPath) && !uri.LocalPath.Contains('\0')
            ? uri.LocalPath : throw new ConfigImportException(ConfigImportFailure.OutsideRoot);

    private static ConfigImportException Failure(Exception error) => error as ConfigImportException ??
        new(error is FileNotFoundException or EndOfStreamException ? ConfigImportFailure.MissingEntry :
            ConfigImportFailure.OutsideRoot, innerException: error);
}
