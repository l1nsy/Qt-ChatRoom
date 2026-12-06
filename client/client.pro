QT += core gui widgets network

TEMPLATE = app
TARGET = chatclient

CONFIG += c++17
CONFIG -= app_bundle

include(../common/protocol.pri)

SOURCES += \
    main.cpp \
    clientwindow.cpp \
    chatclient.cpp \
    heartbeatthread.cpp

HEADERS += \
    clientwindow.h \
    chatclient.h \
    heartbeatthread.h
