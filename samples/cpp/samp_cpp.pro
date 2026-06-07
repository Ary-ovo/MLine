TEMPLATE = app
CONFIG += console c++11
CONFIG -= app_bundle
CONFIG -= qt

INCLUDEPATH += ../../include/
contains(QT_ARCH, i386) {
	LSN_LIB_PATH = ../../lib/x86/
} else {
	LSN_LIB_PATH = ../../lib/x64/
}

LIBS += -L$$LSN_LIB_PATH -llsn_gv_camera -lgdi32 -luser32

SOURCES += \
    receiver.cpp \
    main.cpp \
    viewer.cpp

HEADERS += \
    receiver.h \
    viewer.h
