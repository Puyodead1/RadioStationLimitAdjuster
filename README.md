# RadioStationLimitAdjuster

ASI plugin for GTA V Enhanced (gen9, build 1.0.1158.x) that raises the radio station limit from 96 to 128.

## Problem
Enhanced keeps every radio station (the wheel stations plus the hidden club, TV, arcade, ... ones) in one array that is sized to 96 entries. The base game with all title-update DLC already registers 79 stations, so add-on radio packs with more than 17 new stations in total write past the end of the array. There is no bounds check: memory gets corrupted and the game crashes later while loading.

## Fix
The array is sized in three places (radio startup, DLC station list merge, DLC station list removal), each setting count = capacity = 96 and allocating 96 * 8 bytes. At startup the plugin finds those sites by byte pattern, checks that all of them point at the same array, and rewrites the 9 immediates to 128 / 0x400. If any site is missing or different, nothing is patched. 128 still fits the 7-bit radio station field the game uses when syncing vehicles online.

Writes `RadioStationLimitAdjuster.log` next to the `.asi`.

## Install
Copy the built `.asi` into the game folder (needs an ASI loader).

## Build
Open `RadioStationLimitAdjuster.sln` in Visual Studio (toolset v145, x64) and build Release, or:

    msbuild RadioStationLimitAdjuster.sln /p:Configuration=Release /p:Platform=x64

Output: `build\Release\RadioStationLimitAdjuster.asi`.

The `SiteTest` configuration builds `build\SiteTest\RadioStationLimitAdjuster_test.exe`, which checks the patterns on a decrypted `GTA5_Enhanced.exe` dump without patching anything:

    RadioStationLimitAdjuster_test.exe <dump.exe>
