include $(GNUSTEP_MAKEFILES)/common.make

APP_NAME = ModPlugPlay
ModPlugPlay_GUI_LIBS += -lmodplug -lao $(shell pkg-config --libs libmpg123 vorbisfile vorbis adplug) -lWildMidi -lstdc++
ADDITIONAL_CPPFLAGS += -I/usr/include/libmodplug -I/usr/include/ao $(shell pkg-config --cflags libmpg123 vorbisfile adplug)
ModPlugPlay_HEADERS = 
ModPlugPlay_OBJC_FILES = main.m Controller.m
ModPlugPlay_C_FILES = decoder.c
ModPlugPlay_CC_FILES = adplug_glue.cc
ModPlugPlay_RESOURCE_FILES = ModPlugPlayInfo.plist ModPlugPlay.gorm Settings.gorm ModPlugPlay.tiff
ModPlugPlay_MAIN_MODEL_FILE = ModPlugPlay.gorm

include $(GNUSTEP_MAKEFILES)/application.make
