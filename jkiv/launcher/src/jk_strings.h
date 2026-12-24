/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* JKIV: every player-visible text (English, design section 2). */
#ifndef JK_STRINGS_H
#define JK_STRINGS_H

#define JK_S_PRODUCT "JKIV"
#define JK_S_VERSION "JKIV 1.00"
#define JK_S_AUTHOR "XxXJoker13XxX"
#define JK_S_OFFICIAL_URL "github.com/Salru13/JKIV"
/* the release badge, top right of every screen (r13): only a verified signed package is official */
#define JK_S_BADGE "Unofficial build"
#define JK_S_BADGE_OFFICIAL "Official Build by " JK_S_AUTHOR
#define JK_S_ROOT "/data/JKIV"
#define JK_S_DIR_GTAIV "/data/JKIV/GTAIV"
#define JK_S_DIR_VC "/data/JKIV/VC"
#define JK_S_LOGS_DIR "/data/JKIV/Logs"

/* pad glyph names used inside sentences */
#define JK_K_CROSS "\xE2\x9C\x95"
#define JK_K_CIRCLE "\xE2\x97\x8B"
#define JK_K_SQUARE "\xE2\x96\xA1"
#define JK_K_TRIANGLE "\xE2\x96\xB3"

/* loader */
#define JK_S_L_STARTING "Starting the game..."

/* home */
#define JK_S_G_IV "GTA IV 1.0.8.0"
#define JK_S_G_VC "VICE CITY NEXTGEN"
#define JK_S_H_PLAY "PLAY"
#define JK_S_H_SETTINGS "SETTINGS"
#define JK_S_H_HELP "HELP"
#define JK_S_REC_LINE "Made for GTA IV 1.0.8.0 (tested, extra patches); other versions are not supported."
#define JK_S_CHIP_FOUND "Found"
#define JK_S_CHIP_NOT_FOUND "Not found"
#define JK_S_CHIP_RECOMMENDED "RECOMMENDED"
#define JK_S_CHIP_GENERAL "general patches"
#define JK_S_CHIP_NEED_LOADER "extra patches need an ASI loader"
#define JK_S_CHIP_CE "not supported"
/* r17: plugins known to crash on PS4 that stay in the game folder (JKIV never moves or deletes them for this check) */
#define JK_S_CHIP_PLUGINS "May crash on PS4: remove %s"
#define JK_S_CHIP_ASIDE "Set aside at PLAY (not used on PS4): %s"
#define JK_S_CHIP_OTHER_UAL "Second ASI loader set aside at PLAY: %s"
#define JK_S_CHIP_READY "Ready"
#define JK_S_CHIP_INSTALL "Install needed"
#define JK_S_CHIP_UPDATE "Update needed"
#define JK_S_VC_REQ "Requirements %d/4"
#define JK_S_VC_READY "VCANGE 7.0.1 ready"

/* settings */
#define JK_S_SET_HEAD "SETTINGS"
#define JK_S_SET_FPS "FRAME RATE"
#define JK_S_SET_HUD "SHOW FPS / MS"
#define JK_S_SET_CHEATS "CHEAT MENU (L3+R3)"
#define JK_S_SET_FF "FUSIONFIX"
#define JK_S_SET_LOGS "LOGS & SUPPORT"
#define JK_S_SET_FOLDER "GAME FOLDER"
#define JK_S_SET_REPAIR "RE-PATCH"
#define JK_S_SET_ABOUT "ABOUT"
#define JK_S_FPS30 "30 FPS lock"
#define JK_S_FPS60 "Up to 60 FPS"
#define JK_S_OFF "OFF"
#define JK_S_ON "ON"
#define JK_S_HINT_FPS30 "Locks the game to a steady 30 frames per second."
#define JK_S_HINT_FPS60 "The default. The game runs as fast as the PS4 allows, up to 60 frames per second."
#define JK_S_HINT_HUD "Shows the frame rate and the frame time in the top right corner while you play."
#define JK_S_HINT_CHEATS "The JKIV Cheat Menu in both games (GTA IV 1.0.8.0 / VC Nextgen): press L3 and R3 together while you play. Off by default."
/* r17: one frame mode (the FRAME RATE row is gone) */
#define JK_S_FPS_AUTO "Auto frame pacing"
#define JK_S_FPS_AUTO_LONG "Frame pacing: 60 where possible, otherwise an even 30 (automatic)"
#define JK_S_HINT_FF "FusionFix for this game: JKIV's, your own, or none. Switch any time."
#define JK_S_HINT_LOGS "Game logs and the support bundle."
#define JK_S_HINT_FOLDER "Where this game must be, and what JKIV found there."
#define JK_S_HINT_ABOUT "Version, engine and licences."
#define JK_S_HINT_REPAIR "Re-apply JKIV's patches, a fresh Wine setup for this game, or take JKIV's patches out."
/* your own saves (r12) */
#define JK_S_SAVES_HEAD "SAVES"
#define JK_S_IMPORTED_1 "Imported 1 save into %s. Press PLAY to start."
#define JK_S_IMPORTED "Imported %d saves into %s. Press PLAY to start."
#define JK_S_IMPORT_FAIL "Couldn't import all your saves. A save JKIV replaced is kept in System/backup/%s; the rest are still in Import."
#define JK_S_IMPORT_WAIT "Your saves are waiting in Import/%s. Save once in the game first, then press PLAY to import them."
/* RE-PATCH (owner wording; the code keeps the name repair) */
#define JK_S_REP_HEAD "RE-PATCH"
#define JK_S_REP_FILES "RE-APPLY JKIV PATCHES"
#define JK_S_REP_REBUILD "FRESH WINE SETUP"
#define JK_S_REP_REMOVE "REMOVE JKIV PATCHES"
#define JK_S_REP_HINT_FILES "Checks every file JKIV placed for this game (patches, FusionFix, the graphics layer) against the package and puts back any that are missing or changed."
#define JK_S_REP_HINT_REBUILD "New Wine setup for this game if it won't start or acts strange. Saves are kept."
#define JK_S_REP_HINT_REMOVE "Takes JKIV's patches out of this game folder and puts your own files back from JKIV's backups. The next PLAY puts JKIV's files and settings in again."
#define JK_S_REP_ASK "Are you sure?"
#define JK_S_REP_YESNO JK_K_CROSS " Yes   " JK_K_CIRCLE " No"
#define JK_S_REP_FIXED "Re-applied %d files: %s."
#define JK_S_REP_ALL_OK "All JKIV files are in place. Nothing was changed."
#define JK_S_REP_NO_GAME "JKIV can't set up this game: check SETTINGS > GAME FOLDER. Nothing was changed."
#define JK_S_REP_NOT_SET_UP "This game is not set up yet: press PLAY once first. Nothing was changed."
#define JK_S_REP_REBUILT "A fresh Wine setup for %s is ready. Your saves and game settings were copied over; the old one is kept as %s."
#define JK_S_REP_REMOVED "JKIV's patches were taken out of the %s folder (%d). The Wine prefix and your saves stay."
#define JK_S_REP_NOTHING "JKIV has no patches in the %s folder. Nothing was changed."

/* logs & support (as in the earlier launchers) */
#define JK_S_LOGS_HEAD "LOGS & SUPPORT"
#define JK_S_LOGS_ENABLE "ENABLE LOGS"
#define JK_S_LOGS_CLEAR "CLEAR LOGS"
#define JK_S_LOGS_BUNDLE "SAVE SUPPORT BUNDLE"
#define JK_S_LOGS_HINT_ENABLE "Writes game logs to /data/JKIV/Logs while you play. Turn on only when something goes wrong."
#define JK_S_LOGS_HINT_CLEAR "Deletes the game logs and the support bundles in /data/JKIV/Logs. Your saves and settings stay."
#define JK_S_LOGS_HINT_BUNDLE "Collects the logs of the last runs and your settings into one folder in /data/JKIV/Logs. It holds no saves and no personal data. With a USB drive plugged in, it is copied there too."
#define JK_S_LOGS_COUNT "%d log files, %s"
#define JK_S_LOGS_CLEARED "%d log files cleared."
#define JK_S_BUNDLE_HEAD "SUPPORT BUNDLE"
#define JK_S_BUNDLE_SAVED "Saved to %s"
#define JK_S_BUNDLE_USB "Also copied to the USB drive."
#define JK_S_BUNDLE_NO_USB "Get it with FTP, or plug in a USB drive and save again."
#define JK_S_BUNDLE_FAILED "The support bundle could not be saved."

/* fusionfix */
#define JK_S_FF_HEAD "FUSIONFIX"
#define JK_S_FF_JKIV "JKIV's FusionFix"
#define JK_S_FF_YOURS "Your FusionFix"
#define JK_S_FF_NONE "No FusionFix"
#define JK_S_FF_USE_JKIV "USE JKIV'S"
#define JK_S_FF_USE_MINE "USE MINE"
#define JK_S_FF_BODY_JKIV "JKIV's FusionFix is in use. Your own files, if you had any, are kept in a backup: USE MINE puts them back."
#define JK_S_FF_BODY_YOURS "Your own FusionFix is in use. JKIV keeps it as it is and only sets the frame limit to Off at PLAY (the frame rate comes from JKIV)."
#define JK_S_FF_BODY_NONE "No FusionFix in this game folder."
#define JK_S_FF_NOT_SHIPPED "This package has no FusionFix for this game. Bring your own: copy it into the game folder."
#define JK_S_FF_DONE "Done. Nothing else was changed."
#define JK_S_FF_NEED_LOADER "FusionFix needs an ASI loader in the game folder (xlive.dll or dinput8.dll). Without one it does not load."

/* game folder */
#define JK_S_FOLDER_HEAD "GAME FOLDER"
#define JK_S_FOLDER_RESCAN "RESCAN"
/* r14: mods that stop the game on PS4, moved aside at PLAY (never deleted) */
#define JK_S_ASIDE_HEAD "MODS SET ASIDE"
#define JK_S_ASIDE_MSG "%d mod%s set aside (not supported on PS4): %s. They are kept in System/backup/%s/set-aside; SETTINGS > RE-PATCH > REMOVE JKIV PATCHES puts them back. Press PLAY again to start."
#define JK_S_ASIDE_FOLDER "%d mod%s set aside (not supported on PS4), kept in System/backup/%s/set-aside."
#define JK_S_ASIDE_FAIL "A mod that does not run on PS4 could not be moved out of the %s folder. Move %s out of it with FTP, then press PLAY."
#define JK_S_FOLDER_COPY "Copy your game folder here with FTP, then press RESCAN."

/* about */
#define JK_S_ABOUT_HEAD "ABOUT"
#define JK_S_ABOUT_ENGINE "Engine"
/* About: the three release states (never block PLAY) */
#define JK_S_A_OFFICIAL "OFFICIAL RELEASE"
#define JK_S_A_OFFICIAL_B "This copy of JKIV is an official release. Its files match the list signed by the JKIV project."
#define JK_S_A_UNOFFICIAL "UNOFFICIAL BUILD"
#define JK_S_A_UNOFFICIAL_B "This copy of JKIV could not be verified as an official release. It may have been changed or repackaged by someone else. It still works as normal; nothing has been turned off."
#define JK_S_A_CHANGED "CHANGED FILES"
#define JK_S_A_CHANGED_B "This package was signed by the JKIV project, but some of its files are different from the signed list. Someone may have changed them after release. It still works as normal."
#define JK_S_A_NO_SIG "No signature was found in this package."
#define JK_S_A_GET "Get the official release from " JK_S_OFFICIAL_URL
#define JK_S_A_SIGNED "Signed by"
#define JK_S_A_OFFICIAL_ROW "Official"
#define JK_S_ABOUT_LICENCES "Licences and credits are in the package: licenses/ and jkiv-files/about/."

/* help */
#define JK_S_HELP_HEAD "HELP"

/* progress / errors */
#define JK_S_SETUP_HEAD "SETTING UP %s"
#define JK_S_SETUP_BODY "The first start of each game copies about 330 MB and takes a few minutes; later starts are fast. Please do not close JKIV or turn off the PS4."
#define JK_S_FAILED_HEAD "THE GAME DIDN'T START"
#define JK_S_FAILED_IV "GTA IV didn't start."
#define JK_S_FAILED_VC "Vice City didn't start."
#define JK_S_FAILED_BODY "Try again. If it happens again, turn on logs, start once more, then save a support bundle."
#define JK_S_E201 "GTA IV not found. Copy your game folder to /data/JKIV/GTAIV."
#define JK_S_E201_VC "Vice City not found. Copy your game folder to /data/JKIV/VC."
#define JK_S_E201_DEEP "GTAIV.exe is one folder too deep. Move everything inside the folder %s straight into /data/JKIV/%s, then press PLAY."
#define JK_S_E202 "No GTAIV.exe in %s."
#define JK_S_E203 "This GTAIV.exe can't be read or isn't GTA IV."
/* r17 (owner): an information line, never a refusal */
#define JK_S_NOTE_VERSION "JKIV is made for GTA IV 1.0.8.0. Other versions (e.g. Complete Edition) are not supported."
#define JK_S_E211 "GTA IV 1.0.8.0 needs XLivelessAddon.asi in plugins\\ and an ASI loader (xlive.dll)."
#define JK_S_IV_REQ_XLA "Needs XLivelessAddon.asi in plugins\\"
#define JK_S_E205 "Two game folders: %s and %s. Keep one."
#define JK_S_E210 "Vice City requirements not met: %s."
#define JK_S_E220 "Not enough free space: %lld MB needed, %lld MB free."
#define JK_S_REG_HEAD "GAME SETTINGS REPAIRED"
#define JK_S_REG_MSG "%s was damaged, probably by a power cut or a crash, so JKIV put a fresh copy in. The damaged file is kept in System/backup/%s/registry. Press PLAY again to start."
#define JK_S_REG_FAIL "%s is damaged and could not be repaired. Free some space on the PS4, then press PLAY again."
#define JK_S_E301 "Couldn't prepare the game system files."
#define JK_S_E310 "Couldn't copy JKIV files. Nothing was changed."
#define JK_S_E320 "Couldn't write JKIV's files into the %s folder, so the game was not started. The disk may be full or a file there write-protected. Free some space, then press PLAY again."
#define JK_S_E401 "JKIV engine files are damaged. Reinstall the JKIV package."
#define JK_S_E402 "This engine set doesn't fit this launcher."
#define JK_S_NOTHING_CHANGED "Nothing was changed."

#define JK_S_REQ_FOLDER "Copy your Vice City folder to /data/JKIV/VC"
#define JK_S_REQ_EXE "Needs the 1.0.8.0 GTAIV.exe from VCANGE 7.0.1"
#define JK_S_REQ_LOADER "VCANGE 7.0.1 not complete: xlive.dll (ASI loader) missing"
#define JK_S_REQ_UPDATE "VCANGE 7.0.1 not complete: update folder missing"

#endif
