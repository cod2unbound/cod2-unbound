using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

/// Fixture builds only: the picture pass shows made-up recordings (COD2_UNBOUND_TEST_RECORDINGS = a folder with one
/// answer for each recording, name.json; a recording without one is never finished. Its places are name.places.json, and the
/// map every recording shows is plan.json). Public builds compile the empty half.
internal static class RecordingFixture
{
#if UPDATE_FIXTURES
    internal static IRecordingReader? Reader => WindowsLauncherSession.HasFixtureHome &&
        Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_RECORDINGS") is { Length: > 0 } folder ? new Answers(folder) : null;

    internal static IMapDrawer? Drawer => Reader as IMapDrawer;

    private sealed class Answers(string folder) : IRecordingReader, IMapDrawer
    {
        public bool Available => true;

        public async Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken) =>
            await AnswerAsync(Path.GetFileNameWithoutExtension(recording) + ".places.json");

        public async Task<RecordingAnswer?> DrawAsync(string map, IReadOnlyList<string> archives, CancellationToken cancellationToken) => await AnswerAsync("plan.json");

        private async Task<RecordingAnswer?> AnswerAsync(string name) =>
            File.Exists(Path.Join(folder, name)) ? new(await File.ReadAllBytesAsync(Path.Join(folder, name), CancellationToken.None), 0) : null;

        public async Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken)
        {
            string answer = Path.Join(folder, Path.GetFileNameWithoutExtension(recording) + (header ? ".header.json" : ".json"));
            if (!File.Exists(answer))
            {
                if (header)
                    return null;
                try { await Task.Delay(Timeout.Infinite, cancellationToken); }
                catch (OperationCanceledException) { }
                return null;
            }
            byte[] output = await File.ReadAllBytesAsync(answer, CancellationToken.None);
            return new(output, System.Text.Encoding.UTF8.GetString(output).Contains("\"readable\":false", StringComparison.Ordinal) ? 1 : 0);
        }
    }
#else
    internal static IRecordingReader? Reader => null;
    internal static IMapDrawer? Drawer => null;
#endif
}
