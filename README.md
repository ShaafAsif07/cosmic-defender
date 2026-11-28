# Cosmic Defender 🚀

A 2D space shooter written in **C++** with the **raylib** graphics library. Fly your starship through five sectors, collect power-ups, and defeat the Mothership boss.

Built as the Programming Fundamentals (PF) mini project at FAST, Fall 2026.

## Features

- **5 levels:** four themed sectors (Starry Night, Crimson Nebula, Toxic Field, Ice Belt) followed by a Boss Zone
- **New enemies as you progress:** asteroids, raiders, fast drones (Level 3+), heavy cruisers (Level 4+), and the Mothership boss
- **Power-ups:** shield recharge and twin spread-shot laser
- **EMP bomb:** clears all small enemies on screen
- **Level-up bonus:** extra score, +20% shield, and +1 EMP charge
- **Top 5 leaderboard** saved to a file using 3-letter pilot initials
- **Graphics drawn entirely in code:** ships, planets, galaxies, explosions, and particle effects
- **Sound effects generated in code:** no audio files needed

## Controls

| Key | Action |
|---|---|
| A / D or ← → | Move the ship |
| SPACE | Fire lasers |
| B | Use EMP bomb |
| P | Pause / resume |
| Q or ESC | Abort mission (back to menu) |

In menus, press **1** to launch, **2** for the briefing, **3** for the leaderboard, and **4** to exit.

## Salvage Drops

- 🟢 **S**: restores 25% shield
- 🔵 **W**: twin spread laser for about 5 seconds

## How to Run

**Easiest:** download `FinalProjectX.exe` from the **Releases** section and double-click it (Windows).

**Build from source:**
1. Install Visual Studio with the **Desktop development with C++** workload.
2. Open `FinalProjectX.sln`.
3. Visual Studio restores raylib automatically from `packages.config` (internet needed the first time).
4. Set the configuration to **Release** and **x64**.
5. Press **Ctrl+F5** to build and run.

## Tech

- Language: C++
- Library: raylib
- IDE: Visual Studio
- Concepts used: functions, arrays, structures, enums, file handling, and game loops

## Team

- [Muhmmad Shaaf Asif - Team Lead]
- [Abisha Khurram]
- [Eykaan Saeed]

