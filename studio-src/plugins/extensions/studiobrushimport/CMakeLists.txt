kis_add_library(kritastudiobrushimport MODULE
    KisStudioBrushImport.cpp
    KisStudioProcreateConverter.cpp
    KisStudioProcreateReader.cpp
)
target_include_directories(kritastudiobrushimport SYSTEM PRIVATE ${QUAZIP_INCLUDE_DIRS})
target_link_libraries(kritastudiobrushimport kritaui ${QUAZIP_LIBRARIES})
install(TARGETS kritastudiobrushimport DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES KisStudioBrushImport.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
install(FILES kritastudiobrushimport.xmlgui DESTINATION ${KDE_INSTALL_DATADIR}/kritaplugins)
