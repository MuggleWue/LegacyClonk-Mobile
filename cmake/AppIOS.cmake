# The app bundle for iPhone and iPad. tools/ios/build.sh runs CMake with the right options.

set(LC_IOS_BUNDLE_ID "io.github.mugglewue.legacyclonk" CACHE STRING "Identifier of the app; has to be unique when signing with your own Apple ID")
set(LC_IOS_BUILD_NUMBER "" CACHE STRING "Tells uploads of the same version apart; default: the version")
set(LC_IOS_GAME_DATA "" CACHE PATH "Folder with the packed game data (tools/pack_game_data.py --directory)")

if (NOT CMAKE_GENERATOR STREQUAL "Xcode")
	message(FATAL_ERROR "The app for iPhone and iPad needs the Xcode generator.")
endif ()
if (NOT EXISTS "${LC_IOS_GAME_DATA}/System.c4g" OR NOT LC_IOS_GAME_DATA MATCHES "/game$")
	message(FATAL_ERROR "Set LC_IOS_GAME_DATA to the packed game data in a folder named game (see tools/ios/build.sh).")
endif ()
if (NOT LC_IOS_BUILD_NUMBER)
	set(LC_IOS_BUILD_NUMBER "${LC_APP_VERSION}")
endif ()

target_sources(clonk PRIVATE src/C4MobileIOS.h src/C4MobileIOS.mm src/C4ImagePickerIOS.mm)
target_link_libraries(clonk "-framework UIKit" "-framework PhotosUI" "-framework Foundation")
target_compile_definitions(clonk PRIVATE GLES_SILENCE_DEPRECATION)
set_target_properties(clonk PROPERTIES
	OUTPUT_NAME LegacyClonk
	MACOSX_BUNDLE ON
	MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/ios/Info.plist.in"
	XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${LC_IOS_BUNDLE_ID}"
	XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
	XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
	XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES
	XCODE_GENERATE_SCHEME ON
)

set(RESOURCES "${CMAKE_SOURCE_DIR}/ios/Assets.xcassets" "${CMAKE_SOURCE_DIR}/ios/PrivacyInfo.xcprivacy")
target_sources(clonk PRIVATE ${RESOURCES})
set_source_files_properties(${RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
# Xcode copies these folders as they are
set(FOLDERS "${LC_IOS_GAME_DATA}" "${CMAKE_SOURCE_DIR}/ios/de.lproj" "${CMAKE_SOURCE_DIR}/ios/en.lproj")
target_sources(clonk PRIVATE ${FOLDERS})
set_source_files_properties(${FOLDERS} PROPERTIES
	MACOSX_PACKAGE_LOCATION Resources
	XCODE_LAST_KNOWN_FILE_TYPE folder)
