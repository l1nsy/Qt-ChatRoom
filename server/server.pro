QT += core gui widgets network

TEMPLATE = app
TARGET = chatserver

CONFIG += c++17
CONFIG -= app_bundle

include(../common/protocol.pri)

SOURCES += \
    main.cpp \
    serverwindow.cpp \
    chatserver.cpp \
    clientregistry.cpp \
    clientworker.cpp

HEADERS += \
    serverwindow.h \
    chatserver.h \
    clientregistry.h \
    clientworker.h
