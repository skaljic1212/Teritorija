set(TERITORIJA_NAME teritorija)

file(GLOB TERITORIJA_SOURCES ${CMAKE_CURRENT_LIST_DIR}/src/*.cpp)
file(GLOB TERITORIJA_INCS    ${CMAKE_CURRENT_LIST_DIR}/src/*.h)

set(TERITORIJA_PLIST ${CMAKE_CURRENT_LIST_DIR}/res/appIcon/AppIcon.plist)
if(WIN32)
	set(TERITORIJA_WINAPP_ICON ${CMAKE_CURRENT_LIST_DIR}/res/appIcon/winAppIcon.rc)
else()
	set(TERITORIJA_WINAPP_ICON ${CMAKE_CURRENT_LIST_DIR}/res/appIcon/winAppIcon.cpp)
endif()

add_executable(${TERITORIJA_NAME} ${TERITORIJA_INCS} ${TERITORIJA_SOURCES} ${TERITORIJA_WINAPP_ICON})

source_group("inc" FILES ${TERITORIJA_INCS})
source_group("src" FILES ${TERITORIJA_SOURCES})

target_link_libraries(${TERITORIJA_NAME} ${CORE_LIB_NAME}
	debug ${MU_LIB_DEBUG} debug ${NATGUI_LIB_DEBUG} debug ${DP_LIB_DEBUG}
	optimized ${MU_LIB_RELEASE} optimized ${NATGUI_LIB_RELEASE} optimized ${DP_LIB_RELEASE})

setTargetPropertiesForGUIApp(${TERITORIJA_NAME} ${TERITORIJA_PLIST})
setAppIcon(${TERITORIJA_NAME} ${CMAKE_CURRENT_LIST_DIR})
setIDEPropertiesForGUIExecutable(${TERITORIJA_NAME} ${CMAKE_CURRENT_LIST_DIR})
setPlatformDLLPath(${TERITORIJA_NAME})
# Run in Xcode starts the Release build: Debug is several times slower and the game lags
set_target_properties(${TERITORIJA_NAME} PROPERTIES XCODE_SCHEME_LAUNCH_CONFIGURATION Release)
