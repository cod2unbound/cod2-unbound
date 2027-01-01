# A 30-minute campaign playtest on Mac

Use the [campaign window](README.md#campaign-window) with the installed
game data and shaders. Have two private test profiles ready in separate
output folders. Use a copy of a completed campaign for Mission Select
and a copy saved just before the victory film for Resume Game. Each
profile's `campaign-local` folder goes inside its own `window-profile`.
Keep the originals. Starting a mission changes the active save.

Start the clock at the main menu. Move on at the times below even if
you die. For a problem, note the mission, difficulty, last objective,
where you were looking and the last key you pressed. A picture before
and after a bad turn or a missing prompt helps.

| Minutes | What to play | What to look for |
| --- | --- | --- |
| 0–6 | Choose **Red Army Training** on Hardened. Follow the recruits. Pick up both weapons with E, aim with the right mouse button, fire, reload with R and switch with the wheel. Go through the obstacles. | Do the hands, ammo count and impacts agree? Can you hear or read the next order? Check the view when you go prone with Z, stand up and climb. |
| 6–10 | Choose **Crusader Charge** on Veteran. Keep up with the tanks. Turn the hull while tracking a target to the side. Fire, wait for the gun to reload and cross a ridge. | Does the sight stay on target? Watch the tracks on the slope, friendly tanks crossing the sight, recoil and the compass when the column turns. |
| 10–19 | Choose **Defending the Pointe** on Veteran. Check Tab, use the mounted gun with E and leave it with E. Stay low behind the bank. Throw smoke with Q, let it spread and move with the squad. Reload in cover. | Watch for a soldier blocking the exit, a grenade leaving a hand early or aimed fire following you through smoke. After a hit, break sight and wait for the red view to clear. If you die, resume and check the weapon, ammunition, squad and objective. |
| 19–29 | Open the second test profile and choose **Resume Game**. Let the victory film and the entire credits sequence play without input. | Watch the truck give way to the climb, then the barn, surrender, mortar and final flyover. Note any frozen camera, floating soldier, abrupt cut or missing title. Wait through the black background and text for the menu. |
| 29–30 | Check **Resume Game** and **Mission Select** immediately. Visit the first and last chapters. Open the last mission's difficulty choices and back out with Esc. | Resume should be disabled. All ten chapters and 27 playable missions should be available. Check that the last mission can be selected and that backing out leaves the campaign complete. |

The Credits button on the main menu leaves an active campaign intact.
Use Resume Game for the ending check. Record a section as untested if
you run out of time before reaching it.

## Separate difficulty checks

Start each comparison at the mission opening with a fresh private
profile. For the [test player](README.md), use `--skill 1` for Regular,
`--skill 2` for Hardened and `--skill 3` for Veteran. Keep the seed,
build and drawing mode fixed. Leave damage and squad protection at
their defaults. When continuing a save, check the verified tick and
use the difficulty in the save. Record the input at each continuation.

Check the event in each row separately from the mission exit. A script
can take a branch even if the player dies later. Conversely, a player
who downs every plane in Matmata never tests bomb damage. For values
hidden from the player, check the executed lines in the installed PC
map script. Count lines at LF characters. Record the first tick and
the number of times each branch ran. An outcome alone cannot tell you
which path, timer or random limit the script used.

| Map and GSC lines | What to compare on Regular and Hardened |
| --- | --- |
| `decoytrenches` 115–127 | The MP40 spawner with flags 769 is removed on Regular and kept on Hardened. |
| `downtown_assault` 748–767, 1508–1516 | Follow the first tank if it retreats. At the last tank both skills skip the hunters and use the ordinary route. Veteran enables the hunters and selects the harder route. |
| `downtown_sniper` 111–131 | Time the third assault group relative to the first two. It joins after the first timer on Regular and immediately on Hardened. |
| `duhoc_assault` 5925–5935 | Cross the smoke hint area. Both skills can play the cue. Only Regular starts the extra attempt to deploy smoke. |
| `hill400_defend` 184–241, 309, 1219–1248, 3202–3219 | Count five mortar teams on Regular and seven on Hardened. Look for save requests after each team on Regular and every second team on Hardened. Check rifle accuracy for smoke squads during the first barrage (0.35 or 0.4). |
| `libya` 733–751, 1567–1593 | Check the nearby friend factor (1.5 or 0.7) and fraction of vulnerable Panzer IIs (half or none). |
| `matmata` 1384–1416 | Let a plane reach the bomb zone. The script requests 50 damage for each of the first three hits on both skills. Veteran requests more than the player's health on the first hit. Check the shield separately. |
| `newvillers` 1816–1819 | Check the group reserved for higher difficulties. Regular deletes it and Hardened keeps it. |
| `rhine` 1172–1188 | Follow the override into `_mg42` 872–902. Regular selects Hardened gun settings and Hardened selects Veteran settings. |
| `silotown_assault` 295–317, 422–424, 603–610, 1071–1119 | Compare crawl save delays of 45 and 75 seconds. Reach the silo with less than half the sniper ammunition or without a sniper rifle. Regular adds a pickup objective. Hardened places a rifle in the silo without that objective. |
| `tankhunt` 59–69, 119–126, 1841–1854 | Check one or two roadblock soldiers. The tank's random limit is 4 or 2. Hardened reports `hard`, so the test for `difficult` leaves the default intact. |
| `toujane` 59–88 | The hint option defaults to off. Check the gate before attributing a warning count to difficulty. The limits of five and three apply only when enabled. |
| `toujane_ride` 61–78, 553–556 | Tank and car start at 5000 each on Regular, 6000 and 3000 on Hardened. Both use the shorter ambush delay range. |
| `trainyard` 1215–1220, 1484–1489, 1777–1782 | Check a follower limit of two or one, then a minimum fuse of 5.5 or 4 seconds. Both skills select three attackers. |

For Hill 400, separate a save request from a completed checkpoint.
An unsafe position can delay the write. For Libya, check the player's
vehicle separately from the enemies. In `_vehicledrive` 126–146 and
197–214 the base health before any buffer is 2500 or 2000, and the
recovery settings are 50 after 2700 ms or 30 after 3700 ms. See
[combat checks](navigation.md) for the infantry damage and recovery
rules.
