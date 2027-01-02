<p align="center">
  <img src="images/icon.png" width="128" alt="A dark heart with a glowing rainbow edge">
</p>

<p align="center"><img src="images/title.svg" height="44" alt="Pride Glow"></p>

<p align="center">
  <img src="https://img.shields.io/badge/for-Windows_11-1f6feb" alt="for: Windows 11">
  <img src="https://img.shields.io/badge/mod_for-Windhawk-d73a49" alt="mod for: Windhawk">
  <a href="https://github.com/FrUct1s/PrideGlow/releases"><img src="https://img.shields.io/github/downloads/FrUct1s/PrideGlow/total?label=downloads&color=2ea44f" alt="Number of downloads"></a>
  <a href="https://discord.com/users/73709835916414976"><img src="https://img.shields.io/badge/Discord-fruct1s-5865F2?logo=discord&logoColor=white" alt="Discord: fruct1s"></a>
</p>

<p align="center"><img src="images/rainbow-line.svg" width="100%" height="4" alt=""></p>

A **[Windhawk](https://windhawk.net)** mod for Windows 11. The active window gets a **rainbow glow**, all others a **dull rainbow border**. **Minimize, maximize and close** turn into rainbow lines, and **selected lines** in File Explorer get a rainbow background.

## Install

You need **[Windhawk](https://windhawk.net)** first.

1. Download **PrideGlow.zip** from the **[latest release](https://github.com/FrUct1s/PrideGlow/releases/latest)** and unpack it.
2. Double-click **Install.cmd** and allow it to make changes. It needs administrator rights because Windhawk keeps its mods in a protected folder.

<details markdown="1">
<summary><picture><img src="images/click-to-open.svg" height="24" align="absmiddle" alt="Click to open"></picture> <b>Or compile it yourself</b></summary>

In Windhawk, choose **Create a new mod**, replace the whole text with **[pride-glow.wh.cpp](pride-glow.wh.cpp)** and press **Compile Mod**.

</details>

The mod isn't in Windhawk's own list, so it doesn't update by itself. You can remove it in Windhawk like any other mod.

> [!TIP]
> Tested on Windows 11 build 26300 with Windhawk 1.7.3 and 100% display scaling. If something looks wrong, turn the mod off in Windhawk and everything is back to normal.

> [!NOTE]
> **AI ([Copilot](https://ai-declaration.md/)):** Claude writes most of the code, and **[FrUct1s](https://github.com/FrUct1s)** plans, reviews and tests. Images/Icons are generated.

## What it looks like

<p align="center">
  <img src="images/overview.png" alt="The active window with a bright rainbow glow, and another window behind it with a thin, dull rainbow border">
</p>

### Window buttons

<p align="center">
  <img src="images/buttons.png" alt="Minimize, maximize and close on dark, light and colored title bars, without the mod and with it">
</p>

The mod looks at a picture of each window to find the buttons and draws right over them. That's why it also works in programs like Discord that put them somewhere else. Buttons that look different, like the small cross of tool windows, stay as they are.

### File Explorer

<p align="center">
  <img src="images/explorer.png" alt="A list of files in File Explorer. The selected line has a rainbow background and border.">
</p>

The rainbow behind selected lines is dull, so you can still read the text. The line under the mouse gets a weaker one.

## Settings

In Windhawk, open **Pride Glow** and its **Settings** tab.

<details markdown="1">
<summary><picture><img src="images/click-to-open.svg" height="24" align="absmiddle" alt="Click to open"></picture> <b>All settings</b></summary>

- **On by default:** the glow around the active window, the dull border around the others, the rainbow buttons and the rainbow in File Explorer
- **Off by default:** a line on the taskbar and moving colors
- **File Explorer:** you can also change how strong the background and the border are, and if the line under the mouse gets it too

</details>

## Good to know

<details markdown="1">
<summary><picture><img src="images/click-to-open.svg" height="24" align="absmiddle" alt="Click to open"></picture> <b>Other programs and full screen games</b></summary>

- **Other programs:** the glow and the buttons are click-through windows on top of the others. They run in their own `windhawk.exe` process, so **nothing gets loaded into your programs**. Only the part for selected lines loads into File Explorer.
- **Full screen games:** while you play, the colors stand still and the mod doesn't look for buttons. If you open a window during the game, it gets its rainbow buttons once you leave the game.

</details>

## License

**[MIT](LICENSE)**. The part that starts the mod in a process of its own comes from **[Windhawk's wiki](https://github.com/ramensoftware/windhawk/wiki/Mods-as-tools:-Running-mods-in-a-dedicated-process)**. This project is not affiliated with Windhawk or Microsoft.

---

Source on GitHub: **[FrUct1s/PrideGlow](https://github.com/FrUct1s/PrideGlow)** · More from me: **[FrUct1s](https://github.com/FrUct1s)**
