using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

/// <summary>
/// The page where a player can leave a tip (TipPage in Presentation.swift). While <see cref="Address"/> is empty the
/// launcher shows nothing about tips anywhere. The three launchers have the same address and words
/// (tools/tests/test_tip_page.py).
/// </summary>
public static partial class TipPage
{
    public const string Address = "";
    public const string Title = "Free, and staying free";
    public const string BeforeLink = "If you like CoD2 Unbound, you can ";
    public const string LinkText = "leave a tip";
    public const string AfterLink = ". It buys nothing extra.";
    public const string Body = BeforeLink + LinkText + AfterLink;
    public const string Opens = "Opens Ko-fi in your browser.";
    public const string Action = "Leave a Tip";
    public const string ContactName = "Ko-fi";
    public const string ContactText = "Only when you click to leave a tip, in Settings › About or What’s New. Your browser opens our tip page there. The launcher itself sends nothing.";

    public static Uri? Link { get; } = Page(Address);

    /// <summary>The address if it is one of Ko-fi's pages, null for anything else.</summary>
    public static Uri? Page(string address) => KoFiPage().IsMatch(address) ? new Uri(address) : null;

    [GeneratedRegex(@"\Ahttps://ko-fi\.com/[A-Za-z0-9_]+\z", RegexOptions.CultureInvariant)]
    private static partial Regex KoFiPage();
}
