QT += core testlib
CONFIG += c++17 testcase
TARGET = omaxcompose_tests
TEMPLATE = app
INCLUDEPATH += ../src
HEADERS += ../src/backend.h
SOURCES += omaxcompose_tests.cpp ../src/backend.cpp
LIBS += -lxkbcommon
