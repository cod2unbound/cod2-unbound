using System.Globalization;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>One desktop activation. The UI confirms connections and reviews imports.</summary>
internal abstract record LinuxActivation
{
    private LinuxActivation() { }

    internal sealed record Connect(ServerLink Link) : LinuxActivation;
    internal sealed record Setup(string Id) : LinuxActivation;
    internal sealed record Config(string Path) : LinuxActivation;
    internal sealed record Pasted(ConfigImportInput.Paste Input) : LinuxActivation;
    internal sealed record Demo(string Path) : LinuxActivation;
    internal sealed record Invalid(string Message) : LinuxActivation;

    // Neither a private path nor a link containing a password belongs in diagnostics.
    public sealed override string ToString() => GetType().Name;

    // Text comes only from the user's Paste Config action, never command-line arguments.
    internal static LinuxActivation Paste(string? text)
    {
        if (string.IsNullOrWhiteSpace(text)) return new Invalid("The clipboard has no config text to review.");
        if (text.Length > new ConfigImportLimits().MaximumFileBytes)
            return new Invalid("The pasted config exceeds the game’s 65,535-byte limit.");
        try { return new Pasted(new([.. ConfigDocument.Encode(text)])); }
        catch (ConfigEditException) { return new Invalid("The game can’t read some characters in the pasted config."); }
    }

    // A desktop entry passes one %u as one argv element. Never split the input,
    // interpret it as a command, or accept a prefix and discard extra arguments.
    internal static LinuxActivation? Parse(string[] arguments)
    {
        if (arguments is [] or ["--"])
            return null;
        if (arguments is not ([_] or ["--", _]))
            return new Invalid("Open one link or file at a time.");
        string input = arguments[^1];
        if (SetupLink.IsSetupScheme(input))
            return SetupLink.Parse(input) is { } id ? new Setup(id) :
                new Invalid("This link isn’t a player setup CoD2 Unbound can open.");
        if (input.StartsWith("cod2:", StringComparison.OrdinalIgnoreCase) ||
            input.StartsWith("cod2x:", StringComparison.OrdinalIgnoreCase))
            return ServerLink.Parse(input) is { } link ? new Connect(link) :
                new Invalid("This link isn’t a server address CoD2 Unbound can open.");

        string? path = input.StartsWith("file:", StringComparison.OrdinalIgnoreCase) ? FilePath(input[5..]) : input;
        if (path is not null && path.StartsWith('/') && !path.Contains('\\') && !path.Any(char.IsControl) &&
            !path.Split('/').Skip(1).Any(part => part is "" or "." or "..") && !ConfigImportLoader.IsCredentialFile(path))
        {
            string extension = Path.GetExtension(path);
            if (extension.Equals(".cfg", StringComparison.OrdinalIgnoreCase))
                return new Config(path);
            if (extension.Equals(".dm_1", StringComparison.OrdinalIgnoreCase))
                return new Demo(path);
        }
        return new Invalid("Choose a local .cfg config file or a .dm_1 demo recording.");
    }

    private static readonly UTF8Encoding Utf8 = new(false, true);

    // Do not let URI normalization discard a remote authority or a dot
    // component. Decode exactly once. A plus in a filename is a literal plus.
    internal static string? FilePath(string value)
    {
        if (value.Contains('?') || value.Contains('#'))
            return null;
        if (value.StartsWith("//", StringComparison.Ordinal))
        {
            int slash = value.IndexOf('/', 2);
            if (slash < 0 || slash > 2 && !value[2..slash].Equals("localhost", StringComparison.OrdinalIgnoreCase))
                return null;
            value = value[slash..];
        }
        try
        {
            byte[] bytes = Utf8.GetBytes(value);
            int written = 0;
            for (int i = 0; i < bytes.Length; i++)
            {
                byte octet = bytes[i];
                if (octet == '%')
                {
                    if (i + 2 >= bytes.Length || !byte.TryParse(bytes.AsSpan(i + 1, 2), NumberStyles.AllowHexSpecifier,
                        CultureInfo.InvariantCulture, out octet) || octet == '/')
                        return null;
                    i += 2;
                }
                bytes[written++] = octet;
            }
            return Utf8.GetString(bytes, 0, written);
        }
        catch (EncoderFallbackException) { return null; }
        catch (DecoderFallbackException) { return null; }
    }
}
