ROCKBOX FOR THE NOKIA 6790 SURGE
Port by Kevin LeBlanc (eggplant48) - Caution Interactive
Test build: music playback + FM radio, with a startup log turned on.

WHAT'S IN THIS FOLDER
  1-OpenC-pips_s60_1_7_ss.sis     Nokia's Open C runtime (Rockbox needs it)
  2-Rockbox.sis                   the Rockbox app
  3-rockbox-data.zip              Rockbox's .rockbox folder (codecs, plugins,
                                  themes, fonts) - goes on the memory card
  optional-show-panic-codes.sis   makes the phone show why an app crashed
  source/                         the source patch, for rebuilding

YOU NEED
  - A microSD card in the phone (Rockbox lives on drive E:)
  - A USB cable or a card reader
  - The headset, if you want the FM radio (its cable is the antenna)


STEP 1 - LET THE PHONE INSTALL SELF-SIGNED APPS
  Menu > Applications > App. mgr. (Application manager)
  Options > Settings:
    Software installation   -> All
    Online certificate check -> Off


STEP 2 - INSTALL OPEN C (skip if it's already installed)
  Nokia's certificate on this file ran out in 2020, so turn the
  phone's clock back while you install it:

  a. Menu > Settings > Date and time (may be under Settings > General):
       Automatic time update -> Off
       Date -> any date in 2015
  b. Copy 1-OpenC-pips_s60_1_7_ss.sis to the phone and open it
     (or send it by Bluetooth). Install to the memory card or phone
     memory - either is fine.
  c. If it says "Update error", Open C is already on your phone:
     that's fine, carry on.
  d. Leave the date at 2015 for now, you'll need it for step 3 too.


STEP 3 - INSTALL ROCKBOX
  If an older Rockbox test build is installed and this one is refused,
  remove the old one first:
  Application manager > Rockbox > Options > Remove.

  a. Open 2-Rockbox.sis on the phone and install it.
     Say yes to the warnings about an untrusted supplier
     ("Caution Interactive" / "Kevin LeBlanc (eggplant48)").
  b. Optional but helpful for testing: install
     optional-show-panic-codes.sis the same way.
  c. Now you can put the date and Automatic time update back.


STEP 4 - COPY THE ROCKBOX FILES TO THE CARD
  a. Connect the phone by USB and pick "Mass storage"
     (or put the card in a card reader).
  b. If the card already has a .rockbox folder from an earlier
     build, DELETE IT first. The old plugins don't work with this
     build.
  c. Unzip 3-rockbox-data.zip into the TOP of the card, so you get
     E:\.rockbox\   (not E:\rockbox-data\.rockbox\).
     Tip: on Windows, folders starting with a dot are fine; on Mac,
     press Cmd+Shift+. in Finder to see them.
  d. Put your music anywhere on the card, e.g. E:\Music\.
  e. Safely eject, unplug.


STEP 5 - RUN IT
  Menu > Applications (or Menu > My Own, depending on the firmware)
  > Rockbox

  First start can take a few seconds. Browse to your music with
  Files, or build the database: Settings > General Settings >
  Database > Initialize Now.


KEYS (main screens)
  Navi key up/down     move in lists, volume on the playback screen
  Navi key left/right  back / open, previous / next track
  Navi key centre      select, play/pause
  Left soft key        menu
  Right soft key       back
  C (clear) key        stop (hold it to quit Rockbox)
  Green call key       extra "user" key (hotkey / combos)
  Space bar            play/pause (keyboard open)
  Comma / full stop    previous / next track (keyboard open)
  Side volume keys     volume
  Headset button       play/pause


FM RADIO
  1. Plug in the headset FIRST - its cable is the antenna.
     Without it the phone shows "Plug in your headset".
  2. Main menu > FM Radio.
  3. The first time it offers to scan for stations - say yes.
     Left/Right          tune (hold to seek the next station)
     Up/Down             volume
     Centre              play / pause (hold for the radio menu)
     Left soft key       switch scan / preset mode (hold for presets)
     Green + Left/Right  previous / next preset
     Right soft key      leave the radio screen (radio keeps playing)
     Hold C              turn the radio off
  4. Your region (Settings > FM Radio > Region) should be
     "US/Canada" for North America.
  Station names (RDS) are not shown yet.


IF SOMETHING GOES WRONG
  Rockbox writes a log while it starts:  E:\rockbox-s60-log.txt
  (or C:\Data\rockbox-s60-log.txt if there's no card).

  Send these to Kevin / the chat:
    - the exact message on screen (e.g. "KERN-EXEC 3", "USER 11"),
    - the log file,
    - what you did just before it happened.

  The radio scan decides what counts as a station from the signal
  level, and the log records the level at every step. If scanning
  finds nothing, or finds static everywhere, send the log.


COMMON PROBLEMS
  "Certificate expired" / "Certificate error"
      Set the date back to 2015 (step 2a) and check that Online
      certificate check is Off.
  "Unable to install" / "Required component missing"
      Open C (step 2) isn't installed.
  Rockbox starts but shows no files / no fonts
      The .rockbox folder isn't at the top of the card (step 4c).
  "Incompatible plugin" or crashes when opening a plugin
      An old .rockbox folder is still there - delete it and
      unzip the new one (step 4b).
  FM Radio missing from the menu
      The phone's radio library didn't match - send the log.


REBUILDING FROM SOURCE
  source/rockbox-symbian-s60-surge.patch applies to the Rockbox
  source with "git am". Building it needs the S60 3rd Edition FP2
  SDK, Open C 1.7 and the GCCE build kit from the chat.
