# Дистрибутивы (CPack): архив для каждой платформы и пакет .deb для Linux.
#   cmake --build build && cd build && cpack

include(GNUInstallDirs)
install(TARGETS stockkeeper RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY examples DESTINATION ${CMAKE_INSTALL_DATADIR}/stockkeeper)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/stockkeeper)

set(CPACK_PACKAGE_NAME stockkeeper)
set(CPACK_PACKAGE_VENDOR "Tim-aui")
set(CPACK_PACKAGE_CONTACT "Tim-aui <110039541+Tim-aui@users.noreply.github.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/Tim-aui/tip-case-27")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Warehouse inventory management (CLI)")
set(CPACK_STRIP_FILES ON)
set(CPACK_VERBATIM_VARIABLES ON)

if(WIN32)
    set(CPACK_GENERATOR ZIP)
elseif(APPLE)
    set(CPACK_GENERATOR TGZ)
else()
    set(CPACK_GENERATOR TGZ DEB)
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_SECTION utils)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)   # зависимости определяются по программе
endif()

if(NOT STOCKKEEPER_PACKAGE_PLATFORM)
    set(STOCKKEEPER_PACKAGE_PLATFORM "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
endif()
set(CPACK_PACKAGE_FILE_NAME "stockkeeper-${PROJECT_VERSION}-${STOCKKEEPER_PACKAGE_PLATFORM}")
include(CPack)
