# MQ2Lockpick

Small MacroQuest C++ plugin that trains Pick Lock by keeping a lockpick item on the cursor and clicking the nearest configured locked door/switch while it is in range.

## Important note

MacroQuest's public door/switch command docs expose door targeting, distance, open state, and clicking, but not a reliable public `Locked` flag. Because of that, this plugin treats configured door IDs as the trusted lockable-door list for each zone. If no IDs are configured, it falls back to the closest closed door/switch in range.

## Install

1. In your MacroQuest source tree, create the plugin from the template:

   ```powershell
   cd plugins
   .\mkplugin.exe MQ2Lockpick
   ```

2. Replace the generated `plugins\MQ2Lockpick\MQ2Lockpick.cpp` with this package's `MQ2Lockpick.cpp`.

3. Build MacroQuest in Visual Studio using Release x64.

4. Put `MQ2Lockpick.ini` next to the plugin INI files, or let the plugin create its own defaults after first load.

5. Load it in game:

   ```text
   /plugin MQ2Lockpick load
   ```

## Use

```text
/lockpick on
/lockpick off
/lockpick status
/lockpick now
/lockpick range 18
/lockpick delay 50
/lockpick item "Lockpicks"
/lockpick addnearest
```

To add a known locked door for the current zone:

```text
/doortarget
/lockpick adddoor ${SwitchTarget.ID}
```

Or add the nearest door in one step:

```text
/lockpick addnearest
```

The plugin will then prefer configured door IDs in the current zone, choose the closest one in range, place the configured lockpick item on the cursor if needed, and click the door.

## Suggested training setup

Stand in front of the locked door you want to train on, target it with `/doortarget`, add it with `/lockpick adddoor ${SwitchTarget.ID}`, then use `/lockpick on`. Keep the range tight so it does not hit unrelated doors nearby.
