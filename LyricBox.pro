#-------------------------------------------------
#
# Project created by QtCreator 2017-04-13T22:21:06
#
#-------------------------------------------------

QT       += core gui sql

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

TARGET = LyricBox
TEMPLATE = app

SOURCES += main.cpp\
        MainWindow.cpp \
    SettingsDialog.cpp \
    SongDatabase.cpp \
    Song.cpp \
    Midi/MidiFile.cpp \
    Midi/MidiEvent.cpp \
    Midi/MidiOut.cpp \
    Midi/Channel.cpp \
    Midi/MidiSynthesizer.cpp \
    Widgets/Background.cpp \
    Widgets/ChMx.cpp \
    Widgets/LyricsWidget.cpp \
    Widgets/RhythmWidget.cpp \
    Widgets/ChannelMixer.cpp \
    Midi/MidiHelper.cpp \
    Widgets/LEDVu.cpp \
    Dialogs/MapSoundfontDialog.cpp \
    MedleyLoader.cpp \
    Dialogs/MedleyDialog.cpp \
    Widgets/SongMedley.cpp \
    Dialogs/HotkeysDialog.cpp \
    Widgets/Slider.cpp \
    BASSFX/Equalizer15BandFX.cpp \
    Widgets/SwitchButton.cpp \
    BASSFX/Equalizer31BandFX.cpp \
    Dialogs/Equalizer31BandDialog.cpp \
    BASSFX/ReverbFX.cpp \
    Dialogs/ReverbDialog.cpp \
    BASSFX/ChorusFX.cpp \
    Dialogs/ChorusDialog.cpp \
    Widgets/InstCh.cpp \
    Dialogs/SettingVuDialog.cpp \
    Widgets/SongDetail.cpp \
    Widgets/Detail.cpp \
    Dialogs/AboutDialog.cpp \
    Utils.cpp \
    Widgets/PlaybackButton.cpp \
    Widgets/FaderSlider.cpp \
    Widgets/VSTLabel.cpp \
    BASSFX/FX.cpp \
    Widgets/CustomFXList.cpp \
    Dialogs/BusDialog.cpp \
    Dialogs/SynthMixerDialog.cpp \
    Dialogs/SecondMonitorDialog.cpp \
    Midi/MidiSequencer.cpp \
    Midi/MidiPlayer.cpp \
    Dialogs/MapChannelDialog.cpp \
    Widgets/ChMxComboBox.cpp \
    BASSFX/AutoWahFX.cpp \
    BASSFX/CompressorFX.cpp \
    BASSFX/DistortionFX.cpp \
    BASSFX/EchoFX.cpp \
    FXDialogs/EQ31BandDialog.cpp \
    FXDialogs/EQ15BandDialog.cpp \
    FXDialogs/ChorusFXDialog.cpp \
    FXDialogs/ReverbFXDialog.cpp \
    FXDialogs/AutoWahFXDialog.cpp \
    FXDialogs/CompressorFXDialog.cpp \
    FXDialogs/DistortionFXDialog.cpp \
    FXDialogs/EchoFXDialog.cpp \
    Widgets/PlaylistWidget.cpp \
    Dialogs/DialogHelper.cpp \
    Dialogs/SpeakerDialog.cpp \
    Dialogs/Chorus2Dialog.cpp \
    BASSFX/Chorus2FX.cpp \
    BASSFX/Reverb2FX.cpp \
    Dialogs/Reverb2Dialog.cpp \
    Dialogs/DeleteSongDialog.cpp \
    Dialogs/AdvancedFluidSynthDialog.cpp

HEADERS  += MainWindow.h \
    SettingsDialog.h \
    SongDatabase.h \
    Song.h \
    Midi/MidiFile.h \
    Midi/MidiEvent.h \
    Midi/MidiOut.h \
    Midi/Channel.h \
    Midi/MidiSynthesizer.h \
    Widgets/Background.h \
    Widgets/ChMx.h \
    Widgets/LyricsWidget.h \
    Widgets/RhythmWidget.h \
    Widgets/ChannelMixer.h \
    Midi/MidiHelper.h \
    Widgets/LEDVu.h \
    Dialogs/MapSoundfontDialog.h \
    MedleyLoader.h \
    Dialogs/MedleyDialog.h \
    Widgets/SongMedley.h \
    Dialogs/HotkeysDialog.h \
    Dialogs/ComboBoxItem.h \
    Widgets/Slider.h \
    BASSFX/Equalizer15BandFX.h \
    Widgets/SwitchButton.h \
    BASSFX/Equalizer31BandFX.h \
    Dialogs/Equalizer31BandDialog.h \
    BASSFX/ReverbFX.h \
    Dialogs/ReverbDialog.h \
    BASSFX/ChorusFX.h \
    Dialogs/ChorusDialog.h \
    Widgets/InstCh.h \
    Dialogs/SynthMixerDialog.h \
    Dialogs/SettingVuDialog.h \
    Widgets/SongDetail.h \
    Widgets/Detail.h \
    Dialogs/AboutDialog.h \
    Utils.h \
    Widgets/PlaybackButton.h \
    Widgets/FaderSlider.h \
    Widgets/VSTLabel.h \
    BASSFX/FX.h \
    Widgets/CustomFXList.h \
    Dialogs/BusDialog.h \
    Dialogs/SecondMonitorDialog.h \
    Midi/MidiSequencer.h \
    Midi/MidiPlayer.h \
    DrumPadsKey.h \
    version.h \
    Dialogs/MapChannelDialog.h \
    Widgets/ChMxComboBox.h \
    BASSFX/AutoWahFX.h \
    BASSFX/CompressorFX.h \
    BASSFX/DistortionFX.h \
    BASSFX/EchoFX.h \
    FXDialogs/EQ31BandDialog.h \
    FXDialogs/EQ15BandDialog.h \
    FXDialogs/ChorusFXDialog.h \
    FXDialogs/ReverbFXDialog.h \
    FXDialogs/AutoWahFXDialog.h \
    FXDialogs/CompressorFXDialog.h \
    FXDialogs/DistortionFXDialog.h \
    FXDialogs/EchoFXDialog.h \
    Config.h \
    Widgets/PlaylistWidget.h \
    Dialogs/DialogHelper.h \
    Dialogs/SpeakerDialog.h \
    Dialogs/Chorus2Dialog.h \
    BASSFX/Chorus2FX.h \
    BASSFX/Reverb2FX.h \
    Dialogs/Reverb2Dialog.h \
    Dialogs/DeleteSongDialog.h \
    Dialogs/AdvancedFluidSynthDialog.h

exists($$PWD/Midi/HNKFile.h) {
    message( "HNK Mode Activated" )
    SOURCES += Midi/HNKFile.cpp
    HEADERS  += Midi/HNKFile.h \
    Midi/HNKFileComp.h
}

exists($$PWD/Midi/EMKFile.h) {
    message("EMK Mode Activated")
    SOURCES += Midi/EMKFile.cpp
    HEADERS += Midi/EMKFile.h \
        Midi/EMKFileComp.h
    LIBS += -lz
}

exists($$PWD/Midi/SMDFile.h) {
    message("SMD Mode Activated")
    SOURCES += Midi/SMDFile.cpp
    HEADERS += Midi/SMDFile.h \
        Midi/SMDFileComp.h
    LIBS += -lz
}

exists($$PWD/Midi/MKKFile.h) {
    message("MKK Mode Activated")
    SOURCES += Midi/MKKFile.cpp
    HEADERS += Midi/MKKFile.h \
        Midi/MKKFileComp.h
    LIBS += -lz
}

FORMS    += MainWindow.ui \
    SettingsDialog.ui \
    Widgets/ChMx.ui \
    Widgets/RhythmWidget.ui \
    Widgets/ChannelMixer.ui \
    Dialogs/MapSoundfontDialog.ui \
    Dialogs/MedleyDialog.ui \
    Widgets/SongMedley.ui \
    Dialogs/HotkeysDialog.ui \
    Dialogs/Equalizer31BandDialog.ui \
    Dialogs/ReverbDialog.ui \
    Dialogs/ChorusDialog.ui \
    Widgets/InstCh.ui \
    Dialogs/SynthMixerDialog.ui \
    Dialogs/SettingVuDialog.ui \
    Widgets/SongDetail.ui \
    Widgets/Detail.ui \
    Dialogs/AboutDialog.ui \
    Widgets/VSTLabel.ui \
    Dialogs/BusDialog.ui \
    Dialogs/SecondMonitorDialog.ui \
    Dialogs/MapChannelDialog.ui \
    FXDialogs/EQ31BandDialog.ui \
    FXDialogs/EQ15BandDialog.ui \
    FXDialogs/ChorusFXDialog.ui \
    FXDialogs/ReverbFXDialog.ui \
    FXDialogs/AutoWahFXDialog.ui \
    FXDialogs/CompressorFXDialog.ui \
    FXDialogs/DistortionFXDialog.ui \
    FXDialogs/EchoFXDialog.ui \
    Widgets/PlaylistWidget.ui \
    Dialogs/SpeakerDialog.ui \
    Dialogs/Chorus2Dialog.ui \
    Dialogs/Reverb2Dialog.ui \
    Dialogs/DeleteSongDialog.ui \
    Dialogs/AdvancedFluidSynthDialog.ui


INCLUDEPATH += $$PWD/Widgets

TRANSLATIONS = languages/en.ts


unix:!macx {
  QMAKE_LFLAGS += -Wl,-rpath,"'\$$ORIGIN/lib'" -no-pie
  RESOURCES += \
    fonts.qrc
  SOURCES += Midi/rtmidi/RtMidi.cpp
  HEADERS  += Midi/rtmidi/RtMidi.h
  INCLUDEPATH += $$PWD/Midi/rtmidi/

  # Real MIDI I/O through the ALSA sequencer (kernel MIDI, independent of
  # PipeWire; PipeWire's Midi-Bridge exposes these ports in its graph).
  DEFINES += RTMIDI_API_ALSA
  PKGCONFIG += alsa

  # Part A: FluidSynth audio backend for Linux (replaces BASS incrementally)
  CONFIG += link_pkgconfig
  PKGCONFIG += fluidsynth
  SOURCES += Midi/FluidSynthEngine.cpp
  HEADERS += Midi/FluidSynthEngine.h
  HEADERS += Midi/AudioEffect.h
  HEADERS += Midi/Freeverb.h
  HEADERS += Midi/Biquad.h
  HEADERS += Midi/DelayLine.h
  HEADERS += Midi/BassTypes.h

  # Part B: LADSPA + LV2 plugin hosting (replaces VST FX on Linux)
  PKGCONFIG += lilv-0
  LIBS += -ldl
  SOURCES += Midi/Lv2Host.cpp Midi/Lv2Fx.cpp
  SOURCES += Midi/LadspaHost.cpp Midi/LadspaFx.cpp
  HEADERS += Midi/Lv2Host.h Midi/Lv2Fx.h
  HEADERS += Midi/LadspaHost.h Midi/LadspaFx.h
  HEADERS += Midi/PluginEffect.h BASSFX/PluginFX.h
  SOURCES += FXDialogs/PluginFXDialog.cpp
  HEADERS += FXDialogs/PluginFXDialog.h

  # BASS fully removed on Linux: the FluidSynth backend replaces it and the
  # shared headers use Midi/BassTypes.h for the leftover handle typedefs. No
  # BASS libs are linked, no BASS headers on the include path, and no
  # create_lib post-link (which used to stage the BASS .so files).
}

macx {
    #LIBS += -lmidi2
}

RESOURCES += \
    icons.qrc \
    app.qrc

