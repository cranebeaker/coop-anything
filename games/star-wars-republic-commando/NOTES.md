# Star Wars: Republic Commando: notes

Working notes for the split-screen remix. Private paths and logs are in `local/`, not here.

## Identity (triage)

- Store: GOG, build id 51174617978515800, English.
- `SWRepublicCommando.exe` SHA-256 `DE95EA1E228DB221CB4479F0239C2C836CAF6E5DFE41E1266655B71A684F8644`.
- `Engine.dll` SHA-256 `F8B3FC9D62414828A1C31D8B5F3B2BCB951F7C0F142FDF2A9846C98D7B5D35A5`, image base `0x10300000`.
- `Core.dll` SHA-256 `4F69FC7AAE44560B692538565E41885E79B4EE4AFE93BC8400FD13BA207C8709`.
- Base mod zip `RepublicCommandoSplitScreen-0.4.14.zip` SHA-256 `C0B6E5BBD94B442364A6EDE5FDA38A7133488C0B40E849123D6637502F2F4F26`
  (`System/SWRCCoop.u`, `System/dinput8.dll`; no readme inside).
- OS: Windows 11.

## Observations (from runs and logs)

- `Pawn` layout in this `Engine.dll`: `Rotation` 0x144, `DesiredRotation` 0x214, `Controller` 0x41c, `AimSpeed`
  0x55c, `MaxAimYaw` 0x598. UObject class pointer at +0x24, UStruct super at +0x30.
- `APawn::UpdateSkeletalAiming` (RVA 0x184480) builds an `FBoneDirector` (rate = `AimSpeed * DeltaTime` at +0x54,
  limit = `MaxAimYaw` in radians at +0x50) and calls `USkeletalMeshInstance::SetBonePlace`.
  `USkeletalMeshInstance::UpdateAnimation` (RVA 0x2001f0) adds `rate * DeltaTime` to an accumulator (+0x68) each tick, and
  `ApplyDirector` slerps toward the target by accumulator / angle. Net turn per frame: `AimSpeed * dt^2` radians.
- The game's own player `AimSpeed` is 200 and `MaxAimYaw` 80 (logged).
- Before the fix: view pitch went from 90 to 0 degrees while the gun bone went from 5 to 9 degrees over 90 frames
  at 3 to 6 ms per frame.
- Fresh DC-17 bolts appear 127 to 131 units in front of the eye with zero speed; their glow is 150 long, centred.
- Player 2's real bolt is created after the manager's `Tick` and was drawn on Player 1's half for one frame.
  Hiding it in an `Interaction.PreRender` on Player 1's viewport removed it; the log shows the hook runs
  ("fresh-hide").
- Night vision (`VisionNight`, `FlashlightOn`) lights `PlayerController.PlayerSpotLight` (offset 0x498): a
  `DynamicLight` at the eye, radius 4000, brightness ramped to 200, `bLightPriorityOverride` true. The original mod's
  `dinput8.dll` sets Boss's light to `LightType` 0 and brightness 0 while Player 2's half is drawn, then restores it.
- With a helmet light on, static meshes (the torpedo-tube pipes on `RAS_01A`) drew black in Player 2's half while the
  BSP around them was lit; a gamma-lifted video frame showed only film grain inside them. Clearing
  `bLightPriorityOverride` on both lights in split screen made them draw lit (owner's video and play).
- Not the cause, each tried and checked in play: hiding the HUD flashlight projector (it never had a texture), setting
  `VisionMode.MotionBlur` to 0, swapping Player 2's night vision for a plain mode, and turning off body shadows (the
  player bodies have none).
- Copied bolts sat exactly on the line from the barrel (0 units sideways and up) on every logged frame.

## Derived

- The aim lag depends on frame rate: at 30 fps the same code turns ~12 degrees per frame, so the stock game looked
  fine at the frame rates it was made for.

## Unknown

- The public URL of the original split-screen mod and its license.
- Whether the same `AimSpeed * dt^2` behaviour exists in other UE2 games (not checked).
- How the split screen behaves after the first level.

## Log

- 2026-12-05: aim-lag cause found and patched in `DeltaPads.dll`; shot-start comparison per player; second-bolt fix
  with `PreRender`; debug logging removed for the 1.0.27 build. All confirmed by the owner in play, not by a script.
- 2026-12-05: black meshes in night vision on `RAS_01A`, fixed by clearing the helmet lights' priority override in
  split screen (1.0.34), confirmed by the owner in play.
