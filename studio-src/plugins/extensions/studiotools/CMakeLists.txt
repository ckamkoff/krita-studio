set(kritastudiotools_SOURCES KisStudioTools.cpp KisStudioTouchPanels.cpp)
# Loaded by the touch interface (studiotouch), so nothing here links to QML
qt_add_resources(kritastudiotools_SOURCES studiotools.qrc)
kis_add_library(kritastudiotools MODULE ${kritastudiotools_SOURCES})
target_link_libraries(kritastudiotools kritaui)
install(TARGETS kritastudiotools DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES KisStudioTools.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
install(FILES kritastudiotools.xmlgui DESTINATION ${KDE_INSTALL_DATADIR}/kritaplugins)
