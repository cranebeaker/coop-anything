# Outlast 2 co-op: how to install and play

**Early test version.** Only automatic tests with two copies on one PC have been run. Two PCs, and play over the internet,
have not been tried yet. Expect problems, and tell us what happened.

There is no download yet: someone has to build `dinput8.dll` first (last section).

## Before you start

- Both players need Outlast 2 on Windows from Steam, fully updated. The setup refuses other versions.
- **Your saves:** while the mod is installed, the game saves to files in its own folder and does not use
  Steam cloud. So it starts without your existing progress. The mod does not change or delete that
  progress, and the game should show it again once you remove the mod; we have not confirmed that on a normal
  Steam install, so back up any save you care about. Progress made with the mod does not move to Steam cloud.
- **When you join a friend**, the game keeps those saves apart, in `OLGame\SaveCoop`, so the friend's progress never
  overwrites yours. The host plays on their own save.

## Install

1. Unzip everything into one folder.
2. Double-click `Outlast2-Coop-Setup.bat`. If Windows says it protected your PC, choose **More info**,
   then **Run anyway**.
3. One player chooses **Host**, the other **Join**. The host's setup shows the address to give the friend.
4. Start Outlast 2 from Steam. If Windows Firewall asks about it, tick the network you use and
   choose **Allow access**. A VPN often counts as a public network.
5. The host loads a game first, then the friend. The other player appears once both are in the level.

To switch between host and join, or when an address changes, run the setup again. To remove the mod, run it
and choose **Remove the mod**.

## Playing over the internet

On the same home network you need nothing more. Otherwise both players need to be on the same VPN, for
example Tailscale or Radmin VPN. Pick one, install it yourselves, connect both PCs, then run the setup and
choose the VPN's address. The setup installs no VPN and changes no firewall or router settings.

The host can choose a password in the setup. Pick a long one that you use nowhere else: it is stored
as plain text in `outlast2_coop.ini`. It keeps strangers out, but it does not encrypt the game's traffic, so
still use a VPN or a network you trust, and do not forward UDP port 27777 on your router.

## What to expect

- You see each other walk, run, crouch, crawl, fall, climb, swim and use the camcorder. The other player's
  face is only a stand-in, and some moves look simpler than they are.
- **The host leads the story.** Whoever joins is moved to the host's checkpoint, and when one of you
  reaches a new chapter, the other is taken there too, after a few seconds of loading.
- Doors, story progress and key items are shared. Batteries, bandages and notes are not.
- **Reviving:** if damage would kill you while your friend is up, you go down instead. Your friend has 30
  seconds to stand beside you and hold use or crouch for 4 seconds. If you are both down, you both die.
- Some deaths are final: long falls, drowning, scripted deaths and being killed in an enemy's grip. You also cannot
  be revived if it happened on a ladder or ledge, in a hiding place or while swimming.
- **Enemies** hunt and hit both of you, and you see them in the same places. They cannot grab the player who
  joined or play a killing scene on them. Only one kind of enemy has been tested so far.
- Not shared yet: cutscenes and recordings.

## If you don't see each other

Open `outlast2_coop.log` in the game folder, under `Binaries\Win64`, and look at the last `[COOP]` lines:

| Line | What to do |
|---|---|
| `joining`, then nothing | Wrong address, host not in the game yet, VPN off, or firewall. In Windows' "Allow an app through firewall", allow Outlast2 on the host's PC. |
| `the host has another version of the mod` | You and the host need the same download. Get the newest one, then run the setup on both PCs. |
| `wrong password` | The password is not the same on both PCs. Run the setup again. |
| `cannot listen` | The host's address changed, or another program uses the port. Run the setup again. |
| `outlast2_coop.ini ...` | The settings file is damaged. Run the setup again. |
| no `[COOP]` line | The mod has no settings, or no level has loaded. Run the setup again. |

If the game does not start at all with the mod installed, look for `ERROR` in that log, then remove the mod.

## If your antivirus blocks the mod

Windows Defender has flagged `dinput8.dll` as `Trojan:Win32/Bearfoos.A!ml`. The `!ml` means a guess by its machine learning,
not a known virus: the file is unsigned and changes how the game runs, which is also what some malware does. Do not
turn your antivirus off. Use only a file you built yourself or got from someone you trust; the source is all here. You
can send the file to Microsoft as a false alarm at https://www.microsoft.com/wdsi/filesubmission.

## Building the download

From `games/outlast-2`, with the Visual Studio C++ build tools installed:

```
set OUT_DIR=%CD%\player
src\build.bat
```

Then zip the four files in `player`. Tests on fake game folders:
`powershell -ExecutionPolicy Bypass -File tests\setup_test.ps1 -Dll player\dinput8.dll`
