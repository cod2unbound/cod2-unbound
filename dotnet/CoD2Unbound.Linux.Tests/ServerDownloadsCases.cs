using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ServerDownloadsCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-downloads-");
        try
        {
            string root = sandbox.FullName;
            string home = Path.Join(root, "home");
            string data = Path.Join(home, "installed");
            bool running = false;
            LinuxServerDownloads Open() => new(home, () => data, () => running);
            string Write(string relative, string text)
            {
                string path = Path.Join(home, relative);
                Directory.CreateDirectory(Path.GetDirectoryName(path)!);
                File.WriteAllText(path, text);
                return path;
            }

            string map = Write("main/map.iwd", "map");
            string mod = Write("mods/team/gear.iwd", "gear");
            string local = Write("main/mine.iwd", "own");
            string stock = Write("main/iw_00.iwd", "one");
            string installed = Write("installed/main/map.iwd", "two");
            string stale = Write("main/stale.iwd", "longer");
            File.CreateSymbolicLink(Path.Join(home, "main/link.iwd"), local);
            Directory.CreateSymbolicLink(Path.Join(home, "alias"), Path.Join(home, "main"));
            var service = Open();
            Check((await service.ReviewAsync()).Items.IsEmpty, "no inferred downloads");
            const string records = "cod2-unbound-downloads 1\n3 MAIN/MAP.iwd\n4 mods/team/gear.iwd\n" +
                "3 main/iw_00.iwd\n3 installed/main/map.iwd\n3 main/stale.iwd\n3 main/link.iwd\n3 alias/mine.iwd\n";
            string ledger = Write("server-downloads.txt", records);
            var review = await service.ReviewAsync();
            Check(review.Items.Select(item => item.Path).SequenceEqual([map, mod]), "receipt and exclusions");
            var item = review.Items[0];
            var forged = await service.RemoveAsync(review, [item with { Path = local }]);
            Check(forged.Notice is not null && File.Exists(local), "selection belongs to the reviewed list");
            var outdated = await service.RemoveAsync(review, [item]);
            Check(outdated.Notice is not null && File.Exists(map), "superseded review");

            review = outdated.Review;
            Task<ServerDownloadsRemoval> pending;
            await using (await LinuxGameSession.OpenLeaseAsync(home, ".launcher-start.lock", default))
            {
                pending = service.RemoveAsync(review, review.Items);
                Check(!pending.IsCompleted, "wait for launch reservation");
                running = true;
            }
            Check((await pending).Review.GameRunning && File.Exists(map) && File.Exists(mod), "game started while waiting");
            running = false;
            string bin = Path.Join(home, ".server-trash");
            bool interrupted = false;
            var racing = new LinuxServerDownloads(home, () => data, () =>
                interrupted |= Directory.Exists(bin) && Directory.EnumerateFiles(bin, "server-downloads.txt", SearchOption.AllDirectories).Any());
            var before = await racing.ReviewAsync();
            await racing.RemoveAsync(before, [before.Items[0]]);
            Check(interrupted && File.Exists(map) && !Directory.EnumerateFileSystemEntries(bin).Any(),
                "game started after receipt write leaves no empty entry");
            review = await service.ReviewAsync();
            File.Move(map, Path.Join(root, "original"));
            Write("main/map.iwd", "new");
            var changed = await service.RemoveAsync(review, review.Items);
            Check(changed.Notice is { } notice && !notice.Contains("Recycle Bin", StringComparison.Ordinal) &&
                File.ReadAllText(map) == "new" && !File.Exists(mod), "same-size replacement and partial success");
            Check(File.ReadAllText(service.Trash.Single().Path) == "gear", "move preserved bytes");
            const UnixFileMode owner = UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute;
            Check(File.GetUnixFileMode(Path.Join(home, ".server-trash")) == owner, "owner-only Trash");

            service = Open();
            await service.ReviewAsync();
            var trashed = service.Trash.Single();
            Check(trashed.Id == "mods/team/gear.iwd", "recover nested original path after restart");
            await Refused(() => service.RestoreAsync(trashed with { Name = "../mine.iwd" }));
            running = true;
            await Refused(() => service.RestoreAsync(trashed));
            running = false;
            string occupied = Write("mods/team/GEAR.IWD", "user");
            await Refused(() => service.RestoreAsync(trashed));
            Check(File.ReadAllText(occupied) == "user" && File.Exists(trashed.Path), "case collision preserves both files");
            File.Move(occupied, Path.Join(root, "user"));
            string mods = Path.Join(home, "mods");
            string moved = Path.Join(root, "saved");
            Directory.Move(mods, moved);
            Directory.CreateSymbolicLink(mods, moved);
            await Refused(() => service.RestoreAsync(trashed));
            Check(!File.Exists(mod), "no restore through linked ancestor");
            Directory.Move(mods, Path.Join(root, "alias"));
            Directory.Move(moved, mods);
            data = mods;
            await Refused(() => service.RestoreAsync(trashed));
            await service.ReviewAsync();
            await Refused(() => service.RestoreAsync(service.Trash.Single()));
            data = Path.Join(home, "installed");
            await service.ReviewAsync();
            await service.RestoreAsync(service.Trash.Single());
            Check(service.Trash.IsEmpty && File.ReadAllText(mod) == "gear", "restore to original location");
            Check(!Directory.EnumerateFileSystemEntries(Path.Join(home, ".server-trash")).Any(),
                "restore removed the private receipt");

            var restored = await service.ReviewAsync();
            await service.RemoveAsync(restored, [restored.Items.Single(i => i.Path == mod)]);
            var previous = service.Trash.Single();
            await service.ReviewAsync();
            await Refused(() => service.DeleteAsync(previous));
            var remove = service.Trash.Single();
            await Refused(() => service.DeleteAsync(remove with { Path = local }));
            Task purge;
            await using (await LinuxGameSession.OpenLeaseAsync(home, ".launcher-start.lock", default))
            {
                purge = service.DeleteAsync(remove);
                Check(!purge.IsCompleted, "deletion waits for the launch reservation");
                running = true;
            }
            await Refused(() => purge);
            running = false;
            data = Path.Join(home, ".server-trash");
            await service.ReviewAsync();
            await Refused(() => service.DeleteAsync(service.Trash.Single()));
            data = Path.Join(home, "installed");
            await service.ReviewAsync();
            Check(File.ReadAllText(remove.Path) == "gear", "stale and busy deletions preserve the download");
            Write("mods/team/gear.iwd", "gear");
            await service.DeleteAsync(service.Trash.Single());
            Check(service.Trash.IsEmpty && !File.Exists(remove.Path) &&
                !Directory.EnumerateFileSystemEntries(Path.Join(home, ".server-trash")).Any() &&
                File.ReadAllText(mod) == "gear" && File.ReadAllText(ledger) == records,
                "permanent deletion frees the reviewed copy only");

            service = Open();
            review = await service.ReviewAsync();
            Check(review.Items.Length == 2 && service.Trash.IsEmpty, "restored item stays out of Trash");
            File.Move(map, Path.Join(root, "replacement"));
            File.CreateSymbolicLink(map, local);
            var linked = await service.RemoveAsync(review, [review.Items[0]]);
            Check(linked.Notice is not null && File.ReadAllText(local) == "own", "replacement link refused");
            Directory.Move(bin, Path.Join(root, "old-trash"));
            string outside = Directory.CreateDirectory(Path.Join(root, "outside")).FullName;
            Directory.CreateSymbolicLink(bin, outside);
            var refused = await service.RemoveAsync(linked.Review, linked.Review.Items);
            Check(refused.Notice is not null && File.Exists(mod) && !Directory.EnumerateFileSystemEntries(outside).Any(),
                "linked Trash cannot redirect a move");
            Directory.Move(bin, Path.Join(root, "bin-link"));
            var movedAgain = await service.RemoveAsync(refused.Review, refused.Review.Items);
            Check(movedAgain.Notice is null && movedAgain.Review.Items.IsEmpty, "successful batch move");
            trashed = service.Trash.Single();
            File.Move(trashed.Path, Path.Join(root, "preserved"));
            File.WriteAllText(trashed.Path, "edit");
            await Refused(() => service.RestoreAsync(trashed));
            await Refused(() => service.DeleteAsync(trashed));
            Check(File.ReadAllText(trashed.Path) == "edit", "do not permanently delete a replacement");
            service = Open();
            await service.ReviewAsync();
            Check(service.Trash.IsEmpty && !File.Exists(mod), "replacement in Trash ignored after restart");
            Write("mods/team/gear.iwd", "gear");
            File.Move(ledger, Path.Join(root, "receipt"));
            File.CreateSymbolicLink(ledger, Path.Join(root, "receipt"));
            Check((await service.ReviewAsync()).Items.IsEmpty && File.ReadAllText(Path.Join(root, "receipt")) == records,
                "linked receipt ignored and original unchanged");
            Check(File.Exists(stock) && File.Exists(stale) && File.Exists(installed), "excluded content unchanged");
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux server downloads, launch guard, replacement checks and persistent private Trash");
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidOperationException(reason);
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected Trash operation to be refused.");
    }
}
