# Wine 10.0. Avoid extracting the full Wine tree for three unmodified headers.
set(ref b073859675060c9211fcbccfd90e4e87520dc2c2)
function(wine_file path hash)
    get_filename_component(name "${path}" NAME)
    vcpkg_download_distfile(file
        URLS "https://raw.githubusercontent.com/wine-mirror/wine/${ref}/${path}"
             "https://raw.githubusercontent.com/wine-mirror/wine/wine-10.0/${path}"
        FILENAME "wine-${ref}-${name}"
        SHA512 "${hash}"
    )
    if(name STREQUAL "COPYING.LIB")
        vcpkg_install_copyright(FILE_LIST "${file}")
    else()
        file(INSTALL "${file}" DESTINATION "${CURRENT_PACKAGES_DIR}/include" RENAME "${name}")
    endif()
endfunction()

wine_file(include/d3d8.h
    2dadf18a0d5d6bf7a3e1848754aaf294cae3b950ef6639aa32fba346194126a896ccecd48ac016122f5bd4fd7c49df72bf6099d5892cb38af499a66377142d3e)
wine_file(include/d3d8types.h
    3009f60072e0c459f11c545353ad6b994ceff800f4b07366de338951d763b68222281f592460fa7c180978f4f930da1516aea20cbec1e8b7c25b9c7ab30a2bde)
wine_file(include/d3d8caps.h
    101f9bd99b40c9f18994da8b3fabf62859eb689eb49aaf4386ec012cc37d251118031a3c62a211f6d7812cfc365b5f0bab2a2650a5e78d81356717cdee2aaf36)
wine_file(COPYING.LIB
    24acb0c867ba75d5b79d3e083884d5bdc8cf888feabf61492cae618ff6aaa8b786b8f1fff461031ec1184254bc8867bd85b50f8c2ef42b605192c47bfd170507)
