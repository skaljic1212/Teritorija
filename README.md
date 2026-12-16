# Teritorija

Teritorija is a 2D real-time strategy game where you conquer the map of Bosnia and Herzegovina. You play against
20 AI nations, named after Bosnian cities, and 60 tribes, named after municipalities.

It was made as a project for the Artificial Intelligence course at ETF Sarajevo. It is written in C++17 and uses
only the [natID](https://github.com/idzafic) framework (natGUI, plus dataProvider/SQLite for the leaderboard).

## Features
- A map of Bosnia drawn from the real border, with the real lakes
- Choose where you start, then expand and attack, sending 10/25/50/75% of your army
- Capture speed depends on the troop ratio, and attacking armies lose troops while they fight
- Buildings: City, Factory and Shield (with a shield, the enemy needs twice as many troops)
- Cities raise the troop limit and income, factories raise income; captured ones work for you
- Right-click a nation for a round menu: info, attack or offer an alliance; bots can ask you for an alliance too
- The window edge blinks red when a nation attacks you
- Three difficulty levels: Easy, Normal and Hard
- A leaderboard (SQLite), the interface in English (default) and Bosnian, switched on the start screen, and a built-in "How to play" manual

## AI
- A utility-based agent (perceive, decide, act) with a goal tree: Defend > Attack/Expand > Build > Wait
- **A\*** and **BFS** over a graph of map regions, used for routes and reinforcements (both are compared in the F1 debug view)
- **Monte Carlo** simulation of battles to estimate the chance of success and the expected losses
- Three personalities (aggressive, economic, cautious) and a softmax choice between actions
- Alliance decisions from a utility score (strength, threats, land share, broken alliances)
- Human-like reaction times: bots decide about once a second and need a moment to buy

## Build
You need Xcode (macOS), CMake and the natID SDK in `~/natID.SDK`.

```bash
cmake -S . -B ~/natID.RAMDisk/Out/Teritorija_xcode -G Xcode
cmake --build ~/natID.RAMDisk/Out/Teritorija_xcode --config Release
open ~/natID.RAMDisk/Out/Teritorija/Release/teritorija.app --args -devResPath=$PWD/app
~/natID.RAMDisk/Out/Teritorija/Release/core_tests            # tests
~/natID.RAMDisk/Out/Teritorija/Release/core_tests difficulty # compare Easy / Normal / Hard
```

## Project layout
- `core/` – game rules, map and AI (plain C++, no GUI)
- `app/` – natGUI application and resources (translations in `app/res/tr/`)
- `tests/` – console tests for `core`

## Controls
Mouse wheel / pinch: zoom · hold left click: move the map · click: attack or expand · right click: nation menu · 1/2/3: City/Factory/Shield ·
Esc: game menu · S: speed · C: cancel all attacks · F1: AI debug

## Credits
The border of Bosnia and Herzegovina comes from [geoBoundaries](https://www.geoboundaries.org) (gbOpen ADM0, CC BY 4.0).
