# Little Vice Tweaks

**English** · [简体中文](docs/README.zh-CN.md)

Little Vice Tweaks is a collection of small quality-of-life improvements for GTA VI single-player.

## Features at a glance

| Feature                     | What it does                                                                                 |
| --------------------------- | -------------------------------------------------------------------------------------------- |
| Extra lighting (beta)       | Lights up the road ahead and both shoulders at night. Choose from 10 levels. Off by default. |
| Quick meditation            | Hold **E** for one second to finish meditation with the usual ending animation and rewards.  |
| Request a ride from the map | Set a waypoint and hold **T** for one second to request a RydeMe ride.                       |
| Home mirror salons          | Browse all 18 salons from your mirror at home, or show only the ones you’ve visited.         |
| Group tagging               | Tag or untag an outpost enemy with binoculars to tag or untag the rest of that outpost.      |
| Display case linking (Experimental) | On by default. Smash one case to break other detected cases in the same store in sequence. |
| Jewelry pickup (Experimental) | Off by default. Pick up one case at a time or fill the current bag from broken cases in the same shop. |

## Installation

Tested on Windows x64 with GTA VI Xbox Series build 1.0.2.1, [Vodka](https://github.com/skuza-oss/vodka), and [ViceHook](https://github.com/0x000NULL/vicehook) or [VISE](https://github.com/letilav0/VISE).

Display case linking and jewelry pickup have been tested in-game with Vodka and VISE 0.7.1. Both features remain experimental.

1. Enable native mod loading with [ViceHook](https://github.com/0x000NULL/vicehook/blob/main/docs/INSTALL.md) or [VISE](https://github.com/letilav0/VISE). For VISE, enable the overlay in `vise.ini`.
2. Download the ZIP from this repository’s Releases and extract `LittleViceTweaks.asi` into ViceHook’s `mods` folder or VISE’s `plugins` folder.
3. Launch the game and press **Ctrl + 8** to open settings.

## Feature details

<details>
<summary><strong>Extra lighting (beta)</strong></summary>

Go to **Vehicle Lights → Extra lighting (beta)** and choose a level from **1 to 10**. Higher levels light up more of the road and make it brighter. Set it to **0** to turn it off.

Extra lighting works from **19:00 to 06:00** in game. While you’re in the driver’s seat, switch on your low or high beams to activate it. It switches off when you turn off the headlights or leave the driver’s seat.

![Extra lighting illuminating the road and both shoulders at night](docs/screen/light.png)

If the light flickers, try opening and closing the radio wheel without changing stations. If it still flickers, turn off extra lighting.

</details>

<details>
<summary><strong>Quick meditation</strong></summary>

At a meditation spot, wait for **Quick Finish** to appear in the lower right. Hold the button below for **one second**, or press **Ctrl + 0** to finish immediately.

| Keyboard | Xbox  | PlayStation |
| -------- | ----- | ----------- |
| **E**    | **X** | **□**       |

The game plays the usual ending animation and grants your rewards.

</details>

<details>
<summary><strong>Request a ride from the map</strong></summary>

Set a waypoint on the map and hold the button below for **one second**. The map closes automatically and RydeMe sends a standard car. You can leave your phone in your pocket.

| Keyboard | Xbox  | PlayStation |
| -------- | ----- | ----------- |
| **T**    | **Y** | **△**       |

If a driver is already on the way, requesting another ride cancels the previous booking and uses your current waypoint for the new one.

Map requests are on by default. To turn them off, go to **RydeMe → Enable map rides**.

</details>

<details>
<summary><strong>Home mirror salons</strong></summary>

Use the mirror at home as Lucia or Jason. Choose a salon below the usual styling options to browse its inventory. You pay the price shown in the game. When you return to the main mirror menu, the salon you just browsed stays selected.

<img src="docs/screen/mirror.png" width="360" alt="Lucia’s mirror menu with salons listed below Hair and Makeup">

Go to **General → Salon access** to choose which salons appear in the mirror.

| Mode                 | Salons shown in the mirror                                                                                                           |
| -------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| All salons (default) | All 18 salons, sorted by name. Visits in this mode leave your visit history unchanged.                                               |
| Visited only         | Salons you’ve visited in this mode, in the order you first visited them. Until your first visit, only the usual home options appear. |

With **Visited only** enabled, visit a salon and open its service menu. You don’t need to buy anything. Once you see the unlock notification, the salon will appear the next time you use your mirror.

Both characters and all saves share one visit history. Earlier visits don’t count. Switching modes preserves your list.

Available items and categories still depend on the character, salon and story progress.

</details>

<details>
<summary><strong>Group tagging</strong></summary>

At an outpost, tag an enemy with your binoculars. Other members of the same outpost within about 150 meters are tagged as well. Tag the enemy again to untag them, and those enemies are untagged too.

The game changes only the enemy you’re looking at; this mod applies the same tag or untag action to the rest of the outpost. It only affects outpost enemies that share the target’s owner, mission, script and relation group, so nearby wild enemies, dead enemies, the player and NPCs from other groups are left alone.

Group tagging is on by default. To turn it off, go to **Group tagging → Enable group tagging**.

</details>

<details>
<summary><strong>Display case linking (Experimental)</strong></summary>

Smash any display case in a jewelry store with the normal interaction prompt, and the other cases in the same store break one by one at a steady interval. They switch to the normal loot prompt, so you can collect the jewelry as usual.

Only cases that belong to the same store are linked. Cases in other stores or other groups, and cases that are already broken, are left alone.

If the mod fails to detect a case when linking starts, it may skip that case. You can still smash it manually.

Display case linking is on by default. Go to **Case linking (Experimental) → Enable case linking** to turn it off, or **Break interval** to change the delay between cases from 50 to 1000 ms (default 100 ms).

</details>

<details>
<summary><strong>Jewelry pickup (Experimental)</strong></summary>

Set **Jewelry pickup (Experimental) → Pickup mode** before breaking the glass. The game assigns groups when each case breaks.

- **Off** (default) keeps the game's original groups.
- **One case** collects from the case you interact with.
- **Fill bag** also takes jewelry from other broken cases in the same shop. It favors whole cases and uses the remaining space in one carried bag per pickup. Interact again for the next bag.

If bag space is unknown or both bags appear full, only the primary item goes through the game’s pickup check. Capacity estimates use the game's standard bag and item sizes. Mods that change those sizes may give different results.

</details>

Quick meditation and map ride requests use Xbox button prompts. On a PlayStation controller, press **□** for **X** and **△** for **Y**.

<details>
<summary><strong>Building from source and credits</strong></summary>

Install Visual Studio 2022 with the **Desktop development with C++** workload. Run this command from the repository root.

```powershell
pwsh -NoProfile -File ./build.ps1 -Test -Package
```

The build writes `LittleViceTweaks-v1.3.2.zip` to `dist/`.

- [ViceHook](https://github.com/0x000NULL/vicehook) provides plugin loading, input and drawing APIs.
- Vehicle and lighting native IDs come from [ScriptHook VI NativeDB](https://github.com/modpapi/scripthook-vi) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)), as referenced by the [ViceHook SDK](https://github.com/0x000NULL/vicehook/blob/v0.20.0/sdk/inc/natives.h). Little Vice Tweaks calls these natives through the C ABI.
- [SixNG](https://github.com/holdmysocks/SixNG) helped verify game scripts during development.

</details>
