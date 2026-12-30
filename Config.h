#ifndef CONFIG_H
#define CONFIG_H

#include <QDir>



#define TEMP_DIR_PATH           QDir::tempPath() + "/LyricBox"
#define TEMP_MIDI_DIR_PATH      TEMP_DIR_PATH + "/temp.mid"

#define ALL_DATA_DIR_PATH       QDir::homePath() + "/.LyricBox"

#define DATABASE_DIR_PATH       ALL_DATA_DIR_PATH + "/Data"
#define DATABASE_FILE_PATH      DATABASE_DIR_PATH + "/Database.db3"


#define CONFIG_DIR_PATH         ALL_DATA_DIR_PATH + "/Config"
#define CONFIG_APP_FILE_PATH    CONFIG_DIR_PATH + "/LyricBox.conf"
#define CONFIG_SYNTH_FILE_PATH  CONFIG_DIR_PATH + "/SynthMixer.conf"
#define CONFIG_FLUIDSYNTH_FILE_PATH CONFIG_DIR_PATH + "/FluidSynth.conf"


#define LYRICBOX_PLAYLIST_FILTER_TEXT  "LyricBox playlist file (*.handypl)"
#define LYRICBOX_PLAYLIST_HEADTEXT     "LyricBox playlist file"
#define LYRICBOX_PLAYLIST_LEGACY_HEADTEXT "LyricBox playlist file"
#define LYRICBOX_PLAYLIST_VERSION      "Version="
#define LYRICBOX_PLAYLIST_VERSION_1    "Version=1"
#define LYRICBOX_PLAYLIST_VERSION_2    "Version=2"
#define LYRICBOX_PLAYLIST_NAME         "Name="
#define LYRICBOX_PLAYLIST_COUNT        "Count="
#define LYRICBOX_PLAYLIST_SONGLIST     "[Song list]"
#define LYRICBOX_PLAYLIST_SONG         "Song="
#define LYRICBOX_PLAYLIST_END_SONGLIST "[End song list]"



#endif // CONFIG_H
