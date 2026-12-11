#pragma once

// The application version: the single place to change it.
// Used by the exe's version resource (RadSwitch2.rc), the About box and the crash log.
// The installer reads it back from the built exe, so Apps & features shows the same version.
#define RADSWITCH2_VERSION_MAJOR 1
#define RADSWITCH2_VERSION_MINOR 2
#define RADSWITCH2_VERSION_PATCH 0
// Pre-release label, with its leading hyphen ("-beta", "-rc.1"), or "" for a release. A release is tagged
// v1.2.3 and a pre-release v1.2.3-beta: the release workflow checks the tag matches (see README).
#define RADSWITCH2_VERSION_SUFFIX "-beta"

#define RADSWITCH2_STRINGIZE2(x) #x
#define RADSWITCH2_STRINGIZE(x) RADSWITCH2_STRINGIZE2(x)

// "1.1.0", for FileVersion, which should be numbers only
#define RADSWITCH2_VERSION_NUMBER_STRING \
    RADSWITCH2_STRINGIZE(RADSWITCH2_VERSION_MAJOR) "." \
    RADSWITCH2_STRINGIZE(RADSWITCH2_VERSION_MINOR) "." \
    RADSWITCH2_STRINGIZE(RADSWITCH2_VERSION_PATCH)
// "1.1.0-beta": the version as shown (ProductVersion, About box, crash log, installer)
#define RADSWITCH2_VERSION_STRING RADSWITCH2_VERSION_NUMBER_STRING RADSWITCH2_VERSION_SUFFIX
// 1,1,0,0 for the numeric FILEVERSION / PRODUCTVERSION fields
#define RADSWITCH2_VERSION_NUMBERS \
    RADSWITCH2_VERSION_MAJOR,RADSWITCH2_VERSION_MINOR,RADSWITCH2_VERSION_PATCH,0

#define RADSWITCH2_VERSION_WSTRING _CRT_WIDE(RADSWITCH2_VERSION_STRING)
