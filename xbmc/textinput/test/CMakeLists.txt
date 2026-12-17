if(TARGET ${APP_NAME_LC}::MicroHttpd)
  set(SOURCES TestPhoneInput.cpp)

  core_add_test_library(textinput_test)
endif()
