# A 20-minute check on a Linux PC or Steam Deck

Try **one package on one machine**. Have your licensed game files and a
verified test build ready. Use a fresh account and disconnect from the
internet. If a step fails, note what happened and move on. Keep keys,
passwords and personal files out of your notes.

Record the build, package type, Linux version, graphics card and driver,
screen resolution and scale. On PC, note Wayland or X11. On Deck, note
the model and SteamOS version. Start in Desktop Mode.

## Minutes 0–4 · Set up

- [ ] Run `bin/cod2-unbound` from the archive, open the AppImage directly
  or start the installed Flatpak.
- [ ] Let Setup find the game or choose the folder containing `main`.
  Finish, quit and reopen. Check that the folder is still selected.
- [ ] On Deck, use **Settings → General → Add to Steam** and follow the
  [shortcut guide](../scripts/linux/README.md#add-to-steam-on-steam-deck).
  Keep Proton off.

## Minutes 4–10 · Play Original 1.3

- [ ] Choose **Original 1.3** on Home. **Launch** should open the game menu.
  Quit the game and check that the launcher returns.
- [ ] Open **Servers → Hosting → New Server**. Choose Original 1.3 and
  a stock map. Continue only if **Who can join** says **This computer**.
  Choose **Start Server**, then **Join**. Check the address starts with
  `127.0.0.1`. If asked for a key, enter your own privately or skip Join.
- [ ] Move, aim, fire and reload. Listen for sound. Try full screen,
  switch away and back, and check the mouse works again. Change brightness
  and restore it. Check the desktop brightness stays the same.
  Quit the game and choose **Stop Server**.

## Minutes 10–16 · Play CoD2x

- [ ] On Deck, open the shortcut in Gaming Mode. Check the buttons fit.
  Focus a text field and try **Steam + X**. Use a gamepad layout if the
  sticks move the mouse instead of your player.
- [ ] Repeat Launch, hosting and Join with **CoD2x** selected for both
  game and server. Try the controls, sound and brightness. Note pauses
  or uneven movement. Quit the game and stop the server.

## Minutes 16–20 · Record the result

- [ ] Reopen the launcher. Check your settings survived, the server stopped
  and the desktop looks normal. On Deck, return to Steam.
- [ ] For each edition, mark Launch, Join, controls, sound, brightness
  and quitting **worked**, **failed** or **skipped**. Include the first
  failed step and any error text with private details removed.

The [full checklist](linux.md#check-the-packages) covers more packages,
controllers, voice and both Deck modes.
