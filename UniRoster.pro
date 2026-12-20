include(../../deps/WECore/WEPaths.pri)

# RosterPlugin —— 统一名单插件
QT += core gui widgets
CONFIG += c++20

TEMPLATE = lib
CONFIG += plugin
TARGET = RosterPlugin

LIBS += -luser32 -lshell32

win32 {
    CONFIG(debug, debug|release) {
        DESTDIR = ../../src/debug/$$WE_PACKAGES_DIR/UniRoster
    } else {
        DESTDIR = ../../src/release/$$WE_PACKAGES_DIR/UniRoster
    }
}
win32:CONFIG(release, debug|release): LIBS += -L../../src/release -lrostercore -lwecore
else:win32:CONFIG(debug, debug|release): LIBS += -L../../src/debug/ -lrostercore -lwecore
unix {
    target.path = $$[QT_INSTALL_PLUGINS]/generic
}
!isEmpty(target.path): INSTALLS += target

INCLUDEPATH += ../../deps/WECore/include
INCLUDEPATH += ../../deps/RosterCore/include
include(../../deps/WECore/WECore.pri)

SOURCES += \
    rosterplugin.cpp \
    rosterpage.cpp \
    rostereditor.cpp

HEADERS += \
    rosterplugin.h \
    rosterpage.h \
    rostereditor.h

RESOURCES += \
    resources.qrc

DISTFILES += \
    metadata.json
