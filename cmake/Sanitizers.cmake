# Optional sanitizer builds. Use a separate build folder for each, for example:
#   cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DDSG_SANITIZER=address
#   cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DDSG_SANITIZER=thread
#
# address = AddressSanitizer + UndefinedBehaviorSanitizer
# thread  = ThreadSanitizer (cannot be combined with address)

set(DSG_SANITIZER "" CACHE STRING "Sanitizer to enable: address, thread, or empty for none")
set_property(CACHE DSG_SANITIZER PROPERTY STRINGS "" address thread)

if(DSG_SANITIZER STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
    add_link_options(-fsanitize=address,undefined)
elseif(DSG_SANITIZER STREQUAL "thread")
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
elseif(NOT DSG_SANITIZER STREQUAL "")
    message(FATAL_ERROR "Unknown DSG_SANITIZER '${DSG_SANITIZER}'. Use address, thread, or leave empty.")
endif()
