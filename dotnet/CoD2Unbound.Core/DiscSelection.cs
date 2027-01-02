namespace CoD2Unbound.Core;

/// <summary>Retain incomplete CDs while their drive is reused. Setup serializes
/// selection and installation, then disposes the set on Cancel, Back or success.</summary>
public sealed class DiscSelection(StringComparer? folderNames = null,
    Func<(FileStream Output, Func<Stream> Open)>? temporaryCopy = null, Func<long>? temporarySpace = null) : IDisposable
{
    private readonly List<DiscFile> saved = [];
    private readonly List<FileStream> copies = [];
    private readonly Dictionary<string, Func<IEnumerable<DiscFile>>> folders = new(folderNames ?? StringComparer.OrdinalIgnoreCase);
    private int volumes;
    private long kept;
    public bool CanEject { get; private set; }

    private static (FileStream, Func<Stream>) CreateCopy(string temp)
    {
        string path = Path.Join(temp, Path.GetRandomFileName());
        var output = new FileStream(path, FileMode.CreateNew, FileAccess.Write,
            FileShare.Read, 4096, FileOptions.DeleteOnClose);
        return (output, () => new FileStream(path, FileMode.Open,
            FileAccess.Read, FileShare.ReadWrite | FileShare.Delete));
    }

    public DiscInstall Add(string folder, Func<IEnumerable<DiscFile>> read, bool optical, long? available = null)
    {
        bool replacing = folders.ContainsKey(folder);
        if (!replacing && volumes >= 32)
            throw new IOException("Choose just the folders from one copy of the game.");
        // Ordinary folders stay live, so adding a missing file and choosing
        // the folder again refreshes the plan without duplicating entries.
        var selected = new List<DiscFile>(saved);
        foreach (var (path, scan) in folders)
            if (!folders.Comparer.Equals(folder, path))
                selected.AddRange(scan());
        var incoming = read().Where(file => DiscInstall.IsInput(file.Name)).ToList();
        if (incoming.Count == 0)
            throw new IOException("Choose a disc or folder with game files.");
        var plan = new DiscInstall(selected.Concat(incoming));
        bool keep = optical && plan.Missing.Length != 0;
        if (keep)
        {
            long bytes = 0;
            foreach (var file in incoming)
            {
                if (file.Bytes <= 0 || file.Bytes > (16L << 30) - kept - bytes)
                    throw new IOException("This disc is incomplete or uses an unsupported format.");
                bytes += file.Bytes;
            }
            string temp = Path.GetTempPath();
            long free = available ?? temporarySpace?.Invoke() ?? new DriveInfo(Path.GetPathRoot(temp)!).AvailableFreeSpace;
            if (free < bytes + 1_048_576)
                throw new IOException("Make more room on this PC to copy the disc, then try again.");

            // Keep the previous selection usable even if a read fails halfway through.
            var pending = new List<FileStream>();
            try
            {
                byte[] buffer = new byte[256 * 1024];
                for (int i = 0; i < incoming.Count; i++)
                {
                    var file = incoming[i];
                    using var input = file.Open();
                    var (output, open) = temporaryCopy?.Invoke() ?? CreateCopy(temp);
                    pending.Add(output);
                    long left = file.Bytes;
                    while (left > 0)
                    {
                        int n = (int)Math.Min(left, buffer.Length);
                        input.ReadExactly(buffer, 0, n);
                        output.Write(buffer, 0, n);
                        left -= n;
                    }
                    output.Flush();
                    incoming[i] = file with { Open = open };
                }
                plan = new DiscInstall(selected.Concat(incoming));
                copies.AddRange(pending);
                kept += bytes;
            }
            catch
            {
                foreach (var stream in pending)
                    stream.Dispose();
                throw;
            }
            saved.AddRange(incoming);
            folders.Remove(folder);
        }
        else
            folders[folder] = read;
        if (!replacing)
            volumes++;
        CanEject = keep;
        return plan;
    }

    public void Dispose()
    {
        foreach (var stream in copies)
            stream.Dispose();
        copies.Clear();
        saved.Clear();
        folders.Clear();
        volumes = 0;
        kept = 0;
        CanEject = false;
    }
}
