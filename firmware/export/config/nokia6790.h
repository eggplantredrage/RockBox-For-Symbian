/*
 * This config file is for Rockbox as an application on the
 * Nokia 6790 Surge (Symbian 9.3, S60 3rd Edition Feature Pack 2).
 *
 * Shared Symbian/S60 bits key off NOKIA_S60 so other S60 phones
 * (N95, E71, 5800 XpressMusic) can get their own small config file.
 *
 * Port by Kevin LeBlanc (eggplant48)
 */

/* We run on top of Symbian, not on the hardware */
#define CONFIG_PLATFORM (PLATFORM_HOSTED)

/* Common define for every S60 phone (configure passes it too) */
#ifndef NOKIA_S60
#define NOKIA_S60
#endif

/* For Rolo and boot loader */
#define MODEL_NUMBER 100

#define MODEL_NAME   "Nokia 6790 Surge"

#define USB_NONE

/* All paths are relative to the memory card. */
#define PIVOT_ROOT "E:"

/* define this if you have a colour LCD */
#define HAVE_LCD_COLOR

/* define this if you want album art for this target */
#define HAVE_ALBUMART

/* define this to enable bitmap scaling */
#define HAVE_BMP_SCALING

/* define this to enable JPEG decoding */
#define HAVE_JPEG

/* define this if you have access to the quickscreen */
#define HAVE_QUICKSCREEN

/* define this if you would like tagcache to build on this target */
#define HAVE_TAGCACHE

/* LCD dimensions: 2.4" QVGA, landscape */
#define LCD_WIDTH  320
#define LCD_HEIGHT 240
#define LCD_DEPTH  16
#define LCD_PIXELFORMAT RGB565
/* about 167 dpi */
#define LCD_DPI 167

/* lcd_active() tells whether we're in the foreground */
#define HAVE_LCD_ENABLE

/* The keypad: S60 phones reuse the PSP button set (same names, see
 * firmware/target/hosted/symbian/button-target.h) so every plugin
 * already has a key map; the main UI uses apps/keymaps/keymap-s60.c */
#define CONFIG_KEYPAD PSP_PAD

/* side volume keys and headset buttons arrive through RemCon and
 * are posted as BUTTON_MULTIMEDIA_* events */
#define HAVE_MULTIMEDIA_KEYS

/* Symbian can change the volume behind our back */
#define PLATFORM_HAS_VOLUME_CHANGE

/* define this if you have a real-time clock */
#define CONFIG_RTC RTC_HOSTED

/* The number of bytes reserved for loadable codecs */
#define CODEC_SIZE 0x80000

/* The number of bytes reserved for loadable plugins */
#define PLUGIN_BUFFER_SIZE 0x80000

#define AB_REPEAT_ENABLE

/* We only ever feed 44.1 kHz to CMdaAudioOutputStream; Rockbox
 * resamples anything else. */
#define HW_SAMPR_CAPS (SAMPR_CAP_44)

#define HAVE_SW_TONE_CONTROLS

/* FM radio through the phone's radio server (headset cable = antenna).
 * Its audio goes to the headset directly, so it cannot be recorded. */
#define CONFIG_TUNER    S60_TUNER
#define INPUT_SRC_CAPS  SRC_CAP_FMRADIO
#define HAVE_RADIO_RSSI

/* volume is applied by the Symbian audio stream */
#define HAVE_S60_AUDIO

#define CONFIG_BATTERY_MEASURE PERCENTAGE_MEASURE
#define NO_LOW_BATTERY_SHUTDOWN

#define CONFIG_LCD LCD_COWOND2

/* Define this if a programmable hotkey is mapped */
#define HAVE_HOTKEY

/* No special storage: plain files through Open C */
#define CONFIG_STORAGE STORAGE(0, HOSTFS)
#define HAVE_STORAGE_FLUSH

/* Backlight: we can only keep it on or let Symbian time it out */
#define HAVE_BACKLIGHT
