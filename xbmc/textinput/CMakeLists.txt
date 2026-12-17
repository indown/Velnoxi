set(SOURCES GUIDialogTextInput.cpp
            PhoneInput.cpp)

set(HEADERS GUIDialogTextInput.h
            PhoneInput.h
            TextKind.h)

if(TARGET ${APP_NAME_LC}::MicroHttpd)
  set(QRCODEGEN ${CMAKE_SOURCE_DIR}/lib/qrcodegen)
  set_source_files_properties(${QRCODEGEN}/qrcodegen.cpp PROPERTIES SKIP_LINTING ON)

  list(APPEND SOURCES PhoneInputPage.cpp
                      QRCode.cpp
                      ${QRCODEGEN}/qrcodegen.cpp)
  list(APPEND HEADERS PhoneInputPage.h
                      QRCode.h)
endif()

core_add_library(textinput)

if(QRCODEGEN)
  target_include_directories(${CORE_LIBRARY} SYSTEM PRIVATE ${QRCODEGEN})
endif()
