# When does a recording release its movie packs?

Use this check with a licensed original CoD2x client and the build under
test, offline, in separate disposable game folders. It does not launch a
game. Use two different, known working local recordings on stock maps,
each with at least several seconds of play. Disable any option that quits
the client when a recording ends.

1. Run `python3 tests/cod2x/movie_packs.py prepare probe first second`.
   Use the names of your own recordings without their `.dm_1` extensions.
   Copy the generated `main` and `movie` folders into each test game root
   (the base path on desktop, the persistent home in the browser).
   Keep the recordings in `main/demos`. The control scripts stay in
   `main` so they still run when the archive is absent. Only the marker
   files live inside `movie/movieprobe.iwd`.
2. From a clean menu run `/exec probe_natural.cfg`. Watch both recordings
   start and finish by themselves. Check that the second one is the
   requested map or recording. Do not skip, seek or disconnect. Keep the
   observations from the first menu, playback, the first nextdemo
   callback, the second playback, its callback and the menu 45 command
   frames later. Discard the run if the menu has not settled.
3. Restart the client cleanly. Run `/exec probe_explicit.cfg`. This time
   the script disconnects during the first recording. Once the menu has
   settled run `/exec probe_after.cfg` separately, since disconnect can
   clear queued commands.
4. Copy only the nine results, without timestamps or colour codes, in the form `execing movieprobe_….cfg`
   or `couldn't exec movieprobe_….cfg`, in order, in a text file per
   client. Keep these files outside the source tree. Run
   `python3 tests/cod2x/movie_packs.py compare reference.txt candidate.txt`.

Exit 2 means the controls or the sequence failed. A client that never
mounted the archive cannot establish what happens at the end. Exit 1
means a difference, and 0 means the observations agree. Record the two
builds, the paths used and the table before deciding whether to change
the game. The check assumes no particular result at natural completion.
