# Include from projects that link against the static nestcore library.
INCLUDEPATH += $$PWD
DEPENDPATH += $$PWD
NESTCORE_BUILD_DIR = $$shadowed($$PWD)
LIBS += -L$$NESTCORE_BUILD_DIR -lnestcore
PRE_TARGETDEPS += $$NESTCORE_BUILD_DIR/libnestcore.a
QT += network
