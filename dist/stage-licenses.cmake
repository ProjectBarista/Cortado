# Stage the notices that belong to this build before packaging it.
cmake_minimum_required(VERSION 3.21)
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(out "${root}/bin/licenses")
file(MAKE_DIRECTORY "${out}")
file(COPY "${root}/LICENSE.txt" DESTINATION "${out}")
file(COPY "${root}/dependencies/libbarista/LICENSE" "${root}/dependencies/libbarista/NOTICE.md"
     DESTINATION "${out}/libbarista")
file(COPY "${root}/dependencies/ih264d/NOTICE" DESTINATION "${out}/ih264d")

# Copy the actual vcpkg notices for this platform, including OpenSSL's Apache 2.0 text.
if(NOT DEFINED VCPKG_INSTALLED_DIR)
    set(VCPKG_INSTALLED_DIR "${root}/build/vcpkg_installed")
endif()
file(GLOB copyrights "${VCPKG_INSTALLED_DIR}/*/share/*/copyright")
if(NOT copyrights)
    message(FATAL_ERROR "No vcpkg notices in ${VCPKG_INSTALLED_DIR}. Build Cortado before staging licenses.")
endif()
foreach(notice IN LISTS copyrights)
    file(RELATIVE_PATH relative "${VCPKG_INSTALLED_DIR}" "${notice}")
    get_filename_component(directory "${relative}" DIRECTORY)
    file(COPY "${notice}" DESTINATION "${out}/${directory}")
endforeach()
