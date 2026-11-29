QT += core gui qml quick quickcontrols2 dbus
CONFIG += c++17 release
TARGET = omaxcompose
TEMPLATE = app
HEADERS += src/backend.h src/keycapture.h src/theme.h src/translator.h
SOURCES += src/main.cpp src/backend.cpp src/keycapture.cpp src/theme.cpp src/translator.cpp
RESOURCES += src/resources.qrc
LIBS += -lxkbcommon
