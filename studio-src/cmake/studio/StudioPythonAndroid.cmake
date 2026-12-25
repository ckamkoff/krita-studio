# Krita Studio: Python for Android.
#
# Krita's FindPythonLibrary, FindSIP and FindPyQt5 run the Python they find to
# ask it questions. When cross-compiling, that is the wrong Python: the target
# one cannot run here, and the build machine's has different answers. This file
# gives the answers instead, from the layer deps.d/20-python.sh built.
# The three Find modules include it first (patches/0020-pykrita-android.patch).

set(STUDIO_PYTHON_ROOT "${CMAKE_SOURCE_DIR}/.studio-python" CACHE PATH "Python layer built by deps.d/20-python.sh")

if(NOT EXISTS "${STUDIO_PYTHON_ROOT}/target/include")
    message(FATAL_ERROR "Krita Studio: no Python layer at ${STUDIO_PYTHON_ROOT}")
endif()

file(GLOB _studio_py_inc "${STUDIO_PYTHON_ROOT}/target/include/python3.*")
string(REGEX REPLACE ".*/python" "" PYTHON_SHORT_VERSION "${_studio_py_inc}")

# The interpreter that runs SIP is the host one, same version.
set(Python_EXECUTABLE "${STUDIO_PYTHON_ROOT}/host/bin/python${PYTHON_SHORT_VERSION}")
set(PYTHON_EXECUTABLE "${Python_EXECUTABLE}")
set(Python_Interpreter_FOUND TRUE)
set(Python_Development_FOUND TRUE)

# What gets compiled and linked is the target one.
set(PYTHON_INCLUDE_DIRS "${_studio_py_inc}")
set(PYTHON_INCLUDE_PATH "${_studio_py_inc}")
set(PYTHON_LIBRARY "${STUDIO_PYTHON_ROOT}/target/lib/libpython${PYTHON_SHORT_VERSION}.so")
set(PYTHON_LIBRARIES "${PYTHON_LIBRARY}")
set(PYTHON_SITE_PACKAGES_DIR "${STUDIO_PYTHON_ROOT}/target/lib/python${PYTHON_SHORT_VERSION}/site-packages")
set(KRITA_PYTHONPATH_V4 "")
set(KRITA_PYTHONPATH_V5 "${STUDIO_PYTHON_ROOT}/host/lib/python${PYTHON_SHORT_VERSION}/site-packages")

execute_process(
    COMMAND "${Python_EXECUTABLE}" -c "import sipbuild.version as v; print('%06x;%s' % (v.SIP_VERSION, v.SIP_VERSION_STR))"
    OUTPUT_VARIABLE _studio_sip OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
list(GET _studio_sip 0 SIP_VERSION)
list(GET _studio_sip 1 SIP_VERSION_STR)
set(SIP_EXECUTABLE "${STUDIO_PYTHON_ROOT}/host/lib/python${PYTHON_SHORT_VERSION}/site-packages/bin/sip-build")

# PyQt5: the tags its own build recorded next to the .sip files.
set(PYQT5_SIP_DIR "${PYTHON_SITE_PACKAGES_DIR}/PyQt5/bindings")
execute_process(
    COMMAND "${Python_EXECUTABLE}" -c "import sys, tomllib; print(';'.join(tomllib.load(open(sys.argv[1], 'rb'))['module-tags']))"
            "${PYQT5_SIP_DIR}/QtCore/QtCore.toml"
    OUTPUT_VARIABLE PYQT5_SIP_TAGS OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
set(PYQT5_SIP_NAME "PyQt5.sip")
foreach(_t ${PYQT5_SIP_TAGS})
    if(_t MATCHES "^Qt_5")
        set(PYQT5_VERSION_TAG "${_t}")
    endif()
endforeach()

message(STATUS "Krita Studio: Python ${PYTHON_SHORT_VERSION} for ${ANDROID_ABI}, SIP ${SIP_VERSION_STR}, PyQt5 tags ${PYQT5_SIP_TAGS}")
