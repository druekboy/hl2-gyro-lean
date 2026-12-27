HALF-LIFE 2: GYRO LEAN
======================
Lean in Half-Life 2 by rolling your controller, like the Selaco Gyro Lean mod.
Roll right and the camera tilts right, the eye moves out to the right to peek
around cover (stopping at walls), and the weapon tilts with you. Shots come
from where you are peeking.

Built on Mapbase (Source SDK 2013 Singleplayer). Game code: client.dll and
server.dll in bin. Needs a copy of Half-Life 2 on Steam.


CONTROLLER
----------
Alpakka with the Gyro Lean firmware (gyrolean22 or newer), using the same kind
of profile as Selaco: gyro mouse aim, left stick on the gamepad, and gyro roll
("Gyro Axis Z") on the triggers: negative -> left trigger, positive -> right
trigger. The lean slider (Gyro Axis Z sensitivity), the return curve and the
Z tweak all work as in Selaco.

Keys the profile sends are game-specific: rebind them in Options -> Keyboard
to match your profile (or change the profile).


INSTALL
-------
1. Steam -> Library -> Tools: install "Source SDK Base 2013 Singleplayer".
2. Right-click it -> Properties -> Betas (Game Versions & Betas) and choose
   "upcoming". Mapbase-based mods crash on start without this.
3. Put this "gyrolean_hl2" folder in your sourcemods folder:
       C:\Program Files (x86)\Steam\steamapps\sourcemods\gyrolean_hl2
   (make the sourcemods folder if it isn't there; if you have several Steam
   library drives, use the sourcemods folder in Steam's own install folder.)
   The folder must contain gameinfo.txt and bin\client.dll + bin\server.dll.
4. Restart Steam. "Half-Life 2: Gyro Lean" appears in your library.
5. Start it, then New Game. If the chapter list starts the wrong map, open the
   console and type:  map d1_trainstation_01

The console: Options -> Keyboard -> Advanced -> Enable developer console,
then press the ` key.


SETTINGS (console; they are saved)
----------------------------------
glean_enabled 1       1 = lean, 0 = off
glean_swap 0          1 = swap left and right
glean_max 45          largest lean angle (degrees)
glean_fullscale 45    lean at a fully pressed trigger (match the firmware: 45)
glean_deadzone 2      leans smaller than this count as level (degrees)
glean_peek 16         how far the eye moves sideways at full lean (units;
                      the player is 32 units wide; 0 = tilt only)
glean_dip 3           how far the eye drops at full lean (units)
glean_viewroll 1      camera roll per degree of lean (0 = no tilt, -1 = opposite)
glean_weapontilt 1    1 = weapon tilts with the camera, 0 = stays upright
glean_smooth 0        extra smoothing in seconds (the firmware already eases)
glean_unbind 1        keep the triggers unbound so leaning never fires anything
glean_axisscale 1     raw trigger multiplier (see glean_debug)
glean_debug 0         1 = show the trigger axis and lean on screen

The joystick must be on for the lean to read the triggers (the mod's
cfg\autoexec.cfg turns it on: joystick 1).


CHECKS
------
- glean_debug 1, then roll: "trigger axis" should reach about +/-1.000 at a
  full roll. If it stops short (e.g. 0.5), set glean_axisscale to 1 / that.
- If the camera tilts the wrong way: glean_swap 1.
- Leaning fires the gun / does something: glean_unbind 1 (default) removes
  trigger binds every second while the lean is on.
- No lean at all: joystick 1, and the controller must be the first one
  Windows sees.


SOURCE AND LICENSE
------------------
Source SDK 2013 (Valve, non-commercial SOURCE 1 SDK LICENSE) with Mapbase
(see thirdpartylegalnotices.txt). Gyro Lean changes: shared/gyrolean_shared.*,
shared/usercmd.*, shared/baseplayer_shared.cpp, shared/baseviewmodel_shared.cpp,
server/player.cpp, client/in_main.cpp. Free to share, not for sale.
