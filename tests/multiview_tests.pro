QT += core gui quick quickcontrols2 testlib network
CONFIG += c++20 testcase
TARGET = multiview_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/hdhomerun.h ../src/playlist.h ../src/server.h ../src/theme.h ../src/translator.h
SOURCES += multiview_tests.cpp ../src/backend.cpp ../src/hdhomerun.cpp ../src/playlist.cpp ../src/server.cpp ../src/theme.cpp ../src/translator.cpp
