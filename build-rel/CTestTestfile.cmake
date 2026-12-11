# CMake generated Testfile for 
# Source directory: /home/user/prism-ui
# Build directory: /home/user/prism-ui/build-rel
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(unit_tests "/home/user/prism-ui/build-rel/bin/prism_tests")
set_tests_properties(unit_tests PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/home/user/prism-ui/build-rel/bin/prism_tests" _BACKTRACE_TRIPLES "/home/user/prism-ui/CMakeLists.txt;135;add_test;/home/user/prism-ui/CMakeLists.txt;0;")
add_test(c_abi_test "/home/user/prism-ui/build-rel/bin/prism_c_abi_test")
set_tests_properties(c_abi_test PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/home/user/prism-ui/build-rel/bin/prism_c_abi_test" _BACKTRACE_TRIPLES "/home/user/prism-ui/CMakeLists.txt;145;add_test;/home/user/prism-ui/CMakeLists.txt;0;")
add_test(python_binding_test "/usr/bin/python3.11" "/home/user/prism-ui/bindings/python/test_binding.py")
set_tests_properties(python_binding_test PROPERTIES  ENVIRONMENT "PRISMGUI_LIBRARY=/home/user/prism-ui/build-rel/libprismgui.so.0.1.0;PRISMGUI_ROOT=/home/user/prism-ui" _CMAKE_TEST_BUILD_DEPENDS "" _BACKTRACE_TRIPLES "/home/user/prism-ui/CMakeLists.txt;150;add_test;/home/user/prism-ui/CMakeLists.txt;0;")
