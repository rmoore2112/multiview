QT += core gui qml quick quickcontrols2 opengl network

CONFIG += c++20 release link_pkgconfig
PKGCONFIG += mpv
TARGET = multiview
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/hdhomerun.h \
    src/mpvitem.h \
    src/playlist.h \
    src/server.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/hdhomerun.cpp \
    src/mpvitem.cpp \
    src/playlist.cpp \
    src/server.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
