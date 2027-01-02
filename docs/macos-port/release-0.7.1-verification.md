# What we checked for 0.7.1

These checks cover the changes since 0.7.0. They ran while the changes were
being made, before the final packages were built.

## Game and launcher

- On an Apple silicon Mac we checked the Picture effects switch with mixed
  settings, locked settings and Undo. In a Windows 11 guest we changed the
  three effects together twice and checked History. We also checked the
  switch on a virtual Linux display and in the browser.
- We paused local map downloads on Mac, Windows, Linux and in the browser.
  The byte count stayed in place while the game waited. We compared the
  finished files with the files on the server. Separate tests covered the
  percentage and time left for files close to 2 GB.
- We sent long translated messages in local matches and checked the end of
  the text. Tests also checked where the game cuts off a multibyte character.
- We checked Game Data on Windows and Linux with local files. The Windows
  checks ran x64 programs in a Windows 11 Arm guest. The Linux checks ran
  in a container.

## Setup

- We used two CD images in turn at the same drive letter on Windows and
  checked 16 file hashes. We also tested changing disc folders on Mac and
  Linux, and checked the bottom of Setup at different window sizes.
- On Mac we tried a renamed Steam folder in a test Wine installation.
  On Windows we checked the help link in the launcher build and opened
  the checklist separately.

## Browser

- We tested both editions with a phone-sized browser window on Mac and
  checked the visible area in the Safari simulator. We turned the view
  sideways and back. These runs did not use a physical phone.
- We compared all 65,536 entries in the brightness table and checked
  6,144 displayed samples in each of two browsers.
- We tried choosing a folder again after an interrupted copy, cancelling
  the picker, leaving the hosting controls and editing a loadout in two tabs.

## Limits

A disc image cannot test a physical drive or a scratched disc. The Linux
container does not test a desktop folder portal, a graphics driver on a
particular graphics card or an installed system. The Windows guest does
not cover physical Windows 10 hardware. Local connections do not test a
public server or a download from a public mirror.
