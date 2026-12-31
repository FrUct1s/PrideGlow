<p align="center">
  <img src="images/icon.png" width="128" alt="A dark heart with a glowing rainbow edge">
</p>

<h1 align="center"><img src="images/title.svg" height="44" alt="Pride Glow"></h1>

<p align="center">
  <img src="https://img.shields.io/badge/for-Windows_11-1f6feb" alt="for: Windows 11">
  <img src="https://img.shields.io/badge/mod_for-Windhawk-d73a49" alt="mod for: Windhawk">
  <a href="https://github.com/FrUct1s/PrideGlow/releases"><img src="https://img.shields.io/github/downloads/FrUct1s/PrideGlow/total?label=downloads&color=2ea44f" alt="Number of downloads"></a>
  <a href="https://discord.com/users/73709835916414976"><img src="https://img.shields.io/badge/Discord-fruct1s-5865F2?logo=discord&logoColor=white" alt="Discord: fruct1s"></a>
</p>

<p align="center"><img src="images/rainbow-line.svg" width="100%" height="4" alt=""></p>

A **[Windhawk](https://windhawk.net)** mod for Windows 11. It puts a **rainbow glow** around the active window, a **dull rainbow border** around the others, and turns **minimize, maximize and close** into rainbow lines. In File Explorer, **selected lines** get a rainbow background.

> [!NOTE]
> **AI ([Pair](https://ai-declaration.md/)):** **[FrUct1s](https://github.com/FrUct1s)** and Claude create the code together. Images/Icons are generated.

<p align="center">
  <img src="images/overview.png" alt="The active window with a bright rainbow glow, and another window behind it with a thin, dull rainbow border">
</p>

## Window buttons

<p align="center">
  <img src="images/buttons.png" alt="Minimize, maximize and close on dark, light and colored title bars, without the mod and with it">
</p>

The mod looks at a picture of each window to find its buttons, and draws exactly over them. So they also fit in programs that put them somewhere else, such as Discord. Buttons that look different, such as the small cross of tool windows, keep their look.

## File Explorer

<p align="center">
  <img src="images/explorer.png" alt="A list of files in File Explorer. The selected line has a rainbow background and border.">
</p>

Selected lines get a dull rainbow behind them, so the text stays easy to read. The line under the mouse gets a weaker one.

## How it works

- **Windows:** this part runs in a `windhawk.exe` process of its own. It lays click-through windows over the others and **loads nothing into other programs**.
- **File Explorer:** only the part for selected lines loads into Explorer.
- **Full screen games:** while one is in front, the colors stand still and the mod doesn't look for buttons. A window that you open meanwhile gets its rainbow buttons once you leave the game.

## Settings

In Windhawk, open **Pride Glow** and its **Settings** tab.

- **Glow around the active window:** on (default) or off
- **Dull border around the other windows:** on (default) or off
- **Rainbow minimize, maximize and close buttons:** on (default) or off
- **Line on the taskbar:** on or off (default)
- **Moving colors:** on or off (default)
- **File Explorer:** the rainbow behind selected lines on (default) or off, how strong the background and the border are, and whether the line under the mouse gets it too

## Install

You need **[Windhawk](https://windhawk.net)**. Pride Glow is not in Windhawk's own list of mods, so it doesn't update by itself.

**Compiled:**

1. Download **PrideGlow.zip** from the **[latest release](https://github.com/FrUct1s/PrideGlow/releases/latest)** and unpack it.
2. Double-click **Install.cmd** and allow it to make changes. It needs administrator rights, because Windhawk keeps its mods in a protected folder.

**Or compile it yourself in Windhawk:**

1. In Windhawk, choose **Create a new mod**.
2. Replace the whole text with the one of **[pride-glow.wh.cpp](pride-glow.wh.cpp)** and press **Compile Mod**.

To remove it, open the mod in Windhawk and remove it there.

> [!TIP]
> Tested on Windows 11 build 26300 with Windhawk 1.7.3 and 100% display scaling. If something looks wrong, turn the mod off in Windhawk, and everything is as before.

## License

**[MIT](LICENSE)**. The part that starts the mod in a process of its own comes from **[Windhawk's wiki](https://github.com/ramensoftware/windhawk/wiki/Mods-as-tools:-Running-mods-in-a-dedicated-process)**. This project is not affiliated with Windhawk or Microsoft.

---

Source on GitHub: **[FrUct1s/PrideGlow](https://github.com/FrUct1s/PrideGlow)** · More from me: **[FrUct1s](https://github.com/FrUct1s)**
