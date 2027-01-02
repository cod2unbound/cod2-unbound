#if COD2_CODX_147
using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

public static class TranslationConsent
{
    public const string Title = "Share game translations with CoD2x";
    public const string Description = "CoD2x receives your game and system languages, the CoD2x version, an ID for this installation and an ID for this computer. It also receives the names of your language archives and files. If CoD2x requests missing translations or fonts, the game sends those files to help support your language. Sharing starts the next time CoD2x opens. Turning it off stops new requests.";

    public static ImmutableDictionary<string, string?> WithTranslationConsent(
        this ImmutableDictionary<string, string?> environment, ClientLaunchRequest? request = null, string? settingsPath = null)
    {
        var id = request is { Edition: GameEdition.Cod2x, Settings.ShareCoD2xTranslations: true }
            ? request.Settings.TranslationInstallId : null;
        return environment.SetItem("COD2_UNBOUND_COD2X_LANGUAGES", id.HasValue ? "1" : null)
            .SetItem("COD2_UNBOUND_LANGUAGE_INSTALL_ID", id?.ToString("D"))
            .SetItem("COD2_UNBOUND_LANGUAGE_SETTINGS", id.HasValue ? settingsPath : null)
            .SetItem("COD2_UNBOUND_SYSTEM_LANGUAGE", id.HasValue ? CultureInfo.CurrentUICulture.TwoLetterISOLanguageName : null);
    }
}
#endif
