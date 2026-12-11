using System.Xml.Linq;
using CoD2Unbound.Windows.Views;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void WindowsImportIconCases()
    {
        Check("Every Windows import source icon has a Fluent glyph", () =>
        {
            using var source = typeof(Program).Assembly.GetManifestResourceStream("WindowsLauncherStyles.xaml")
                ?? throw new InvalidDataException("Missing Windows launcher styles.");
            XNamespace xaml = "http://schemas.microsoft.com/winfx/2006/xaml";
            var glyphs = XDocument.Load(source).Descendants(xaml + "String")
                .Where(item => !string.IsNullOrWhiteSpace(item.Value))
                .Select(item => (string?)item.Attribute(xaml + "Key"))
                .ToHashSet(StringComparer.Ordinal);
            foreach (var icon in Enum.GetValues<ImportSourceIcon>())
            {
                string key = "Fluent" + icon;
                if (!glyphs.Contains(key))
                    throw new InvalidDataException($"Missing import icon resource {key}.");
            }
        });
    }
}
