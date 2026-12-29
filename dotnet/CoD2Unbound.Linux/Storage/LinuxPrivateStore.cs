using System.Security.Cryptography;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// The launcher only needs to know whether a key is present. The game consumes it
// directly. Keep saved server passwords in separate owner-only files.
internal sealed class LinuxPrivateStore(LinuxSettingsFolder config) : ISecretStore
{
    private const string KeyFile = "multiplayer";
    internal const string ConfigVariable = "COD2_UNBOUND_CONFIG_ROOT";
    internal string Root => config.Root;
    internal bool HasStoredKey => LinuxGameFiles.HasPrivateFile(Root, KeyFile, "codkey=".Length + 20 + 1);

    private static string Slot(string name)
    {
        if (!name.StartsWith("server-password/", StringComparison.Ordinal))
            throw new ArgumentException("Expected a server password slot.");
        return "password-" + Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(name)));
    }

    public async ValueTask<string?> ReadAsync(string name, CancellationToken token)
    {
        var saved = await config.ReadAsync(Slot(name), token).ConfigureAwait(false);
        return saved.HasValue ? Encoding.UTF8.GetString(saved.Value.AsSpan()) : null;
    }

    public ValueTask WriteAsync(string name, string? value, CancellationToken token)
    {
        bool key = name == SetupSession.KeySecret;
        string file = key ? KeyFile : Slot(name);
        if (value is null) return config.DeleteAsync(file, token);
        if (key)
        {
            if (!CdKey.IsValid(value)) throw new ArgumentException("Check the CD key.");
            value = $"codkey={CdKey.Normalize(value)}\n";
        }
        return config.WriteAsync(file, [.. Encoding.UTF8.GetBytes(value)], token);
    }
}
