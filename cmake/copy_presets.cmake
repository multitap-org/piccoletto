# Copies a shader preset folder (deps/piccolo-shaders, deps/piccolo-shaders-legacy)
# to DESTINATION, without the submodule's .git file (its README, LICENSES and
# include/ stay: the presets #include from there). Run as:
#   cmake -DSOURCE=<deps/piccolo-shaders> -DDESTINATION=<.../shaders/presets> -P copy_presets.cmake
# Copies over what's there and removes nothing. The same script as piccolo's.

if(NOT SOURCE OR NOT DESTINATION)
    message(FATAL_ERROR "copy_presets.cmake needs SOURCE and DESTINATION")
endif()

file(MAKE_DIRECTORY "${DESTINATION}")
file(COPY "${SOURCE}/" DESTINATION "${DESTINATION}"
     PATTERN ".git" EXCLUDE)
