# Writing a Bazaar plugin

This guide shows you how to write a plugin for Bazaar: building the example plugin, turning it into your own, changing how the game plays, and sharing the result wherever you share your files.

It assumes you can program, but not that you know C++. The first time a piece of C++ notation appears, the guide says what it means, and the [notation table](#c-notation-used-in-this-guide) at the end lists all of it. The [Advanced](#advanced) part can wait until you need it.

## The big picture

Civilization V's rules live in its core DLL, `CvGameCore_Expansion2.dll`, written in C++. This guide calls it **the game's code**. Its classes are named after what they handle, such as `CvPlayer`, `CvCity` and `CvUnit`. `CvPlayer::GetScore` (the `GetScore` method of the `CvPlayer` class) works out a player's score.

A mod can replace the core DLL, but the game uses only one, so normally two DLL mods cannot be combined. **Bazaar** (the Bazaar 0.6 - Multi-DLL Mod Loader, in the Mods menu) is a replacement core DLL that also loads other DLLs, called **plugins**, so several of them can change the game at the same time.

A **plugin** is a DLL you write in C++. It ships inside an ordinary mod: a folder holding your DLL and a `.modinfo` file that describes the mod. The build makes that folder from the template's `.civ5proj` project file. The player turns your mod on in the Mods menu, and Bazaar loads the DLL inside it.

```
Civilization V
  └─ Bazaar, in place of the game's core DLL
       ├─ your plugin's DLL      (inside your mod)
       ├─ another plugin's DLL   (inside its mod)
       └─ ...
```

- A plugin can **hook** one of the game's functions: have Bazaar call a function of yours, a **hook**, before it, after it, or instead of it.
- A plugin can be called at certain moments through Bazaar's **hand-placed hooks**: fixed spots inside the game's code, such as the one where a notification is added.
- A plugin can add functions that Lua code can call.
- A plugin can keep data in the player's saved games, including values of its own on players, cities, units and plots.
- A plugin can publish functions for other plugins to call, and call theirs.
- A plugin can call the game's own functions, and read and change its public data.

For example, to make every player's score count double, you add an after-hook to `CvPlayer::GetScore` that doubles the score it returns. The [full example](#example-double-every-players-score) is further down.

## What you need

- **Civilization V with Brave New World**, and the **Bazaar** mod with its companion mod, **Bazaar - VMC Bootstrap (required)**. You install both by hand, from their packages in the newest 0.6 release that has them on Bazaar's [Releases page](https://github.com/spradlin-dev-bazaar/civ5-bazaar/releases), in the MODS folder.
- **Visual C++ 2008 Express Edition with SP1.** A plugin must be built with the same compiler and settings as Bazaar: the two pass game objects, strings and lists back and forth, and a DLL built any other way may lay them out differently, read them wrongly and crash the game. Microsoft no longer offers it, but the Internet Archive keeps the [Visual Studio 2008 Express Editions with SP1 disc image](https://archive.org/details/vs-2008-express-w-sp-1). Open the ISO in File Explorer (Windows mounts it as a drive), start its setup, and choose **Visual C++ 2008 Express Edition**; none of the optional extras it offers are needed. It installs the Windows SDK headers and libraries the build uses along with it.
- **The Sid Meier's Civilization V SDK**, from Steam, for ModBuddy, which packages mods. The template's build script uses ModBuddy's build steps to make the mod, and you don't open ModBuddy yourself.
- **The Microsoft Visual Studio 2010 Shell (Isolated) Redistributable**, which ModBuddy runs in. The Civilization V SDK's launcher will not start ModBuddy without it. Microsoft no longer offers it either, but the Internet Archive kept [Microsoft's original installer, `VSIsoShell.exe`](https://web.archive.org/web/20201112013416/http://download.microsoft.com/download/1/9/3/1939AD78-F8E8-4336-83F3-E2470F422C62/VSIsoShell.exe); its digital signature is Microsoft's.
- **ModBuddy started once**, from the Civilization V SDK, before your first build. Its updater copies the build steps `build.cmd` uses into `C:\Program Files (x86)\MSBuild\Firaxis\ModBuddy`.
- **The Bazaar SDK**, the folder that holds this guide.
- **Python 3.11 or newer**, from [python.org](https://www.python.org/downloads/windows/), only to try or check your plugin in the game with `play.cmd` and `check.cmd` (see [Checking your plugin in the game](#checking-your-plugin-in-the-game)).

### What is in the Bazaar SDK

| In the SDK | What it is |
|---|---|
| `plugin-template\` | A small working plugin to start from, along with a `build.cmd` script, which builds and checks the plugin, `play.cmd`, which starts the game with the plugin loaded so that you can test it, and `check.cmd`, which runs automated tests against your plugin in the game. |
| `include\CivHooks.h` | Every game function you can hook, with its hook ID and the types of its hooks. |
| `include\CivPluginApi.h` | The interface between Bazaar and a plugin: the structs, function types and constants both sides use. |
| the rest of `include\` | The game's headers, in the versions Bazaar was built from. |
| `lib\` | The libraries your plugin links against. |
| `CivPlugin.vsprops` | Bazaar's compiler and linker settings, which your plugin's project inherits. Do not change them: a changed setting can make your plugin and Bazaar lay out the objects they share differently, and crash the game. Add settings of your own in your project instead. |
| `hand-placed-hooks.md` | What each hand-placed hook does. |

## Step 1: build and try the template

1. Run `build.cmd` in the `plugin-template` folder, from a Command Prompt. It builds `TemplatePlugin.dll`, then the mod folder `Build\Template Plugin` with the DLL inside, and a package in `Packages\`. Then it checks the package (see [What build.cmd checks](#what-buildcmd-checks)). For the template, the check prints four warnings, about the template's mod ID, name, author, and description, which Step 2 changes. If the build fails, here is a list of potential causes:

   | Message | What it means |
   |---|---|
   | build: Windows' tar.exe, which checks the package, is not at C:\Windows\System32\tar.exe. … | Your version of Windows is older than Windows 10 version 1803, which was the first version to include `tar.exe`. `build.cmd` uses `tar.exe` to check the package. |
   | build: Expected exactly one .civ5proj file in the mod folder, but found 2. | The `mod` folder must hold exactly one `.civ5proj` file, which is the mod's ModBuddy project. |
   | build: mod\….civ5proj is not valid XML, so build.cmd cannot read the file's settings. … | The XML in the `.civ5proj` file has a mistake, such as a missing closing tag. The rest of the message gives the line and position of the mistake. |
   | build: No mod name was found in mod\….civ5proj. | The `<Name>` line in the `.civ5proj` file is missing or empty. `build.cmd` needs the mod's name to name the mod's folder in `Build\`. |
   | build: mod\….civ5proj has no <ModVersion> line with a whole number above 0. | The mod's version, on the `<ModVersion>` line in the `.civ5proj` file, must be a whole number above 0, such as 1 or 2. |
   | build: mod\….civ5proj does not depend on a Bazaar version that this build script can build for (Bazaar 0.5, Bazaar 0.6). … | The `.civ5proj` file has no dependency on Bazaar, or the dependency is on a Bazaar version newer than the version that this SDK is for. |
   | build: No Bazaar SDK was found for Bazaar 0.6, which the mod depends on. … | No SDK folder was given to `build.cmd`, `BAZAAR_SDK_0_6` is not set, and the folder directly above the plugin's folder is not an SDK. [Step 2](#step-2-make-it-your-own) explains the two ways to tell `build.cmd` where the SDK is. |
   | build: The folder given to build.cmd, '…', is not a Bazaar SDK: … | The folder named in the message has no `CivPlugin.vsprops` file or no `include\CivPluginApi.h` file. When no folder was given to `build.cmd`, the message starts with "The folder in BAZAAR_SDK_0_6" instead. |
   | build: The SDK's include\CivPluginApi.h, in '…', names no API version. | The `CivPluginApi.h` file in the SDK folder named in the message has no `CIV_HOST_API_MAJOR` and `CIV_HOST_API_MINOR` lines, and every Bazaar SDK's copy of that file has those two lines. Download the SDK again. |
   | build: The SDK …, '…', is for Bazaar 0.5, but the mod depends on Bazaar 0.6. … | Each SDK builds plugins for a single Bazaar version. Build with the SDK for the Bazaar version that your mod depends on. |
   | build: Found no .vcproj file in the src folder. Each plugin of the mod has its own Visual C++ project there. | `build.cmd` builds every Visual C++ project (a `.vcproj` file) in the `src` folder and copies each project's DLL into the `mod` folder. Add the plugin's `.vcproj` file to `src`. |
   | build: … and … both build …. Give each project's DLL its own file name. | `build.cmd` copies each project's DLL into the `mod` folder, so two projects that build a DLL with the same file name would overwrite each other. Change one project's Output File so that each DLL has its own file name. |
   | build: … and … keep their intermediate files in the same folder, so building one overwrites the other's. In Visual C++, set each project's Intermediate Directory for Release\|Win32 to $(ProjectDir)out\obj\$(ProjectName). | Two projects share a folder for their intermediate files when they have the same name, or when a project's Intermediate Directory lacks `$(ProjectName)`, such as a project copied from an older copy of the template, whose Intermediate Directory is `$(ProjectDir)out\obj`. Set each project's Intermediate Directory to the template's `$(ProjectDir)out\obj\$(ProjectName)`, and give each project its own name, so that two projects do not share a folder. |
   | build: … and … are both named …, so they keep their intermediate files in the same folder, and building one overwrites the other's. Give each project its own name, on the Name line of its .vcproj file. | The template keeps each project's intermediate files in a folder named after the project, so two projects with the same name use the same folder, and building one overwrites the other's files. Change one project's Name so that each project has its own name. |
   | build: src\….vcproj is not valid XML, so build.cmd cannot read the file's settings. … | The XML in the `.vcproj` file has a mistake. The rest of the message gives the line and position of the mistake. |
   | build: src\….vcproj does not give the file name of the DLL that the project's Release\|Win32 configuration builds. … | In the `.vcproj` file's linker settings for Release\|Win32, Output File must be `$(OutDir)\` followed by the DLL's file name, as in the template's `$(OutDir)\TemplatePlugin.dll`. `build.cmd` reads the DLL's file name from Output File to copy the DLL into the `mod` folder. |
   | build: src\….vcproj does not set the Output Directory of the project's Release\|Win32 configuration to src\out. … | In the `.vcproj` file's General settings for Release\|Win32, Output Directory must be `$(ProjectDir)out`, the folder `src\out`. `build.cmd` copies the DLL from `src\out` into the `mod` folder. If the Output Directory is different, Visual C++ writes the new DLL elsewhere, so `build.cmd` would copy an older DLL from `src\out`, or find no DLL to copy. |
   | Visual C++ 2008 was not found. | Visual C++ 2008 is not installed. [What you need](#what-you-need) explains where to get Visual C++ 2008 and how to install it. |
   | error PRJ0020 : Tool 'Linker', Property 'Manifest File' contains invalid file name '…', or project file '…' was not found or not a valid project file. | The plugin folder's path is too long. Visual C++ 2008 fails when the path of a file inside the plugin folder, such as `src\out\obj\<project name>\<DLL's file name>.intermediate.manifest`, is longer than 260 characters. Move the plugin folder to a folder with a shorter path and build again. |
   | Civilization V was not found in the registry. | `build.cmd` looks for Civilization V's install folder in the Windows registry, in the entry that Steam writes when it installs the game, and that entry is missing. |
   | Your Documents folder was not found. | Windows did not return the location of your Documents folder, so `build.cmd` cannot find the `My Games\Sid Meier's Civilization 5` folder inside the Documents folder. |
   | error MSB4019: The imported project "…\Firaxis\ModBuddy\Civ5Mod.targets" was not found. | The file `Civ5Mod.targets`, which holds ModBuddy's build steps, is not installed yet. ModBuddy copies `Civ5Mod.targets` into `C:\Program Files (x86)\MSBuild\Firaxis\ModBuddy` the first time it starts. Start ModBuddy once from the Civilization V SDK, then build again. |
   | build: The build made 2 packages ending in '(v 1).civ5mod' in Packages, not one. | After building, `build.cmd` expects exactly one package for the mod's version in `Packages\`, but found no package or more than one. Build again. |
   | build: Packages\… has these problems: | The package has mistakes that would keep Bazaar from loading the plugin. Each line after the message names one mistake, and [What build.cmd checks](#what-buildcmd-checks) describes each check. `build.cmd` deletes the package, so that nobody can upload a broken package by mistake. |

2. Run `play.cmd` in the same folder. It builds the plugin again, starts Civilization V through Steam with Bazaar, its VMC Bootstrap and Template Plugin switched on, and leaves the game to you: start a game. When you close the game, your files go back as they were, MODS included; saves you make yourself stay. It needs Python, two settings in the game's `config.ini` and DirectX 11 chosen in Steam: see [Checking your plugin in the game](#checking-your-plugin-in-the-game). Without Python, copy `Build\Template Plugin` into MODS and switch on Bazaar - VMC Bootstrap (required), the Bazaar 0.6 - Multi-DLL Mod Loader and Template Plugin in the Mods menu.
3. In `Documents\My Games\Sid Meier's Civilization 5\Logs\Bazaar.log`, look for a line that starts with `Plugin Template Plugin 1 loaded`. From then on, the template logs a line at the start of each of your turns and one for each notification you receive. It also adds `Game.TemplateHello()` to Lua, which returns a greeting, and keeps two counts in your saved games: the turns each player has started, and the notifications it has seen.

## Step 2: make it your own

1. Copy `plugin-template` to a folder of your own. If you built it in Step 1, leave out `Build\`, `Packages\`, `src\out\` and `mod\TemplatePlugin.dll`: those are the template's build output.
2. Unless that folder sits directly inside the Bazaar SDK folder, tell the build where the SDK is, in one of two ways:
   - give the SDK's folder to `build.cmd` each time, such as `build.cmd "C:\Bazaar 0.6 SDK"`. `play.cmd` and `check.cmd` take it the same way;
   - or set the environment variable `BAZAAR_SDK_0_6` to the SDK's folder, then open a new Command Prompt, so that it sees the variable.

   The variable's name holds the Bazaar version your mod depends on (see [Bazaar versions](#bazaar-versions)), so you can set up the SDKs of several versions side by side, and `build.cmd` uses the one for your mod's version. With neither, the build looks for the SDK in the folder above yours. To build in Visual C++ itself, rather than with `build.cmd`, set the environment variable `BAZAAR_SDK` to the SDK's folder, because the plugin's Visual C++ project reads `BAZAAR_SDK`.
3. Choose a file name without spaces, such as `ScoreDoubler`, and a display name, such as `Score Doubler`, without commas: the build passes the display name to MSBuild, which splits it at a comma. Rename the three files with `TemplatePlugin` in their names (`src\TemplatePlugin.cpp`, `src\TemplatePlugin.vcproj` and `mod\TemplatePlugin.civ5proj`). Then, in every text file in the folder (the `.cpp`, `.vcproj`, `.civ5proj`, `checks.toml`, and `workshop-description.txt`), replace `TemplatePlugin` with the file name and `Template Plugin` with the display name. The description line then gives your plugin its file name as its plugin ID and its display name as its name.

   Bazaar finds each plugin among the files of the mods that are turned on. So keep the DLL's `<Content>` entry in the `.civ5proj`: it makes the DLL one of the mod's files.
4. Give your mod its own ID: replace the GUID on the `.civ5proj`'s `<Guid>` line with a new one (PowerShell's `New-Guid` makes one). It becomes the mod's ID in the `.modinfo`. Leave the `<ProjectGuid>` line above it alone: that one is ModBuddy's ID for the project. Every mod needs its own ID, so the game can tell yours apart from the template.
5. In the `.civ5proj`, set the teaser, description and authors. In `workshop-description.txt`, replace the template's sentence with a description of your plugin, to use wherever you share it. Your mod's version is the `.civ5proj`'s `<ModVersion>`, and your plugin's version is the third argument of its `CIV_PLUGIN_DESCRIPTION` line. [Publishing](#publishing) explains when to change them.
6. Delete the template's examples you do not want, with their `Check(...)` lines in `CivPluginEntry`:
   - `BeforeDoTurn` logs the start of each of your turns, and `AfterDoTurn` logs the end of each of your turns, unless another plugin's before-hook vetoed the turn, and `AfterDoTurn` reads the veto from `call.vetoed`;
   - `NotificationAdded` logs each notification;
   - `Hello` and `AfterRegisterGame` add `Game.TemplateHello()` to Lua;
   - `s_turnsStarted`, `s_notifications`, `SaveData` and `LoadData` keep two counts in saved games. Delete them with their `RegisterSaveData` and `Declare` lines in `CivPluginEntry`, and the lines in `BeforeDoTurn` and `NotificationAdded` that use the counts.

   `checks.toml` checks the first and third, so remove its steps for any you delete.
7. Run `build.cmd` again. The `Build` folder now holds a folder with your display name.

Your code goes in the `.cpp` file. Its first `#include`, `CvGameCoreDLLPCH.h`, brings in most of the game's headers, and the next two are Bazaar's. A new `.cpp` file needs all three, and an entry in the `.vcproj`'s file list (copy the existing `<File>` entry).

## How Bazaar loads your plugin

### How Bazaar finds your DLL

When the game switches on mods, Bazaar reads every DLL among the files of the switched-on mods, without running any of it. A DLL that stores the version of Bazaar's plugin API is a plugin, and the `CIV_PLUGIN_DESCRIPTION` line in your code stores that version, so every plugin built with the SDK stores the version in its DLL.

So your DLL must be one of your mod's files for Bazaar to find it. The template's `.civ5proj` lists the DLL with a `<Content>` entry, which puts it in the mod description's list of files. The DLL may sit in a subfolder of the mod.

Bazaar knows your plugin by your mod's ID and your plugin's ID, so two mods may ship DLLs with the same file name. The plugin ID must be unique within your mod.

Bazaar loads your plugin only when your mod is set to affect saved games, because a save switches on only the mods that are set that way. Without that setting, a game loaded from a save would lack your plugin.

The template's `.civ5proj` declares a dependency on Bazaar, so the game will not enable your mod without Bazaar, and enables Bazaar first.

### Load order and the Plugins screen

When the game enables mods, Bazaar loads every plugin it finds among the switched-on mods' files, one after another, in the order shown on the **Plugins screen**. Bazaar puts that screen in place of the game's Advanced Setup (Mods > Single Player > Set Up Game > Advanced Setup). The order of its list, top first, is the **load order**, and it matters when two plugins hook the same function. On the screen, the player can move a plugin up or down, uncheck it to skip it without turning off its mod, and reload the plugins. Before it loads your plugins, Bazaar sorts them so that each one loads after the plugins that it depends on, and a plugin that others depend on moves up ahead of them, so the load order on the screen is that sorted order (see [Records after the description line](#records-after-the-description-line)). Bazaar still can't tell when the order of two plugins matters for a reason other than a dependency, so if yours must be above or below another plugin, say that in your mod's description.

### Records after the description line

After the description line, your plugin can write records, one record per line, with no commas between them and a single semicolon after the last one. Each record is a macro from `CivPluginApi.h`, and each kind of record may appear any number of times:

- `CIV_DEPENDS_ON(modId, pluginId)` says that your plugin depends on another plugin.
- `CIV_CONFLICTS_WITH(modId, pluginId)` says that your plugin and another plugin can't be used together.
- `CIV_FIRES_EVENT(name)` names a Lua event that your plugin fires through GameEvents, the way VMC fires its own events.

An empty mod ID, written as two double quotes `""`, names a plugin of your own mod. No argument may hold a tab or a line break. The template's one-line form, `CIV_PLUGIN_DESCRIPTION("TemplatePlugin", "Template Plugin", "1");`, still works when your plugin has no records.

```cpp
CIV_PLUGIN_DESCRIPTION("units", "My Port: Units", "1.2")
    CIV_DEPENDS_ON("", "core")
    CIV_CONFLICTS_WITH("<other mod's ID>", "stacking")
    CIV_FIRES_EVENT("MyPortUnitPromoted");
```

**Dependencies.** Before it loads your plugins, Bazaar sorts them so that each one loads after the plugins that it depends on. Any other plugin keeps the place that the player gave it on the Plugins screen, and a plugin that others depend on moves up ahead of them. The Plugins screen shows the sorted order. When a plugin that yours depends on isn't loaded, Bazaar refuses your plugin before any of its code runs: when no switched-on mod holds the other plugin, when the player skipped it, or when Bazaar refused it or it crashed while loading. Bazaar checks again after your plugin's entry function has run: when a plugin that yours depends on stopped working while the entry function ran, such as by crashing in one of its functions that your entry function called, Bazaar refuses your plugin and discards everything that your plugin registered. When a plugin that yours depends on declines in its `CivPluginAllLoaded`, Bazaar turns your plugin away as well, removing your plugin's hooks, calling its `CivPluginShutdown`, and unloading it. When that plugin crashes in its `CivPluginAllLoaded` instead, Bazaar turns your plugin off along with it. When two or more plugins depend on one another in a loop, they keep the player's order, and each one gets a note on the Plugins screen naming the others. Since each one depends on another plugin that isn't loaded yet when it loads, none of them loads. To split a big mod into a core plugin and plugins that depend on the core, see [Porting a big mod as several plugins](#porting-a-big-mod-as-several-plugins).

**Conflicts.** Either of two plugins may name the other as a conflict. Bazaar refuses whichever of the two is lower in the load order, before any of its code runs, and the Plugins screen shows which plugin named the conflict. Only a plugin that is running higher in the load order makes Bazaar refuse the lower one: a plugin that Bazaar refused, or that stopped working, does not make Bazaar refuse a plugin below it that conflicts with it. But a plugin below yours that Bazaar already refused because of your plugin stays refused even when your plugin then returns `false` from `CivPluginAllLoaded`. See [When every plugin has loaded: CivPluginAllLoaded](#when-every-plugin-has-loaded-civpluginallloaded). Conflict records are for conflicts that Bazaar can't find on its own, such as two plugins that each multiply the same reward.

**Event names.** One plugin owns each event name. Bazaar refuses a plugin that fires an event that a plugin running higher in the load order fires too, before any of the refused plugin's code runs. A plugin that Bazaar refused, or that stopped working, does not own the event names that it fires, so it does not make Bazaar refuse a plugin below it that fires the same name. The names of the events that the game's code, VMC, and Bazaar itself fire are reserved, and Bazaar refuses a plugin that fires one of the reserved names. By convention, your plugin's own event names start with a short tag of your plugin's, such as `MyPort`.

**A crash during play.** When your plugin crashes while the player is in a game, Bazaar turns it off and returns the player to the main menu. Bazaar also turns off every plugin that depends on yours, directly or through other plugins, for the rest of that game. Turning off those plugins matters when Bazaar's own pop-up doesn't load. The game's pop-up appears in its place, only closes, and the player can play on. Going back to the main menu unloads every plugin, and the next game loads them all again, the crashed plugin included. So the Plugins screen never shows the plugins that Bazaar turned off this way. `Bazaar.log` names each of them, on a line such as "Plugin My Port: Units: Turned off because My Port: Core, which it depends on, stopped working." The Plugins screen shows "Turned off after a crash" for a plugin that crashed while the plugins were loading, and for each plugin that depends on it, directly or through other plugins, and that Bazaar had already loaded, since Bazaar turns those off at the same time.

### Settings the player chooses

A plugin can offer the player settings: a feature to switch on or off, a number to pick, or a choice from a list. The player sets them on the Plugins screen before the game starts, and your plugin reads them when it loads.

**The setting records.** You declare a setting as a record after the description line, with one of these macros from `CivPluginApi.h`:

- `CIV_SETTING_ON_OFF(name, label, on, help)` declares a setting that is on or off. `on` is `true` or `false`, the value the setting starts at.
- `CIV_SETTING_NUMBER(name, label, value, min, max, help)` declares a whole-number setting. `value` is the value it starts at; `min` and `max` are the lowest and highest values it may take. You write all three in digits (a minus sign in front is allowed), and the starting value must lie between the lowest and the highest.
- `CIV_SETTING_CHOICE(name, label, defaultChoice, help)` declares a setting that the player picks from a list. The choices are the `CIV_CHOICE` records that name this setting, in the order you write them, which is the order the Plugins screen lists them in. `defaultChoice` is the name of one of those choices, the one the setting starts at.
- `CIV_CHOICE(setting, choice, label)` declares one choice of a choice setting: the setting's name, this choice's name, and the label that the Plugins screen shows for it.

In every setting, `label` is the text the Plugins screen shows, and `help` is the text it shows as that setting's tooltip. A setting's name is made of letters, digits, and underscores. It is unique within the plugin, and Bazaar matches it exactly. A saved game stores a setting's value under that setting's name, so changing the name loses that value in existing saves. A choice's name works the same way.

```cpp
CIV_PLUGIN_DESCRIPTION("units", "My Port: Units", "1.2")
    CIV_SETTING_ON_OFF("TURN_LOG", "Log each turn", false, "Writes a line to Bazaar.log at the end of each of your turns.")
    CIV_SETTING_NUMBER("RANGE", "Range", 3, 1, 10, "How far the effect reaches.")
    CIV_SETTING_CHOICE("SPREAD", "Spread", "WIDE", "How the plugin spreads its effect.")
    CIV_CHOICE("SPREAD", "WIDE", "Wide and shallow")
    CIV_CHOICE("SPREAD", "TALL", "Tall and narrow");
```

The name, the label, the help text and a choice's name are written in double quotes. The starting value `false` and the numbers `3`, `1` and `10` are written without quotes.

Bazaar refuses a plugin whose description breaks these rules, before it runs any of the plugin's code, and the Plugins screen shows which rule the description broke. Examples are a setting name with another character in it, a setting given twice, a number setting whose starting value is outside its range, a choice setting whose starting choice is not one of its choices, and a conflict that names something other than one of the plugin's on-or-off settings.

**What the player sees.** The row of every plugin whose description Bazaar read, whether the plugin loaded or was refused after that (for example, it declined to load), has a Settings button when the plugin has settings. A skipped plugin's row has no Settings button, and neither does the row of a plugin whose mod is not set to affect saved games. The Settings button opens a panel on top of the Plugins screen. The panel shows that plugin's settings: a check box for an on-or-off setting, a text box for a number setting with its lowest and highest values shown in the label, and a drop-down list for a choice setting. The `help` text is the tooltip. A number typed outside the range is moved to the nearest end of the range. The text in a number box counts only while it is a whole number, so clearing the box to type another number leaves the value as it was, and pressing Enter shows the number that will be used. When Bazaar switched a setting off for this game, the panel shows the reason under that setting, and the plugin's row shows how many of the plugin's settings Bazaar switched off. The panel has three buttons. OK keeps the values in the panel. Cancel puts back the values that the settings had when the panel opened. Pressing Esc does the same. Starting Values sets every setting in the panel to its starting value, which OK then keeps or Cancel puts back. After the player clicks OK, the Plugins screen shows the Reload Plugins button when the values differ from the values that Bazaar loaded the plugins with. Reload Plugins, Continue, and Back all send the settings to Bazaar with the plugin order, and Bazaar loads the plugins again when the values changed.

**Reading a setting.** `CivGetSetting(host, "NAME")` gives a setting's value as an `int` (a whole number): 0 or 1 for an on-or-off setting, the number for a number setting, and for a choice setting the place of the chosen choice among its choices, counting from 0. It gives 0 for a name that the description does not list. `host->GetSetting(host->pluginIndex, "NAME", &value)` does the same (the arrow `->` reaches a function inside `host`, and the `&` before `value` passes its address so that the call can fill it in). It returns `false` and leaves `value` as it was when the description lists no setting of that name, and Bazaar.log records that no setting has that name.

```cpp
// In CivPluginEntry:
int range = CivGetSetting(host, "RANGE");
CivRegisterAfter<CivHooks::CvPlayer_doTurn>(host, &AfterDoTurn, "TURN_LOG");
```

The second line registers an after-hook that belongs to the `TURN_LOG` setting. The hook point goes in angle brackets `<>` as `CivHooks::` and the hook point's name (`::` reaches a name inside `CivHooks`), `&AfterDoTurn` passes the address of your hook, and `"TURN_LOG"` names the setting that the hook belongs to. See **Hooks that belong to a setting** below, and [Registering a hook](#registering-a-hook) for the register calls.

**The entry function runs again.** A plugin's settings do not change while it is loaded. When the player changes a setting on the Plugins screen, or when a saved game has other values, Bazaar loads the plugins again, so the entry function runs again with the new values. A plugin can read its settings in `CivPluginEntry`, store them, and register only the hooks for the features that are switched on.

**Hooks that belong to a setting.** `CivRegisterBefore`, `CivRegisterAfter`, and `CivRegisterReplace` take an optional fourth argument: the name of one of the plugin's on-or-off settings, such as `CivRegisterAfter<CivHooks::CvPlayer_doTurn>(host, &AfterDoTurn, "TURN_LOG")`. Without that argument (or with 0), the hook belongs to no setting. For `host->RegisterHook`, the setting's name, or 0, is the fifth and last argument; for `host->RegisterHandHook(pluginIndex, handHook, fn, setting)`, it is the fourth and last. While the named setting is off, Bazaar does not add the hook, and it still gives back `CIV_HOOK_OK` (code 0). If the setting that a hook names is not an on-or-off setting in the plugin's description, the hook is not registered and the code is `CIV_HOOK_BAD_SETTING` (code 5). See [Registering a hook](#registering-a-hook) for the register calls and their codes.

**When two plugins or settings replace the same function.** Only one plugin may replace a function. When a replacement names an on-or-off setting, and a plugin above this one already replaces the function, or this plugin already replaces it with no setting or under another of its settings that is on, Bazaar switches this setting off for the game. That register call gives `CIV_HOOK_REPLACE_TAKEN` (code 3), and Bazaar runs the plugin's entry function again with the setting off. The plugin's settings panel, which the Settings button on the plugin's row opens on the Plugins screen, shows the reason under the setting, for example `<plugin>, higher in the list, already replaces <function>, which this setting replaces too.` When a replacement names no setting and this plugin already replaces the function under one of its settings, the replacement with no setting wins. Bazaar switches that setting off and runs the entry function again. When a replacement names no setting and a plugin above already replaces the function, the replacement is refused. The code is `CIV_HOOK_REPLACE_TAKEN` (code 3), and the plugin is not loaded. When your plugin replaces the same function twice, with no setting both times or under the same setting both times, Bazaar refuses only the second replacement. The code is `CIV_HOOK_REPLACE_TAKEN` (code 3), the plugin still loads with its first replacement, and the Plugins screen shows the problem on the plugin's row. Because Bazaar can run `CivPluginEntry` more than once in a single load, unloading the plugin in between, only the last run counts. So when your plugin calls another plugin's functions that change what that other plugin holds, call them from `CivPluginAllLoaded`, not from `CivPluginEntry`.

**A conflict that names a setting.** `CIV_CONFLICTS_WITH_SETTING(modId, pluginId, setting)` declares that only this plugin's named on-or-off setting conflicts with the other plugin. Bazaar switches the setting off in any game where the other plugin is listed to load, whether above or below this plugin. (`CIV_CONFLICTS_WITH(modId, pluginId)`, without a setting, makes Bazaar refuse whichever of the two plugins is lower in the load order.)

**Which plugins are running.** `host->IsRunning(host->pluginIndex, modId, pluginId)` returns `true` when that plugin runs in this game. A `modId` of `""` (an empty string) means this plugin's own mod. In `CivPluginEntry`, only the plugins above this one in the load order can be running.

**Reading settings from Lua.** While a game is running, two functions on the `Game` table read plugins. `Game.IsPluginRunning(modId, pluginId)` gives `true` when that plugin runs in this game, and `false` otherwise. `Game.GetPluginSetting(modId, pluginId, name)` gives a running plugin's setting: `true` or `false` for an on-or-off setting (`false` when Bazaar switched it off), the number for a number setting, and the choice's name for a choice setting. It gives `nil` when the plugin does not run, or when the plugin has no setting of that name.

For what a saved game keeps of your settings and what happens when it loads, see [What a save keeps of the plugins](#what-a-save-keeps-of-the-plugins).

### The entry function: CivPluginEntry

When Bazaar loads your plugin, it calls the function that your DLL exports as `CivPluginEntry`. In `CivPluginEntry`, your plugin registers its hooks and everything else. Bazaar loads the plugins again, and calls `CivPluginEntry` again, whenever the plugins or their settings change, for example when the player reloads the plugins from the Plugins screen, or loads a saved game whose plugins or settings differ from the ones loaded. Within one load, Bazaar may also call `CivPluginEntry` more than once, unloading the plugin in between, when it has to switch one of your plugin's settings off (see [Settings the player chooses](#settings-the-player-chooses)). Only the last call counts. Here is the template's:

```cpp
PLUGIN_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	Check(CivRegisterBefore<CivHooks::CvPlayer_doTurn>(host, &BeforeDoTurn), "before CvPlayer::doTurn");
	Check(CivRegisterAfter<CivHooks::CvPlayer_doTurn>(host, &AfterDoTurn), "after CvPlayer::doTurn");
	Check(host->RegisterHandHook(host->pluginIndex, CIV_HAND_NOTIFICATION_ADDED, (void*)&NotificationAdded, 0), "NotificationAdded");
	Check(CivRegisterAfter<CivHooks::CvLuaGame_RegisterMembers>(host, &AfterRegisterGame), "after CvLuaGame::RegisterMembers");
	Check(host->RegisterSaveData(host->pluginIndex, &SaveData, &LoadData), "save data");
	if (!s_turnsStarted.Declare(host, "TurnsStarted", 0, CIV_VALUE_PUBLISHED))
		Log("could not declare the value TurnsStarted");
	return true;
}
```

- **`PLUGIN_EXPORT`** is defined at the top of the template as `extern "C" __declspec(dllexport)`. It exports the function from your DLL under its plain name, `CivPluginEntry`, which is the name Bazaar looks up.
- **`host`** (`const CivHostInfo* host`, a pointer to a read-only struct) is what Bazaar gives you: your plugin's index, `host->pluginIndex`, and function pointers for calling Bazaar: `host->RegisterHook`, `host->RegisterHandHook`, `host->PushLuaFunction` (see [Adding a Lua function](#adding-a-lua-function)), `host->Log`, the functions for saved games (see [Keeping data in saved games](#keeping-data-in-saved-games)), and the functions for calling other plugins (see [Calling another plugin's functions](#calling-another-plugins-functions)). (`host->Log` is the `Log` member of the struct that `host` points to.) The template saves `host` in `s_host` for its other functions.
- **The description line** `CIV_PLUGIN_DESCRIPTION("TemplatePlugin", "Template Plugin", "1");`, near the top of `src/TemplatePlugin.cpp`, stores your plugin's ID, name, and version in the DLL, as a block of text called the plugin's description. `CIV_PLUGIN_DESCRIPTION` is a macro from `CivPluginApi.h`, a name that the compiler replaces with code. Write the line once, outside any function, in one of your `.cpp` files. Records can follow the description line (see [Records after the description line](#records-after-the-description-line)). Bazaar knows your plugin by your mod's ID and your plugin ID, so each plugin of a mod needs a plugin ID of its own, and the plugin ID must never change, because Bazaar keeps your plugin's saved data, and the values and functions that other plugins find, under your mod's ID and your plugin ID both (see [Keeping data in saved games](#keeping-data-in-saved-games)). The name is what the Plugins screen and Bazaar.log show, and it must not be empty. The version is your plugin's own version, shown beside its name. Change the version for each release of your plugin. None of the three may hold a tab or a line break. The line also stores the version of Bazaar's plugin API and the release number that your plugin was built against, and Bazaar reads the description from the DLL file before running any of your plugin's code, right after the version of the plugin API. See [Bazaar versions](#bazaar-versions).
- **The `Check(...)` lines** register the hooks. `Check` is a helper in the template that logs a failed registration. `CivRegisterBefore<CivHooks::CvPlayer_doTurn>(host, &BeforeDoTurn)` registers `BeforeDoTurn` as a before-hook on `CvPlayer::doTurn`; [Registering a hook](#registering-a-hook) explains it. Hooks can only be registered from `CivPluginEntry`.
- **The last three lines** keep the template's data in saved games; [Keeping data in saved games](#keeping-data-in-saved-games) explains them.
- **Returning `true`** loads the plugin. Returning `false` tells Bazaar not to load it, and the Plugins screen shows it as Not loaded: "Declined to load."

### When every plugin has loaded: CivPluginAllLoaded

Your plugin may export a second, optional function besides the entry function, `CivPluginAllLoaded`. It has the same signature as the entry function, `bool CivPluginAllLoaded(const CivHostInfo* host)`, and you export it the same way, with the template's `PLUGIN_EXPORT`.

Bazaar calls `CivPluginAllLoaded` once every plugin's `CivPluginEntry` has run, for every plugin that loaded, in load order from the top of the Plugins screen down. Bazaar loads the plugins when the game enables mods and when the player reloads the plugins from the Plugins screen, and it calls `CivPluginAllLoaded` each time it loads the plugins. Because the calls run in load order, by the time your plugin's `CivPluginAllLoaded` runs, the plugins above yours have already run theirs.

In `CivPluginAllLoaded`, `Find` finds the values and functions of every loaded plugin, including the plugins below yours in the load order. In `CivPluginEntry`, `Find` finds only the values and functions of the plugins above yours, because the plugins below yours have not loaded yet.

A plugin that works without another plugin, but uses the other plugin's values or functions when the other plugin is loaded, calls `Find` in `CivPluginAllLoaded`, so that it finds the other plugin's values and functions wherever the other plugin sits in the load order.

You can only register in `CivPluginEntry`. When you register a hook, a hand-placed hook, save data, a value, or a published function in `CivPluginAllLoaded`, Bazaar refuses the registration.

Returning `true` from `CivPluginAllLoaded` keeps your plugin loaded. Returning `false` turns your plugin away. Bazaar turns away every plugin that depends on yours, directly or through other plugins, before shutting your plugin down. The lowest of them shuts down first, so that each one's `CivPluginShutdown` can still call the functions of your plugin that it found earlier. Bazaar removes your plugin's hooks, calls its `CivPluginShutdown`, and unloads it. Once Bazaar unloads your plugin, another plugin cannot find your plugin's values and functions, and Bazaar does not call your plugin's save function. A call to one of your functions that another plugin found earlier does not run, and Bazaar sets that call's `called` flag to false so that the other plugin can tell the call did not run.

The Plugins screen shows your plugin as Not loaded, with the reason "Declined to load once every plugin had loaded." The Plugins screen shows each plugin that depends on yours as Not loaded, with the reason "It depends on <name>, which is not loaded, so this plugin was not loaded."

A plugin below yours that Bazaar already refused because of your plugin stays refused when your plugin then returns `false` from `CivPluginAllLoaded`. Bazaar refuses that plugin while your plugin is still loaded, before any `CivPluginAllLoaded` runs, and does not check that plugin again. Such a plugin is one that names yours as a conflict or that yours names, one that replaces a function that your plugin already replaces, one that fires an event name that your plugin owns, one with your mod ID and plugin ID, or one that Bazaar held back because it might conflict with yours. The Plugins screen still names your plugin as the reason.

Return `false` when your plugin finds that it cannot work. A plugin that works with either of two other plugins but finds neither of them in `CivPluginAllLoaded` returns `false`.

If your plugin crashes in `CivPluginAllLoaded`, Bazaar turns your plugin off the same way it turns off a plugin that crashes while loading. The Plugins screen shows "Turned off after a crash" with the reason "It stopped working while loading (code ...) and was turned off until you return to the main menu." Your plugin's hooks never run, and Bazaar turns off the plugins that depend on yours too.

For example, your plugin can find another plugin's published `TurnsToVictory` function in `CivPluginAllLoaded`:

```cpp
static CivFunction<int (int)> s_turnsToVictory;

PLUGIN_EXPORT bool CivPluginAllLoaded(const CivHostInfo* host)
{
	s_turnsToVictory.Find(host, "<the other mod's ID>", "<the other plugin's ID>", "TurnsToVictory");
	return true;
}
```

### Writing to the log

`host->Log(host->pluginIndex, text)` writes `text` as one line to `Bazaar.log`, headed with your plugin's name. The template's `Log` wraps it and takes a printf-style format. This line is from the template's `BeforeDoTurn` hook, which names its `self` parameter `player` (parameter names are up to you):

```cpp
Log("%s starts turn %d with %d gold (turns started: %d, notifications seen: %d)", player->getCivilizationShortDescription(),
	GC.getGame().getGameTurn(), player->GetTreasury()->GetGold(), s_turnsStarted.Get(player), s_notifications);
```

## Hooking the game's functions

### Finding a function to hook

`CivHooks.h` lists every function you can hook, each in a short block that starts with the function's signature. Search it for the class and method together, such as `CvPlayer::GetScore(`; a single word such as `Score` matches far more lines, because many other functions use it too:

```cpp
struct CvPlayer_GetScore { enum { ID = 6887 }; // int CvPlayer::GetScore(bool, bool) const
	typedef int (*Original)(const CvPlayer *, bool, bool);
	typedef bool (*Before)(CivHookCall&, const CvPlayer *, bool&, bool&, int&);
	typedef void (*After)(const CivHookCall&, const CvPlayer *, bool, bool, int&);
	typedef int (*Replace)(Original, const CvPlayer *, bool, bool);
};
```

- **`CvPlayer_GetScore`** is the function's hook point: its name in code. The block declares a struct of that name, so `CivHooks::CvPlayer_GetScore` names it (`::` reaches a name inside a namespace or class). The struct holds the hook point's ID, an enum constant you never need to type, and the exact type of each kind of hook (see [Writing a hook](#writing-a-hook)).
- **The comment** is the function's signature: `GetScore`, a method of `CvPlayer`, takes two `bool` parameters and returns an `int`. The `const` at the end means it does not modify the player.

When you search:

- Class names say what a function belongs to: `CvPlayer` a player, `CvCity` a city, `CvUnit` a unit, `CvPlot` a tile of the map, `CvTeam` a team.
- Classes whose names start with `CvLua` hold the functions Lua calls, and many of them only pass the call on to a game function. Hook that game function instead. Lua's `GetScore`, for example, calls `CvPlayer::GetScore`, so a hook on `CvPlayer::GetScore` also changes the score Lua sees.
- A function can run in more than one situation. `CvCity::CreateBuilding` runs when a city finishes a building, and also when the player buys one, so a hook on it runs in both cases.
- When a function is overloaded (several functions share a name but take different parameters), the first keeps the plain name and the others add their parameter types to it, such as `CvCity_getProductionNeeded_with_BuildingTypes_const`.
- Nearly every function written in one of the game's `.cpp` files is in the list. Functions defined in headers are not: they are inline, compiled into each place that calls them, so there is no single place where Bazaar could hook them. To change what one of them does, hook or replace the functions that call it. Constructors, destructors, templates and a few unusual functions are left out too.

### The three kinds of hook

| Kind | Runs | What it can do | Plugins per function |
|---|---|---|---|
| **Before-hook** | before the game's function | change the parameters, and veto the call | any number |
| **After-hook** | after the game's function | read and change the return value | any number |
| **Replacement** | instead of the game's function | do the work itself, calling the game's own version if it wants | one |

When the game calls a function that plugins A, B and C have hooked, with A highest in the list, the hooks run in this order:

```
the game calls the function
   A's before-hook
   B's before-hook
   C's before-hook
   the replacement, if a plugin has one; otherwise the game's function
   A's after-hook
   B's after-hook
   C's after-hook
the game gets the result
```

- **Before-hooks** run in load order, so each before-hook sees the changes that the before-hooks of the plugins higher in the list made. Returning `true` **vetoes** the call: the game's function does not run, and neither do the replacement or the before-hooks after this one. The caller still gets a return value: whatever this hook, or a before-hook above it, stored in `result` (see [Writing a hook](#writing-a-hook)), or, if none stored anything, a default: zero, `false`, or an empty string or object. Functions that return a reference work differently; see [Functions that return a reference](#functions-that-return-a-reference). Returning `false` lets the call go ahead. The after-hooks run either way.
- **A replacement** runs instead of the game's function. It gets the game's own version as its first parameter, `original`, and calling `original` runs it. Only one plugin can replace a function. If two try, the one lower in the list is not loaded at all, and the Plugins screen names both and says to move it higher to use it instead.
- **After-hooks** run in load order, so each after-hook sees the changes that the after-hooks of the plugins higher in the list made, and the plugin lowest in the list has the last word. They run after the game's function or the replacement, and also after a veto. Each can read the return value and change it.

### What a replacement skips

A replacement that never calls `original` skips everything the game's own version would have done: the functions it would have called, the hooks other plugins have on those functions, and the hand-placed hooks inside it. Bazaar makes this visible in two ways:

- The first time a replacement returns without calling `original`, Bazaar writes a line to its log naming the plugin and the function.
- If one plugin replaces a function that contains a hand-placed hook another plugin uses, or where Bazaar carries another plugin's values over, Bazaar holds back whichever of the two is lower in the list, and the Plugins screen says why. A player who knows the replacement calls the game's own version can check **Use both anyway**.

### Writing a hook

A hook's parameters must match the game's function exactly. Build them from the function's signature in `CivHooks.h`, in this order:

| Parameter | When it is there | For `int CvPlayer::GetScore(bool, bool) const` |
|---|---|---|
| `call` | before-hooks and after-hooks | `CivHookCall& call` in a before-hook, which the before-hook can change; `const CivHookCall& call` in an after-hook, which the after-hook can only read |
| `original` | replacements only | `int (*original)(const CvPlayer*, bool, bool)`: a function pointer to the game's own `GetScore` |
| `self` | methods that are not static | `const CvPlayer* self`: a pointer to the player, read-only (a pointer to a const `CvPlayer`) because `GetScore` is const |
| the function's own parameters | always, in order; a before-hook gets them by reference so that it can change them | `bool& bFinal, bool& bVictory` |
| `result` | before-hooks and after-hooks, when the function returns a value | `int& result`: a reference to the return value |

- **`call`** is this plugin's record of the call, a `CivHookCall` declared in `CivPluginApi.h`. A before-hook gets it as `CivHookCall& call` and can change it; an after-hook gets it as `const CivHookCall& call` and can only read it. It has two fields:
  - `vetoed` (a `bool`) is true in an after-hook when a before-hook vetoed the call, and is always false in a before-hook, because a veto stops the before-hooks after it. When a plugin higher in the list vetoes the call, this plugin's before-hooks do not run, so its after-hooks see `vetoed` true and `note` zero. An after-hook that counts something, such as a plugin that counts deaths with an after-hook on `CvUnit::kill`, checks `vetoed`, because another plugin may have vetoed the death. For a function that returns a reference, a before-hook's return of `true` vetoes the call only when `result` points at an object, set by this hook or one above it. When `result` is still null, Bazaar ignores the veto and goes on with the before-hooks after it, so `vetoed` is true only when one of those later before-hooks vetoes properly, by setting `result` and returning `true`, as [Functions that return a reference](#functions-that-return-a-reference) explains.
  - `note` (a `void*`, an untyped pointer) is zero when the call starts. A before-hook can store a value there, usually a pointer, for the same plugin's after-hooks on the same call, and no other plugin sees it. The commonest use is to note something in a before-hook and act on it in the after-hook.

  All of one plugin's before-hooks and after-hooks on one function share this plugin's record of a call, so a plugin with several before-hooks on one function can note which of them ran. Every call has its own record, so the record remains correct when a function calls itself before it returns, such as `CvUnit::setXY`, which puts a unit on a tile and calls itself for each unit that the unit carries, and when the game runs a hooked function on its save thread at the same time. A plugin needs no stack of its own.
- **`original`** is a function pointer: `original(self, bFinal, bVictory)` runs the game's own version.
- **`self`** is the object the method was called on (what C++ calls `this`). For a const method it is a pointer to const: the hook can read the object but not change it. A before-hook gets the other parameters by reference, but `self` stays a pointer, so a hook cannot make the call run on another object. Static methods and functions outside any class have no `self`.
- **The function's own parameters** come to a before-hook by reference, so that the hook can change them: a before-hook for `GetScore` is declared `static bool BeforeScore(CivHookCall& call, const CvPlayer* self, bool& bFinal, bool& bVictory, int& result);`. A change reaches the before-hooks after this one, the replacement or the game's function, and the after-hooks. A parameter that the function takes as a const reference, such as `const CvBuildingEntry& building`, stays a const reference: the hook can read it but not change it. A parameter that is already a reference stays as it is. An after-hook and a replacement get the parameters with the function's own types and see the values as the before-hooks left them.
- **`result`** is a reference to the value the caller will get, so assigning to it changes what the game gets back. In a before-hook the game's function has not run yet, so `result` holds a default (zero, `false` or empty), or what a before-hook above yours stored, not the game's answer. Functions that return `void` have no `result`.

A before-hook returns a `bool` (`true` vetoes the call), an after-hook returns `void`, and a replacement returns the same type as the game's function, `const` included: for `const bool CvBuildingEntry::GetArtInfoCulturalVariation() const`, a replacement and its `original` return `const bool`. So for `GetScore`, the three kinds are declared like this (each still needs its `{ ... }` body when you write it):

```cpp
static bool BeforeScore(CivHookCall& call, const CvPlayer* self, bool& bFinal, bool& bVictory, int& result);
static void AfterScore(const CivHookCall& call, const CvPlayer* self, bool bFinal, bool bVictory, int& result);
static int ReplaceScore(int (*original)(const CvPlayer*, bool, bool), const CvPlayer* self, bool bFinal, bool bVictory);
```

`static` here only keeps each hook private to your `.cpp` file, as in the template. C++ needs a function declared before it is used, so write your hooks above `CivPluginEntry`.

The hook point's block in `CivHooks.h` spells out the same three types, as function pointer types named `Before`, `After` and `Replace`, with `Original` for the type of `original`. There, the type of `result` is spelled out in full, here `int&`. The typedefs can also spell a type in full where the signature does not, such as `CvLeague::ContributionTier` for a signature's `ContributionTier`: a plugin must write it the typedefs' way.

The compiler checks your hook against those types when you register it, as below: a hook with a wrong parameter, or a missing one, fails to compile, and the error names your hook's type and the hook point's.

Some hook points have no types in `CivHooks.h`, nearly all of them on the `CvDll` classes, which only pass the game's calls on: their functions take a type that `CvGameCoreDLLPCH.h` does not declare, or one private to its class. Such a hook point's block is a single line, with `}; };` right after its ID. Register hooks on them with `host->RegisterHook`, as below, and get the parameters exactly right by hand: nothing checks them, and if they do not match, your hook may crash or quietly read the wrong values. Here a before-hook and an after-hook take the record (`call`) first too, and nothing checks it either. The parameter table at the start of this section says that Bazaar gives a before-hook each of the function's own parameters by reference, such as `bool& bFinal`, so that the hook can change them, though a parameter that the function takes as a const reference stays a const reference. A before-hook written here with a parameter by value, such as `bool bFinal`, compiles, but Bazaar hands it a reference, so the hook reads the wrong values or crashes. Bazaar catches a crash and turns your plugin off, and the game keeps going, though it may not be stable afterwards.

### Registering a hook

In `CivPluginEntry`, ask Bazaar to call your hook:

```cpp
Check(CivRegisterAfter<CivHooks::CvPlayer_GetScore>(host, &AfterScore), "after CvPlayer::GetScore");
```

`CivRegisterBefore`, `CivRegisterAfter` and `CivRegisterReplace`, in `CivPluginApi.h`, register the three kinds of hook. Each takes:

1. the hook point, in angle brackets: `CivHooks::` + the name from `CivHooks.h`;
2. `host`;
3. your hook's address, `&AfterScore` (`&` before a name takes its address). If your hook's type is not the hook point's `After` type, this is where it fails to compile;
4. (optional) the name of one of the plugin's on-or-off settings, such as `"TURN_LOG"`, the setting that the hook belongs to.

Without that fourth argument, or with 0, the hook belongs to no setting. While the setting that a hook names is off, Bazaar does not add the hook, and the register call still gives back `CIV_HOOK_OK`. If the name is not an on-or-off setting in the plugin's description, the hook is not registered and the call gives back `CIV_HOOK_BAD_SETTING`.

For a hook point with no types, call `host->RegisterHook` instead. It takes your plugin's index, `host->pluginIndex`; the hook point's ID, `CivHooks::` + the name + `::ID`; the kind of hook, `CIV_HOOK_BEFORE`, `CIV_HOOK_AFTER` or `CIV_HOOK_REPLACE`; your hook as `(void*)&AfterScore`, its address cast to an untyped pointer, which is why nothing can check it; and the name of one of the plugin's on-or-off settings, or 0, as the fifth and last argument:

```cpp
Check(host->RegisterHook(host->pluginIndex, CivHooks::CvDllGame_GetActivePlayer::ID, CIV_HOOK_AFTER, (void*)&AfterGetActivePlayer, 0), "after CvDllGame::GetActivePlayer");
```

Both return one of these codes, the `CivHookRegisterResult` values in `CivPluginApi.h`, and `Check` logs any code other than 0:

| Code | Name in `CivPluginApi.h` | Meaning |
|---|---|---|
| 0 | `CIV_HOOK_OK` | The hook is registered. |
| 1 | `CIV_HOOK_BAD_ID` | No game function has that ID, or no hook was given. |
| 2 | `CIV_HOOK_BAD_KIND` | The kind is not one of the three. |
| 3 | `CIV_HOOK_REPLACE_TAKEN` | The function is already replaced, by another plugin or by yours. |
| 4 | `CIV_HOOK_NOT_ALLOWED` | The hook was registered outside `CivPluginEntry`, or with an index that is not your `host->pluginIndex`. |
| 5 | `CIV_HOOK_BAD_SETTING` | The setting that the hook names is not an on-or-off setting in the plugin's description, so the hook was not registered. |

### Example: double every player's score

1. **Find the function.** Searching `CivHooks.h` for `CvPlayer::GetScore(` finds `int CvPlayer::GetScore(bool, bool) const`.
2. **Pick the kind of hook.** You want to change the value the game worked out, so use an after-hook, which can change `result`.
3. **Write the hook** above `CivPluginEntry`. Its parameters, from the table above, are `call`, `self`, the two `bool`s, then `result`:

   ```cpp
   static void AfterScore(const CivHookCall& call, const CvPlayer* self, bool bFinal, bool bVictory, int& result)
   {
   	result = result * 2;
   }
   ```

4. **Register it** in `CivPluginEntry`:

   ```cpp
   Check(CivRegisterAfter<CivHooks::CvPlayer_GetScore>(host, &AfterScore), "after CvPlayer::GetScore");
   ```

5. **Build and test it**, as in [Testing a new build](#testing-a-new-build). Every score the game works out is now doubled, including the scores Lua sees. To watch it work, add `Log("score %d", result);` after the doubling line for one test run, then take it out again: the game works out scores often.

A replacement could do the same with `return original(self, bFinal, bVictory) * 2;`, but it would take `GetScore` for your plugin alone. See [Which kind of hook to use](#which-kind-of-hook-to-use).

## Hand-placed hooks

Some moments are not the start or end of any one function: a notification, for example, can be added from many places in the game's code. And sometimes the game needs to ask plugins a question, such as "does a plugin play this player?". For these, Bazaar calls plugins from fixed spots inside the game's code: the hand-placed hooks. Each has a `CIV_HAND_...` constant in `CivPluginApi.h`, and `hand-placed-hooks.md` describes each one.

They come in two kinds:

- a **question**: Bazaar asks the plugins one by one, in load order, and stops at the first that answers yes. The hook returns a `bool`, `true` for yes;
- an **announcement**: every plugin that registered for it is told, in load order. The hook returns nothing.

Register for one in `CivPluginEntry` with `RegisterHandHook`. It returns codes from the same table as `RegisterHook`: 0 when it worked, 1 for an unknown hand-placed hook or no function, 4 when called outside `CivPluginEntry`, and 5 when the setting that it names is not one of the plugin's on-or-off settings. The template uses it to log every notification:

```cpp
static void NotificationAdded(int player, int notificationType, const char* message, const char* summary, int x, int y, int data1, int data2,
	int lookupIndex)
{
	++s_notifications;
	Log("notification %d for %s: %s", notificationType, GET_PLAYER((PlayerTypes)player).getCivilizationShortDescription(), message);
}

// in CivPluginEntry:
Check(host->RegisterHandHook(host->pluginIndex, CIV_HAND_NOTIFICATION_ADDED, (void*)&NotificationAdded, 0), "NotificationAdded");
```

`(PlayerTypes)player` casts the `int` player ID to the `PlayerTypes` enum that `GET_PLAYER` takes; see [Using the game's code](#using-the-games-code).

The hook's parameters must match the function type named in the comment above the `CIV_HAND_...` constant. For `CIV_HAND_NOTIFICATION_ADDED` that is `CivNotificationAddedFn`, which `CivPluginApi.h` defines further down with a typedef, as a function pointer type:

```cpp
typedef void (*CivNotificationAddedFn)(int player, int notificationType, const char* message, const char* summary, int x, int y, int data1, int data2,
	int lookupIndex);
```

Take every parameter, even the ones you do not use. (`const char*` is a C string.)

## Which kind of hook to use

If one of [VMC's Lua events](#using-vmcs-events-and-options) already does what you need, a plain Lua mod is enough.

Pick in this order:

1. a hand-placed hook, if one in `hand-placed-hooks.md` fits;
2. otherwise, a before-hook or an after-hook on a game function;
3. a replacement only when you must, and have it call `original` whenever you can;
4. if you find yourself replacing a function other plugins would also want, ask for a new hand-placed hook in Bazaar's GitHub issues.

Any number of plugins can share the first two kinds. A replacement takes the function for one plugin, and if it does not call `original`, everything inside the game's own version stops happening too (see [What a replacement skips](#what-a-replacement-skips)).

## Adding a Lua function

A plugin can add functions to Lua's `Game` table, the one Lua code uses as `Game.Something()`. The game fills that table in `CvLuaGame::RegisterMembers`, so you add yours in an after-hook on that function. These are the template's pieces:

```cpp
// The function Lua calls as Game.TemplateHello().
static int Hello(lua_State* L)
{
	lua_pushstring(L, "Hello from the template plugin");
	return 1;
}

static void AfterRegisterGame(const CivHookCall&, lua_State* L)
{
	s_host->PushLuaFunction(s_host->pluginIndex, L, &Hello);
	lua_setfield(L, -2, "TemplateHello");
}

// in CivPluginEntry:
Check(CivRegisterAfter<CivHooks::CvLuaGame_RegisterMembers>(host, &AfterRegisterGame), "after CvLuaGame::RegisterMembers");
```

Lua and C++ exchange values on the Lua stack. `L` (`lua_State* L`, a pointer to the Lua state) is passed to every `lua_...` call. While `AfterRegisterGame` runs, the `Game` table is on top of the stack. `s_host->PushLuaFunction(s_host->pluginIndex, L, &Hello)` pushes `Hello` as a Lua function, so the table is now second from the top. `lua_setfield(L, -2, "TemplateHello")` pops the function and stores it in the table at index `-2` (second from the top) as `TemplateHello`. Use the same two lines for each function you add.

`AfterRegisterGame` has no `self` and no `result`, because `RegisterMembers` is static and returns `void`.

A Lua function gets its arguments on the stack, starting at index 1: `lua_tointeger(L, 1)` reads the first one as an integer. It pushes its return values and returns how many it pushed, so `Hello` pushes one string and returns 1. This one returns the number of cities the active player (the player at this computer) has, or 0 when there is no active player:

```cpp
static int CountMyCities(lua_State* L)
{
	PlayerTypes active = GC.getGame().getActivePlayer();
	lua_pushinteger(L, active == NO_PLAYER ? 0 : GET_PLAYER(active).getNumCities());
	return 1;
}
```

Add it in `AfterRegisterGame` the same way, and Lua code can call `Game.CountMyCities()`.

Bazaar runs your Lua functions inside the same crash protection as your hooks. A crash in one turns your plugin off, as a crash in a hook does, and the Lua code that called it gets a Lua error instead of the game crashing. Once your plugin is off, or unloaded, its Lua functions raise a Lua error saying so. Push each one with `PushLuaFunction`, not with Lua's own `lua_pushcclosure`, `lua_pushcfunction` or `lua_register`: Bazaar cannot protect a function that Lua calls directly. A function pushed this way has no upvalues of its own (values Lua keeps with a function): `lua_upvalueindex` reads Bazaar's, so keep what a function needs between calls in a variable of your plugin's.

A Lua error is not a crash: your function raises one with `luaL_error`, and Lua raises one for you when an argument check such as `luaL_checkinteger` fails or Lua code you run with `lua_call` fails. It leaves your function at once, and C++ may skip the clean-up of objects your function holds, such as the memory of a `std::string`. So check the arguments and run Lua code before you create such objects.

The protection has one gap: if your function runs Lua code in protected mode (with `lua_pcall`, or through the game, as when it fires a Lua event) and the game's own code crashes underneath, Lua's record of where to go after an error is left out of date. Bazaar's own Lua error about the crash is then the first to use it, so the game will most likely crash at that point.

## Keeping data in saved games

Bazaar can keep two kinds of data for your plugin in the player's saved games: **values** on players, cities, units and plots, and **data of your own** that your plugin writes when the game saves. Use values for anything that belongs to one player, city, unit or plot, and your own data for the rest, such as totals for the whole game. The template does both.

Bazaar stores the data under your mod's ID, the GUID on the `.civ5proj`'s `<Guid>` line, and your plugin ID, the first argument of your description line, so changing either ID loses the data in saves made before. Keep your plugin ID the same forever, for that reason. Bazaar refuses a plugin when one above it in the load order has the same mod ID and plugin ID, and the Plugins screen indicates why.

A Lua mod keeps data in saves through the game's own store, `Modding.OpenSaveData()`, as Firaxis's scenarios do. A plugin with a Lua part can use it too, but nothing in Lua runs just before the game saves: the Lua part must write its data every time it changes, and after a load your C++ code has none of it until the Lua part hands it over. Values and data of your own have neither problem.

### Values

A value is a named piece of data on every object of one kind: every player, every city, every unit or every plot. You declare it once, with its type and its starting value, and then read and set it for any object. These are the template's pieces:

```cpp
static CivValue<CvPlayer, int> s_turnsStarted;

// in CivPluginEntry:
if (!s_turnsStarted.Declare(host, "TurnsStarted", 0, CIV_VALUE_PUBLISHED))
	Log("could not declare the value TurnsStarted");

// in BeforeDoTurn, where player is the CvPlayer whose turn starts:
s_turnsStarted.Set(player, s_turnsStarted.Get(player) + 1);
```

- **`CivValue<CvPlayer, int>`** is a value of type `int` on every player. The first type in the angle brackets is the kind of object: `CvPlayer`, `CvCity`, `CvUnit` or `CvPlot`. The second is the value's type, one of C++'s simple types or text. Bazaar keeps each value in one of four forms, wide enough that it reads back exactly as it was set:
  - a 32-bit whole number, for `bool`, `char`, `short`, `unsigned short`, `int`, `long` and enums such as `UnitTypes`;
  - a 64-bit whole number, for `unsigned int`, `unsigned long`, `__int64` and `unsigned __int64`;
  - a decimal number, for `float` and `double`;
  - text, for `std::string`, up to its first null character (the invisible character with byte value 0, not the digit 0), if it has one.

  A struct cannot be a value: use one value for each of its members, or your own data.
- **`Declare(host, name, start, flags)`** works only in `CivPluginEntry`. The name must differ from your plugin's other values. `start` is what the value reads as on an object it was never set on. The flags are optional: `CIV_VALUE_PUBLISHED` lets other plugins and Lua read the value, though only your plugin can change it, and `CIV_VALUE_CARRIES_OVER` copies it when the game replaces a unit or city, as described below. For both, write `CIV_VALUE_PUBLISHED | CIV_VALUE_CARRIES_OVER`. `Declare` returns `false` when Bazaar refused the value, and `Bazaar.log` says why; the value then reads as zero or empty.
- **`Get(object)`** returns the value on that object, and **`Set(object, value)`** sets it, once `CivPluginEntry` has returned. On a null object, `Get` returns the starting value and `Set` does nothing. `Set` returns `false` when it set nothing.

Bazaar saves and loads the values with the game, and in a new game every value starts at its starting value. When a unit or city is gone, its values are dropped the next time the game saves.

**Carrying over.** The game sometimes replaces a unit or city with a new one, with a new ID: when a unit upgrades, is captured or is given away, or when a city is captured, for example. Without the flag, the new one starts with fresh values. With `CIV_VALUE_CARRIES_OVER`, Bazaar copies the value to the new one, or sets the new one's back to its start if the old one never had it set, at every replacement that the hand-placed hooks `UnitReplaced` and `CityReplaced` announce; `hand-placed-hooks.md` lists them, and the few the game makes with no link to the old unit. The hooks run after the copy and give the old unit's or city's owner, so to keep a value through some replacements only, such as an upgrade but not a capture, compare that owner with the new one's and set the value back to its start when they differ. A plugin that replaces one of the functions these hooks sit in, without calling `original`, stops the copy too, so Bazaar holds back one of the two plugins, as it does for a hand-placed hook (see [What a replacement skips](#what-a-replacement-skips)).

**Reading another plugin's values.** A plugin can read a value that another plugin published, with `Find` in place of `Declare`:

```cpp
static CivValue<CvPlayer, int> s_theirTurns;

// in CivPluginEntry:
s_theirTurns.Find(host, "<the other mod's ID>", "<the other plugin's ID>", "TurnsStarted");
```

The arguments are the other plugin's mod ID (the GUID on its `.civ5proj`'s `<Guid>` line, without braces), its plugin ID, and the value's name. The kind of object must match the declaration, and the type must be kept in the same form, so a value declared as an `int` can be found as a `long`. You can call `Find` in `CivPluginEntry` or any time later. It returns `false` when there is no such published value. While plugins load, the plugins below yours in the load order are not loaded yet, so in `CivPluginEntry` it finds only the values of plugins above yours. In `CivPluginAllLoaded` and any time after that, it finds the values of every loaded plugin, including the plugins below yours. When your plugin depends on the other one with `CIV_DEPENDS_ON`, Bazaar loads yours below the other plugin, so `Find` finds its values even in `CivPluginEntry`. Setting a found value sets nothing, returns `false` and is logged.

**Reading values from Lua.** Lua code can read published values with `Game.GetPluginValue(modId, pluginId, name, first, second)`. `first` and `second` name the object: a player's ID alone, a city's or unit's owner and ID, or a plot's x and y. It returns `nil` when no loaded plugin publishes a value of that name. Lua keeps every number as a decimal, so whole numbers come back exact up to about 9 million billion (2 to the power 53). Lua's `print` shows only 14 digits of a number; `string.format("%.0f", n)` shows them all. `true` and `false` come back as 1 and 0, so compare with `== 1`: Lua counts 0 as true. A unit or city that is gone has no values, so its reads return `nil` too.

```lua
local turns = Game.GetPluginValue("<the mod's ID>", "<the plugin's ID>", "TurnsStarted", Game.GetActivePlayer())
```

### Data of your own

For data that is not on one player, city, unit or plot, register a save function and a load function. These are the template's:

```cpp
// Runs at every save, one of them on another thread, so it must not use Lua.
static void SaveData(void* saving)
{
	CivSaveWriter writer(s_host, saving);
	writer.WriteInt(s_notifications);
}

// Runs when a game starts or a save loads; data is null when there is none.
static void LoadData(const void* data, int size)
{
	CivSaveReader reader(data, size);
	s_notifications = reader.ReadInt(0);
}

// in CivPluginEntry:
Check(host->RegisterSaveData(host->pluginIndex, &SaveData, &LoadData), "save data");
```

- Register them once, in `CivPluginEntry`. `RegisterSaveData` returns 0 when it worked, 1 when the save or the load function is missing, and 4 when it is called outside `CivPluginEntry` or a second time.
- **The save function** runs each time the game saves. Write your data with `CivSaveWriter`: `WriteInt` for a whole number, `WriteText` for a `std::string`, and `Write(pointer, size)` for any bytes. One save, the autosave as a game starts, runs on a thread of its own, so the save function must not call Lua.
- **The load function** runs when a game starts and when a save loads. In a new game it runs before the map and the players are set up, so use it only to reset your plugin's own data. It gets back exactly what your save function wrote, or a null `data` and a `size` of 0 when there is none: in a new game, or a save made without your plugin. Either way, replace whatever your plugin held from the game before, as the template does by reading 0 when there is nothing to read.
- **`CivSaveReader`** reads in the order you wrote. `ReadInt` and `ReadText` each take a fallback, which they return once the data runs out, and `Read(pointer, size)` returns `false` then. So a newer release of your plugin can add data at the end and still load the saves of an older one.

### Saves and your plugin's releases

- Bazaar leaves the data of a plugin that is not running unchanged in each save, and the plugin's values too, except the values on units and cities that are gone. But a game saved while your plugin was not running does not run your plugin when it loads (see [What a save keeps of the plugins](#what-a-save-keeps-of-the-plugins)).
- If a release renames a value or changes its type, the old value stays in saves, but your plugin no longer sees it: the new one starts from its starting value.
- If a release can no longer read the saves of an older one, raise `<MinCompatibleSaveVersion>` in the `.civ5proj` to the oldest mod version whose saves it can read, so the game knows which saves it can load.

### What a save keeps of the plugins

Every saved game stores the list of the plugins that were running when the game was saved, in load order, with the value of each of their settings and the pairs of plugins that the player chose to use together although those plugins conflict. A setting that Bazaar switched off is stored as off. Bazaar writes this list into the save's setup part, which the game reads before it reads the game's data, so the save's plugins are already running before any of the game's data is read.

When a save loads, Bazaar loads the save's plugins, in the save's order, with the save's settings, whatever the player has skipped, reordered, or chosen on the Plugins screen since. Every other plugin of the switched-on mods is skipped for that game, including a plugin installed after the game started: such a plugin is not part of that game.

A plugin that was not running when the game was saved, such as one that the player skipped, one that declined to load, or one that Bazaar turned away, is not in the save's list, so it does not run when that save loads. The plugin's data in the save is still left unchanged, and so is the data of its stored values, except the values on units and cities that are gone.

A setting that the save does not have, such as one that a later build of your plugin added, takes the player's choice for it from the Plugins screen, or its starting value when the player chose none. A value in the save for a setting that your plugin no longer lists is ignored.

Loading a save also sets the player's plugin list to match the save, so a new game started afterwards uses the same plugins and settings. When that changes which plugins run, their order or their settings, a notification in the game says so.

If a plugin that a save uses does not load when the save loads (for example its entry function declines, it crashes while loading, or its DLL is gone), Bazaar's pop-up names the plugin and sends the player back to the main menu, the game is not autosaved, and Bazaar.log says which plugin did not load and why. The player's plugin list stays as it was.

Bazaar finds a plugin in a save by its mod's ID and its plugin ID, and a setting by its name. Changing any of these loses that plugin's place, its data, or that setting's value in older saves. So once your plugin has shipped, keep its mod ID, its plugin ID, and the names of its settings and their choices the same.

## Calling another plugin's functions

A plugin can publish some of its functions for other plugins to call through Bazaar. A plugin that works out how close each player is to a victory, for example, can share that, so other plugins need not work it out again. Publish a function in `CivPluginEntry`:

```cpp
static int TurnsToVictory(int player)
{
	return s_turnsToVictory[player];
}

// in CivPluginEntry:
CivPublishFunction(host, "TurnsToVictory", &TurnsToVictory);
```

- **`CivPublishFunction(host, name, &function)`** works only in `CivPluginEntry`, and the name must differ from your plugin's other published functions. It returns 0 when it worked; otherwise `Bazaar.log` says why.
- The function must be a plain function, not a method of a class, and can have up to four parameters.
- Other plugins find your functions by your mod's ID and your plugin ID, as they find your values. Each plugin of your mod needs a plugin ID of its own. Bazaar refuses a plugin when one above it in the load order has the same mod ID and plugin ID.

Another plugin calls it through `CivFunction`:

```cpp
static CivFunction<int (int)> s_turnsToVictory;

// in CivPluginEntry, CivPluginAllLoaded, or any time later:
s_turnsToVictory.Find(host, "<the other mod's ID>", "<the other plugin's ID>", "TurnsToVictory");

// wherever you need it:
bool called = false;
const int turns = s_turnsToVictory.Call(player, &called);
```

- **`CivFunction<int (int)>`** is another plugin's function that takes an `int` and returns an `int`. In the angle brackets goes the function's type: what it returns, then the types of its parameters in parentheses. `CivFunction<void (int, const char*)>` is one that takes an `int` and a C string and returns nothing.
- **`Find(host, modId, pluginId, name)`** takes the same arguments as a value's `Find` and follows the same load-order rule: in `CivPluginEntry` it finds only the functions of plugins above yours, and in `CivPluginAllLoaded` or any time after that it finds the functions of every loaded plugin, including the plugins below yours. When your plugin depends on the other one, Bazaar loads yours below the other plugin, so `Find` finds its functions even in `CivPluginEntry`. It returns `false` when there is no such function. The type must match the published function's exactly, so one published as `int (int)` is not found as `long (int)`.
- **`Call(arguments, &called)`** runs the function and returns its result. When the function did not run, `Call` returns zero, `false` or a null pointer, and sets `called` to `false`: when `Find` found nothing, when the other plugin is off or already unloaded, or when the function crashed. `&called` is optional.

Keep in mind:

- Call other plugins only this way, never by loading their DLL and calling into it yourself. Then a crash counts against the plugin that crashed, not yours, and a call to a plugin that is off or unloaded doesn't run.
- A crash in a published function counts as a crash of the plugin that published it, even when the caller handed it something bad, such as a pointer to a unit that is gone. See [When something goes wrong](#when-something-goes-wrong).
- Bazaar tells types apart by their names. A type of your own, such as a struct, matches any type of the same name, so both plugins must build with the same definition of it, such as from a header the publisher shares. If the type changes, publish the function under a new name.
- If your plugin cannot work without the other one, declare a dependency on it with `CIV_DEPENDS_ON(modId, pluginId)`. Bazaar then loads your plugin below the other one, so that `Find` finds the other plugin's functions in `CivPluginEntry`. Bazaar refuses your plugin when the other one isn't loaded, and turns your plugin off when the other one stops working. If your plugin can work without the other one, check `called` after each call, or what `Find` returns, and carry on without the other plugin's answer. To find the other plugin's values and functions wherever the other plugin sits in the load order, call `Find` in `CivPluginAllLoaded` rather than in `CivPluginEntry`. If your plugin finds that it cannot work at all, return `false` from `CivPluginAllLoaded`. For instance, your plugin works with either of two other plugins and finds neither of them, so it returns `false`.
- A function runs on the thread of the plugin that calls it. If a plugin calls it from its save function, it runs on the game's save thread, where it must not use Lua.
- Plugins unload from the bottom of the load order up, so a call from your `CivPluginShutdown` to a plugin below yours does not run.

## Using VMC's events and options

Bazaar includes whoward69's Various Mod Components (VMC), another mod that brings its own version of the game's code. The game can use only one such version, so VMC could not be on alongside Bazaar. Built in, its extra Lua events, Lua functions and options keep working, and so do mods made for VMC. It also means that a change that only needs one of VMC's events can be a plain Lua mod, with no plugin at all.

The code is inside Bazaar's DLL, so it is there whenever Bazaar is on. VMC's database files, which hold the options, are a separate mod, "Bazaar - VMC Bootstrap (required)", which the game turns on before Bazaar. It is separate, and uses VMC's own mod ID, so that mods made for VMC load after it, as they would with VMC itself.

Every VMC event starts switched off. To use one, switch it on in your mod's SQL. Switching on a VMC event changes the game's database, so your mod adds an SQL file. Put the SQL file in the `mod` folder, and list it in the `.civ5proj` with a `<Content>` entry, a copy of the DLL's entry with the SQL file's name. Then add an action to the `.civ5proj`'s `<ModActions>` element, which is empty in the template, so that the game runs the file when the mod is switched on:

```xml
<ModActions>
  <Action>
    <Set>OnModActivated</Set>
    <Type>UpdateDatabase</Type>
    <FileName>ScoreDoubler.sql</FileName>
  </Action>
</ModActions>
```

The template's mod is already set to affect saved games, which a mod that changes the database must be. Put the SQL that switches on the event in that file, for example:

```sql
UPDATE CustomModOptions SET Value = 1 WHERE Name = 'EVENTS_PLAYER_TURN';
```

The Bootstrap's `CustomModOptions.xml` lists every option by name. This line only works if it runs after the Bootstrap has added the options. The template's dependency on Bazaar takes care of that: Bazaar needs the Bootstrap, so the game turns the Bootstrap on first, and your mod, which needs Bazaar, after both. (Mods made for VMC itself reference VMC's mod ID instead, which works too.)

## Using the game's code

Your plugin can call any function the game's headers declare, use the game's global variables and static member variables, and read and change public members, as the game's own code does. `GC` and `gDLL` (the game's two global objects) and `GET_PLAYER` and `GET_TEAM` (which return a player or a team by ID) work in a plugin just as they do in the game's code; the template uses `GC` and `GET_PLAYER`. Private and protected members cannot be reached from a plugin yet. Some useful calls:

| Code | What it gives you |
|---|---|
| `GC.getGame()` | the game in progress |
| `GC.getGame().getActivePlayer()` | the active player's ID, a `PlayerTypes` value |
| `GC.getGame().getGameTurn()` | the current turn number |
| `GET_PLAYER(id)` | a reference to the player with that ID |
| `GET_PLAYER(id).getNumCities()` | that player's number of cities |
| `GET_TEAM(id)` | a reference to the team with that ID (a `TeamTypes` value) |
| `GC.getBuildingInfo(building)` | a pointer to a building's details, or null for an invalid `BuildingTypes` value; `->GetDescription()` on it gives the building's name, already translated into the game's language |
| `self->getName().c_str()` | in a hook on a `CvCity` method, the city's name as a C string, for a log line |

`GET_PLAYER` and `GET_TEAM` return references, so their members are reached with `.`; pointers such as `self` use `->`.

### Culture and faith in hundredths

Bazaar 0.6 stores culture and faith in hundredths, as the game already stores gold, production, and science. A fraction of culture or faith now carries over from one turn to the next, so a city that makes 3 culture with a +25% modifier now gets 3.75 culture a turn, instead of the 3 that the game gave it before. This changes how the game plays, on purpose.

The amounts that are now in hundredths are a player's stored culture and stored faith, the totals of culture and faith that the player has ever generated, a city's stored culture (the culture that grows its borders), and the culture and faith per turn of a player and of a city. The game's C++ functions that read or change these amounts now have `Times100` at the end of their names, and take and return hundredths. For example, `GET_PLAYER(id).getJONSCultureTimes100()` returns 1234 when the player has 12.34 culture, and `GET_PLAYER(id).ChangeFaithTimes100(150)` gives the player 1.5 faith. In C++, only the `Times100` versions of these functions exist, so a plugin that uses a name without `Times100` fails to compile, instead of its culture and faith numbers being 100 times off. The totals of culture and faith that the player has ever generated are 64-bit integers (`long long` in C++).

In Lua, the culture and faith methods keep their original names and read and change whole numbers, so the game's screens and existing Lua mods work as before. Each Lua method that reads or changes stored culture or faith, or that reads a culture or faith per turn that can have a fraction, now has a partner whose name ends in `Times100` and that reads or changes hundredths, such as `Player:GetJONSCultureTimes100()`, `Player:ChangeFaithTimes100(150)`, and `City:GetJONSCulturePerTurnTimes100()`. A whole-number Lua method that sets an amount, such as `Player:SetFaith(n)`, sets the faith to exactly n and drops the fraction that the player had. A whole-number Lua method that changes an amount, such as `Player:ChangeFaith(n)`, keeps the fraction. `Player:GetTotalJONSCulturePerTurn()` returns the sum of the whole-number parts that the game's top panel lists, so it can be lower than the culture that the player actually gets each turn. `Player:GetTotalJONSCulturePerTurnTimes100()` returns the culture that the player actually gets each turn, in hundredths.

## Porting a big mod as several plugins

A big DLL mod can become several plugins that ship together in one mod. Put what the parts share in a core plugin: the values that the other plugins read, and the functions that they call. Make every other plugin depend on the core with `CIV_DEPENDS_ON("", "core")`, where the empty mod ID names your own mod.

```cpp
// in the core plugin
CIV_PLUGIN_DESCRIPTION("core", "My Port: Core", "1.0");

// in another plugin of the port
CIV_PLUGIN_DESCRIPTION("units", "My Port: Units", "1.0")
    CIV_DEPENDS_ON("", "core");
```

Each plugin of the port is its own Visual C++ project (a `.vcproj` file) in the `src` folder. `build.cmd` builds every project in `src`, in the order of their file names, and copies each project's DLL from `src\out` into the `mod` folder. To add a plugin, copy the template's `.vcproj` in `src` under a new name, such as `src\Units.vcproj`. In the copy, change the project's name (the `Name` and `RootNamespace` lines) to the new file name, give it a new GUID on the `ProjectGUID` line (PowerShell's `New-Guid` makes one), change the DLL's file name in Output File, and list the new plugin's own `.cpp` files in place of the template's. The new plugin's `.cpp` file has its own `CIV_PLUGIN_DESCRIPTION` line with a plugin ID of its own. Then, in the `.civ5proj`, add a `<Content>` entry for the new DLL, a copy of the existing DLL's entry with the new DLL's file name.

Because every part depends on the core, another mod's plugin can conflict with your whole port by naming the core. When Bazaar refuses the core, it refuses every part that depends on the core too. Another mod's plugin can conflict with one part by naming that part instead.

Give all of your port's event names the port's tag, so that they stay apart from other plugins' event names. See [Records after the description line](#records-after-the-description-line) for the records themselves.

A player can still skip one part on the Plugins screen.

## Testing a new build

Windows does not let you replace a DLL while the game has it loaded. So each time you try a new build, close the game, then run `play.cmd` again: it builds the new version and starts the game with it.

## What build.cmd checks

After building, `build.cmd` checks the package in `Packages\` for mistakes that would keep Bazaar from loading the plugin. If it finds any problems, it deletes the package so it can't be uploaded by mistake, and stops:
- Windows' `tar.exe` must be able to unpack the package.
- The package must hold exactly one mod description (a `.modinfo` file).
- The mod description must be valid XML and have a `<Mod>` element.
- A mod that changes the game's database must be set to affect saved games, and a mod that holds plugins must be set to affect saved games too (see [Publishing](#publishing)).
- Every database update that is written in XML must be valid XML.
- Every DLL in the package must be a 32-bit DLL.
- The package must hold at least one DLL that stores the version of Bazaar's plugin API, because that is how Bazaar finds the plugin. The `CIV_PLUGIN_DESCRIPTION` line in the plugin's code stores the version in the DLL.
- Each DLL that stores the version is a plugin DLL, and must be among the mod's files. A plugin DLL may sit in a subfolder of the mod.
- The package must hold every DLL that a project in `src` builds. `build.cmd` reports a DLL that a project builds but the package lacks, which means that the DLL's `<Content>` entry is missing from the `.civ5proj`.
- Each plugin DLL's stored version and release number must be the same as those of the SDK that `build.cmd` used. `build.cmd` also checks that each plugin DLL has a description that is no longer than 65535 bytes and that Bazaar can read: an ID and a name that aren't empty, and a version, each given once. `build.cmd` also checks each record: a dependency or conflict record needs a plugin ID and exactly its two fields, and an event record needs a name and no extra tab.
- No two of the mod's plugin DLLs may have the same plugin ID, comparing the IDs without regard to upper and lower case, as Bazaar compares them. Two copies of one DLL in two folders of the package count as two DLLs with the same plugin ID.

`build.cmd` also issues a warning, but will still build, when the project still has the template's mod ID, name, author, or description. Two mods with the template's mod ID would be treated as a single mod by the game, and Bazaar would mix their saved data.

A mod can be a plugin and a Lua mod at the same time, with Lua files living beside the plugin's DLL. Build such a mod from the plugin template, because only the plugin template's `build.cmd` builds the DLL and checks which plugin API version the DLL stores.

## Checking your plugin in the game

`check.cmd`, in your plugin's folder, builds the plugin and then plays `checks.toml` in Civilization V with nobody at the keyboard. It starts the game through Steam, switches on your mod and the mods it needs, and plays the steps `checks.toml` lists. The template's steps start a small game, end a turn, and check that the plugin loaded, logged the start of the turn, and answers `Game.TemplateHello()`. Every run also fails if a plugin stops working or `Lua.log` has a Lua error. Afterwards it closes the game and puts back everything it changed, MODS included. Run it from a Command Prompt; for the template, a run takes two or three minutes.

Change `checks.toml` to check what your plugin does. `bazaar_check\README.md`, beside it, lists what a checks file can do and what a run, or `play.cmd`, needs: Python 3.11 or newer, the game's tuner port and logging switched on in its `config.ini`, and DirectX 11 chosen in Steam.

## When something goes wrong

- **`Bazaar.log`**, in `Documents\My Games\Sid Meier's Civilization 5\Logs`, lists each plugin Bazaar loaded or did not load, with the reason, and every crash. The template's `Check` also logs there any hook that could not be registered. Bazaar empties the file each time Civilization V starts, so copy the file before you restart the game if you need the old lines.
- **The Plugins screen** shows each plugin's status:
  - Loaded;
  - Not loaded, with the reason:
    - the plugin declined to load ("Declined to load.", when its entry function returns false);
    - the plugin declined to load once every plugin had loaded ("Declined to load once every plugin had loaded.", when its `CivPluginAllLoaded` returns false);
    - Windows could not load the file, such as when a DLL that the plugin uses is missing (the screen gives Windows' error number, such as error 126);
    - the DLL has no `CivPluginEntry` function;
    - the plugin is listed more than once;
    - the plugin could not be shut down safely earlier, so it stays off until Civilization V restarts;
    - the plugin was built for a newer version of Bazaar or a later release of this version;
    - the plugin was built for an older version of Bazaar (the screen says to rebuild the plugin with this version's SDK);
    - the plugin has no description or a description that Bazaar can't read;
    - the plugin has the same plugin ID as a plugin of the same mod above it;
    - a plugin that it depends on isn't loaded;
    - it or a plugin above it declared a conflict between the two;
    - it fires an event that a plugin above it fires too, or that the game's code, VMC or Bazaar fires;
    - the mod does not affect saved games (see [Publishing](#publishing));
    - it conflicts with another plugin over a function (the screen offers "Use both anyway");
  - Turned off after a crash;
  - Skipped: the player unchecked it.
- **If your plugin crashes inside a hook, a Lua function or a published function,** Bazaar turns it off and ends the game. A pop-up in the middle of the screen names your plugin and tells the player they will be returned to the main menu, since the game may now be damaged; until then the game is not saved. A common cause is a hook whose parameters do not match the game's function. `Bazaar.log` then says where it crashed: what memory it touched, and the call stack, innermost first. Each line gives the DLL and an offset into it, such as `MyPlugin.dll+0x00001A2B`. On the machine you built the plugin on, while the `.pdb` file the build wrote is still where the build put it, the line also names the function and the source line, such as `(BeforeDoTurn, MyPlugin.cpp line 42)`. Without the `.pdb`, as on a player's machine, the call stack may skip some calls, but its first line is always where the crash happened.
- **If your replacement crashes,** the game's own version of the function runs in its place, on top of whatever your replacement had already changed. That lasts only until the player closes the pop-up, and nothing is saved in between.
- **Bazaar catches only crashes.** A plugin that damages the game's state without crashing goes unnoticed.

## Publishing

1. Raise your mod's version, the `.civ5proj`'s `<ModVersion>`, to a whole number above the one in your last release. The game tells two versions of a mod apart only by this number, and the package's name includes it, such as `(v 2)`. Set your plugin's version, the third argument of the plugin's description line near the top of the plugin's `.cpp` file, such as the `1` in `CIV_PLUGIN_DESCRIPTION("TemplatePlugin", "Template Plugin", "1");`, to what you call the release, such as `1.2.0`.
2. Add a section for the release to the top of `CHANGES.txt`, saying what changed.
3. Keep the sentence "Runs on Bazaar 0.6.x." in `workshop-description.txt`: it tells players which Bazaar version your plugin needs.
4. Run `build.cmd`. The package is in `Packages\`, such as `Packages\Score Doubler (v 2).civ5mod`.
5. Share the package in `Packages\` wherever you share your files, such as your project's GitHub releases. Use `workshop-description.txt` as the plugin's description and your `CHANGES.txt` section as the release's notes. For a later release, add the new package in the same place.
6. Link to the matching Bazaar release on Bazaar's Releases page, so that players can find the version of Bazaar that your plugin depends on.

The template marks the mod as affecting saved games (`<AffectsSavedGames>` in the `.civ5proj`). Keep it that way. A save lists the mods marked this way, and when someone loads it, the game switches on only those mods. Bazaar loads your plugin only when your mod is among them, so without the mark, a game loaded from a save would lack your plugin. Mods that change nothing in the database, such as ones that only add keyboard shortcuts, are not affected and can be added or removed freely. `build.cmd` stops on a package that changes the game's database or holds plugins without being marked as affecting saved games, and Bazaar refuses to load a plugin whose mod lacks that setting.

To keep your plugin's own data in saved games, see [Keeping data in saved games](#keeping-data-in-saved-games).

## Advanced

Most plugins can leave this part until one of these comes up.

### Bazaar versions

A Bazaar version is the first two numbers of a release, such as 0.5 or 0.6. Within a version, a later release may add to what plugins use, such as a new hook, but never removes or changes it, so a plugin built for one release runs on that release and every later release of the same version, and Bazaar refuses it on an earlier one. A new version, such as 0.6, may change or remove what plugins use, so a plugin needs a new build for each version that it runs on. 0.6, 0.7 and 0.8 come out on GitHub only, for people who want to try what's coming. The Steam Workshop has 0.5.x, and will then get 1.0.

Each Bazaar version is a separate mod in the game, with its own mod ID, and it blocks the earlier versions, so only one can be on. Your mod's dependency on Bazaar, in its `.civ5proj`, names the mod ID of the version your mod is made for, and the game turns your mod on only when that Bazaar is on. So a plugin made for 0.5 can't be turned on with Bazaar 0.6, and a game saved with Bazaar 0.5 loads only with Bazaar 0.5. The template already depends on its own version. Each version's mod ID:

| Bazaar version | Mod ID |
|---|---|
| 0.5 | `b829cadb-b570-46c5-a0ba-419434eb6398` |
| 0.6 | `f2719381-da26-4a86-8d2e-5fd533a77ba9` |

Bazaar's plugin API has a version with three numbers in `CivPluginApi.h`. The first two, `CIV_HOST_API_MAJOR` and `CIV_HOST_API_MINOR`, match the Bazaar version the SDK is for. The third, `CIV_HOST_API_RELEASE`, is the release number: the oldest release of that version that has everything the SDK has. For example, if 0.6.3 adds a hook and 0.6.4 only fixes bugs, the SDK for 0.6.4 has release number 3, so a plugin built with that SDK stores 0.6.3 as its version and runs on 0.6.3 and every later 0.6.x release. The SDK for Bazaar 0.5 has no release number. The template's description line `CIV_PLUGIN_DESCRIPTION("TemplatePlugin", "Template Plugin", "1");` stores both the version of the plugin API that your plugin was built against and the release number. Every plugin needs that line, written once, outside any function, in one of its `.cpp` files.

Bazaar reads the version and the release number from your DLL file before running any of your plugin's code, and refuses a plugin that was built for another version of Bazaar, older or newer. When a plugin was built for another version, Bazaar's log (`Bazaar.log`), the Plugins screen, and a notice in the game name the version that the plugin was built for and the version of the running Bazaar, and when a plugin was built for an older version they also say to rebuild the plugin with the running Bazaar's SDK. Bazaar also refuses a plugin that was built for a later release of its own version. When a plugin was built for a later release, the log, the Plugins screen, and the notice name the release that the plugin needs. When Bazaar loads a plugin, its log line names all three numbers, such as "built for API 0.6.3". Because Bazaar reads the version from the file first, a plugin that was built for a newer Bazaar and uses functions that the running, older Bazaar lacks is refused by its version before Windows ever tries to load it, so the player sees the version message instead of the Windows error that the missing functions would otherwise cause. A DLL that doesn't store the version of the plugin API isn't a plugin, so Bazaar doesn't load it and the Plugins screen doesn't list it. A DLL that has the version but no release number counts as built for its version's first release.

### A build for a new Bazaar version

When a new Bazaar version comes out, your plugin needs a build for it, and players who stay on the older version keep the build they have. Make each build from its own branch or checkout:

1. Make a branch or checkout for the new version, get that version's SDK, and copy its template's `build.cmd`, `bazaar-build.ps1`, `play.cmd`, `check.cmd` and `bazaar_check` folder into your project.
2. In the `.civ5proj`, change the dependency on Bazaar to the new version's mod ID, from that SDK's guide. Give the mod a new mod ID, on the `<Guid>` line, and a name that includes the version, such as "Score Doubler (Bazaar 1.0)". The game keeps each mod in a folder named after its name and mod version, so with the same name, the two builds could land in the same folder. In `workshop-description.txt`, put the new version in the sentence "Runs on Bazaar 0.6.x.".
3. Fix whatever no longer compiles, then build and test. The new build's mod versions can start wherever you like.
4. For a version on the Steam Workshop, upload the build as a new Workshop item, list that version's Bazaar under Required Items, and leave the old item up, so games started on the older version keep your plugin. For a version that isn't on the Workshop, such as 0.6, share the package wherever you share files, such as your project's GitHub releases.

Other plugins that find yours by its mod ID, to call your functions or read your values, need your new mod ID in their builds for that version.

### Cleaning up: CivPluginShutdown

Most plugins do not need this. If your plugin starts threads, opens files or opens sockets, export a second function, `CivPluginShutdown`, and close them there. The template's only writes to the log:

```cpp
PLUGIN_EXPORT void CivPluginShutdown()
{
	Log("shutting down");
}
```

Bazaar calls it before it unloads your plugin: when the player goes back to the main menu, or reloads the plugins from the Plugins screen. Bazaar removes your hooks itself.

Bazaar also calls it when your plugin crashed or was refused after `CivPluginEntry` ran, so it must work even if `CivPluginEntry` stopped partway.

If one of your threads is still running when it returns, Bazaar leaves your DLL in memory, because unloading it would crash that thread, and your plugin stays off until Civilization V restarts. The same happens if `CivPluginShutdown` itself crashes.

### Functions that return a reference

A few functions return a reference to an object the game already holds, rather than a value. In `CivHooks.h`, their return type ends in `&`, which marks a reference:

```cpp
struct CvPlayer_getHandicapInfo { enum { ID = 7473 }; // CvHandicapInfo& CvPlayer::getHandicapInfo() const
	typedef CvHandicapInfo & (*Original)(const CvPlayer *);
	typedef bool (*Before)(CivHookCall&, const CvPlayer *, CvHandicapInfo*&);
	typedef void (*After)(const CivHookCall&, const CvPlayer *, CvHandicapInfo*&);
	typedef CvHandicapInfo & (*Replace)(Original, const CvPlayer *);
};
```

This one returns a reference to a `CvHandicapInfo`, the player's difficulty settings. A reference cannot be null and cannot be pointed at another object later, so `result` cannot be one. Instead, for these functions `result` is a pointer to the object, passed by reference so that your hook can change it. C++ writes that as `CvHandicapInfo*& result`, a reference to a pointer to a `CvHandicapInfo`, which is the type that `CivHooks.h` spells out in its `Before` and `After` typedefs:

```cpp
static void AfterHandicap(const CivHookCall& call, const CvPlayer* self, CvHandicapInfo*& result);
```

- In an after-hook, `result` points at the object the function returned. To make the caller get a different object, point `result` at it: `result = &otherObject;` (`&` before a name takes its address).
- In a before-hook, `result` starts as null. To veto the call, the hook must also point `result` at an object to return, because a reference has to refer to something. If the hook returns `true` while `result` is still null, Bazaar ignores the veto, as if the hook had returned `false`, and the before-hooks after this hook run. One of those later before-hooks can still veto the call properly, by setting `result` and returning `true`, so the replacement and the game's function do not run. If none does, the replacement runs if a plugin has one, otherwise the game's function. The after-hooks run either way, and see `call.vetoed` false unless a later before-hook vetoed properly. The first time each before-hook returns `true` while `result` is null, Bazaar writes one line to the log file `Bazaar.log`, naming the plugin and the function.

## Word list

- **After-hook**: a hook that runs after the game's function, and can read and change its return value.
- **Before-hook**: a hook that runs before the game's function, and can change the parameters or veto the call.
- **`call`**: a before-hook's and after-hook's record of the call, a `CivHookCall` passed first, with a `vetoed` field that is true in an after-hook when a before-hook vetoed the call, and a `note` field that carries a value from a before-hook to the same plugin's after-hooks on the same call.
- **The game's code**: the game's core DLL, `CvGameCore_Expansion2.dll`. Bazaar replaces it.
- **Hand-placed hook**: a fixed spot inside the game's code where Bazaar calls plugins. Each is either a question or an announcement.
- **Hook**: a function of yours that Bazaar calls before, after or instead of one of the game's functions.
- **Hook point**: a game function you can hook, as `CivHooks.h` lists it, with its ID and the types of its hooks.
- **Load order**: the order of the plugins on the Plugins screen, top first.
- **`original`**: a replacement's first parameter, a function pointer to the game's own version of the function.
- **Plugins screen**: the screen Bazaar puts in place of Advanced Setup, where the player orders, skips and reloads plugins.
- **Published function**: a function a plugin offers for other plugins to call through Bazaar.
- **Register**: tell Bazaar, in `CivPluginEntry`, which of your functions to call and when.
- **Replacement**: a hook that runs instead of the game's function. Only one plugin can replace a given function.
- **`result`**: a reference to the game's function's return value, passed last to before-hooks and after-hooks.
- **`self`**: the object a method was called on (C++'s `this`), passed after `call` in a before-hook or an after-hook, and after `original` in a replacement.
- **Value**: a named piece of data that a plugin declares on every player, city, unit or plot, and that Bazaar keeps in saved games.
- **Veto**: what a before-hook does by returning `true`: the game's function does not run.
- **VMC**: whoward69's Various Mod Components, which Bazaar includes: extra Lua events, Lua functions and options.

## C++ notation used in this guide

| Notation | Meaning |
|---|---|
| `T*` | a pointer to a `T` |
| `const T*` | a pointer to a `T` that cannot be changed through it |
| `T&` | a reference to a `T` |
| `T*&` | a reference to a pointer to a `T`: whoever has it can change where the pointer points |
| `&name` | the address of `name` |
| `p->m` | the member `m` of the object that the pointer `p` points to |
| `r.m` | the member `m` of an object, or of the object a reference refers to |
| `A::b` | the name `b` inside the class or namespace `A` |
| `(T)x` | `x` cast to the type `T`: `(void*)x` is `x` as an untyped pointer, `(PlayerTypes)x` is `x` as a `PlayerTypes` enum value |
| `R (*f)(A, B)` | `f` is a pointer to a function that takes an `A` and a `B` and returns an `R` |
| `typedef R (*Name)(A, B)` | names the function pointer type "pointer to a function that takes an `A` and a `B` and returns an `R`" `Name` |
| `struct N { enum { ID = 5 }; ... };` | a struct `N` holding an enum with one constant, `ID`, whose value is 5, and the declarations in place of `...` |
| `F<A>(x)` | a call to the template function `F`, with `A` in angle brackets choosing what it works on: `CivRegisterAfter<CivHooks::CvPlayer_GetScore>(host, &AfterScore)` registers an after-hook on that hook point |
| `T< A >::Type` | the type `Type` that the template `T` gives for `A` |
| `C<A, B> name;` | a variable `name` of the class that the template `C` gives for `A` and `B`: `CivValue<CvPlayer, int> s_turnsStarted;` is a value of type `int` on every player |
| `R (A, B)` in angle brackets | a function type: a function that takes an `A` and a `B` and returns an `R`, as in `CivFunction<int (int)>` |
| `a \| b` | the flags `a` and `b` together |
| `++x` | adds 1 to `x` |
| `!x` | not `x`: `true` when `x` is `false` |
| `static T name;` outside any function | a variable private to that `.cpp` file, which keeps its value for as long as the DLL is loaded |
| `T name(a, b);` | makes an object `name` of the class `T`, handing `a` and `b` to its constructor |
| `void*` | a pointer to anything; `const void*` is one through which nothing can be changed |
| a signature ending in `;` | a declaration: it names the function and its parameters but has no body. The function still needs its `{ ... }` body |
| `const` after a method | the method does not modify its object |
| `static` on a method | the method belongs to the class, not to an object, so it has no `self` |
| `static` on a function in your file | the function is private to that `.cpp` file |
| `void` | no return value |
| `const char*` | a C string |
| `extern "C" __declspec(dllexport)` | export the function from the DLL under its plain name |
| `#define NAME text` | makes `NAME` stand for `text` wherever the code uses it |
