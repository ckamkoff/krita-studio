# Krita Studio touch interface. Built like Krita's own QML docker (textproperties).
set(kritastudiotouch_SOURCES
    StudioTouchPlugin.cpp
    StudioBridge.cpp
    StudioBrushEditor.cpp
    StudioAction.cpp
    StudioImageProvider.cpp
    StudioModels.cpp
    StudioLayerModel.cpp
    StudioOverlay.cpp
    StudioRadialFilter.cpp
    StudioInputMode.cpp
    StudioDialogStyler.cpp
    StudioAnimation.cpp
    StudioHelpers.cpp
    StudioPalettes.cpp
)

qt_add_resources(kritastudiotouch_SOURCES studiotouch.qrc)

kis_add_library(kritastudiotouch MODULE ${kritastudiotouch_SOURCES})
target_link_libraries(kritastudiotouch
    kritaui
    kritalibpaintop
    kritaresourcewidgets
    Qt${QT_MAJOR_VERSION}::Quick
    Qt${QT_MAJOR_VERSION}::QuickWidgets
    Qt${QT_MAJOR_VERSION}::QuickControls2
    Qt${QT_MAJOR_VERSION}::Qml
)
if (ANDROID AND QT_MAJOR_VERSION STREQUAL "5")
    target_link_libraries(kritastudiotouch Qt5::AndroidExtras)
endif()

install(TARGETS kritastudiotouch DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES StudioTouch.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
