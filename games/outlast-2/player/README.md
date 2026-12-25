# Outlast 2 co-op: how to install and play

**Early test version.** It has been tested automatically with two to four copies on one PC, and played once by two people. More than
four players have not been tried yet. Expect problems, and tell us what happened.

One player hosts and up to 7 friends join, so 8 play at most.

There is no download yet: someone has to build `dinput8.dll` first (last section).

## Before you start

- Every player needs Outlast 2 on Windows from Steam, fully updated. The setup refuses other versions.
- **Your saves:** while the mod is installed, the game saves to files in its own folder and does not use
  Steam cloud. So it starts without your existing progress. The mod does not change or delete that
  progress, and the game should show it again once you remove the mod; we have not confirmed that on a normal
  Steam install, so back up any save you care about. Progress made with the mod does not move to Steam cloud.
- **When you join a friend**, the game keeps those saves apart, in `OLGame\SaveCoop`, so the friend's progress never
  overwrites yours. The host plays on their own save.

## Install (once, every player)

1. Unzip everything into one folder.
2. Double-click `Outlast2-Coop-Setup.bat` and choose **Install**. If Windows says it protected your PC, choose
   **More info**, then **Run anyway**.
3. Not all in the same house? Then everyone also needs the same VPN, for example Radmin VPN or Tailscale. Install it yourselves and
   join the same network. On the same home network you need nothing more.

The setup installs no VPN and changes no firewall or router settings. To remove the mod, run it again and choose
**Remove the mod**.

## Play

Connect the VPN on every PC, then start Outlast 2 from Steam.

**Host:**

1. In the main menu choose **CO-OP**, then **Host a Game**.
2. Check the address. It must be one your friends can reach: the VPN's, or your home network's if you are all in the same
   house. If this PC has more than one, choose **Address** to change to the next.
3. Choose **Start Hosting**, then **Copy Invite**, and paste it to your friends in a chat. Everyone uses the same invite.
4. Start the game on the same page, with **Continue** or **New Game**.

**Friends**, any time after the host chose **Start Hosting**:

1. Copy the invite from the chat.
2. In the main menu choose **CO-OP**, then **Join a Friend**.
3. Choose **Paste Invite**, then **Join**. You are taken to the host as soon as the host is in the game.

Joined a friend, but want to play alone? Choose **CO-OP**, **Stop Co-op** first. Until then the game uses the separate co-op saves
instead of your own.

If the host stops or leaves, the others can play on, but no longer see each other. They are connected again when the
same host starts hosting with the same address and password.

If Windows Firewall asks about the game, tick the network you use and choose **Allow access**. A VPN often counts as a
public network.

Co-op is off again each time the game starts, so choose **CO-OP** every time you want to play together. The address and
password are remembered.

The invite contains your address and password, so send it only to your friends. Do not use a password you use anywhere
else: it is stored as plain text in `outlast2_coop.ini`. It keeps strangers out, but it does not encrypt the game's
traffic, so still use a VPN or a network you trust, and do not forward UDP port 27777 on your router.

## Host controls

While playing, the host can pause the game and choose **CO-OP**:

| Choice | What it does |
|---|---|
| Bring Everyone, Bring a Friend | Puts friends beside the host, also from another chapter or their main menu |
| Go to a Friend | Puts the host beside a friend in the same chapter |
| Checkpoint | Restarts the checkpoint, or loads the one before or after it, for everybody |
| Start Cutscene Now | Starts a cutscene that is waiting for somebody |
| Revive Everyone | Gets everybody up who is down |
| No Damage | Hits and normal falls do nothing. Bottomless falls and deaths in the story still kill |
| Give Supplies | Fills everybody's spare batteries and bandages |

You see only what makes sense at that moment. Friends see the connection there, not the controls. The enemies run on the host's
PC, so they probably stand still while the host has the pause menu open.

## What to expect

- You see each other walk, run, crouch, crawl, fall, climb, swim and use the camcorder. The other players'
  face is only a stand-in, and some moves look simpler than they are.
- **The host leads the story.** Whoever joins is moved to the host's checkpoint, and when anyone
  reaches a new chapter, everybody is taken there too, after a few seconds of loading.
- Doors, story progress and key items are shared. Batteries, bandages and notes are not.
- **Reviving:** if damage would kill you while a friend is up, you go down instead. A friend has 30
  seconds to come, stand beside you and hold use or crouch for 4 seconds. If nobody is left standing, all who are down die.
- Some deaths are final: long falls, drowning, scripted deaths and being killed in an enemy's grip. You also cannot
  be revived if it happened on a ladder or ledge, in a hiding place or while swimming.
- **Enemies** hunt and hit all of you, and you see them in the same places. They cannot grab players who
  joined or play a killing scene on them. Only one kind of enemy has been tested so far.
- **Cutscenes** wait until everybody is within about 6 meters: you see "Waiting for the others". Then they start for all at the same
  time. Chases and falls start for everybody at once, wherever they are, and bring the others along. You do not see each other
  during a cutscene. If you have to press a button in one, each of you does it alone.
- In a few places everybody first has to finish their own walk with Lynn or Jessica. If somebody missed it, the host
  chooses **Bring a Friend**.
- Small scenes that belong to one player, such as pulling a lever, dying or a camera tutorial, play for that player only. Meanwhile
  that player does not see the others.
- Not shared: recordings.

## If you don't see each other

No **CO-OP** in the main menu? The mod is not loaded. Close the game, run the setup and choose **Install** again. If that
does not help, see the antivirus section below.

Otherwise open `outlast2_coop.log` in the game folder, under `Binaries\Win64`, and look at the last `[COOP]` lines:

| Line | What to do |
|---|---|
| `joining`, then nothing | Old or wrong invite, the host has not chosen **Start Hosting** yet, VPN off, or firewall. In Windows' "Allow an app through firewall", allow Outlast2 on the host's PC. |
| `lost the host, retrying` | The host left, or the connection broke. It connects again by itself when the host is back. |
| `the session is full, retrying` | There are 8 players already. You get in when somebody leaves. |
| Somebody is stuck after a cutscene | Not a line in the log: the host pauses, chooses **CO-OP**, then **Bring a Friend**, or **Checkpoint** and **Restart**. |
| `the host has another version of the mod` | You and the host need the same download. Get the newest one, then run the setup and choose **Install** on every PC. |
| `wrong password` | Your password is not the host's. The host copies a new invite, the friend pastes it. |
| `cannot listen` | The host's address changed (is the VPN on?), or another program uses the port. Choose **Host a Game** again, check the address and send a new invite. If that does not help, restart the PC. |
| `outlast2_coop.ini ...` | The settings file is damaged. Close the game, delete `outlast2_coop.ini` in the same folder, and set up co-op in the menu again. |
| no `[COOP]` line | Co-op was not started. Choose **CO-OP** in the main menu again. |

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

Then zip these files from `player`: `dinput8.dll`, `Outlast2-Coop-Setup.bat`, `setup.ps1`, `START-HERE.txt` and `README.md`. Tests on fake game folders:
`powershell -ExecutionPolicy Bypass -File tests\setup_test.ps1 -Dll player\dinput8.dll`
