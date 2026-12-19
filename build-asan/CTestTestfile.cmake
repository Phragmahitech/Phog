# CMake generated Testfile for 
# Source directory: /home/claude/phog
# Build directory: /home/claude/phog/build-asan
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[engine]=] "/home/claude/phog/build-asan/PhogEngineTests")
set_tests_properties([=[engine]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/claude/phog/CMakeLists.txt;95;add_test;/home/claude/phog/CMakeLists.txt;0;")
add_test([=[plugin]=] "/home/claude/phog/build-asan/PhogPluginTests_artefacts/Debug/PhogPluginTests")
set_tests_properties([=[plugin]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/claude/phog/CMakeLists.txt;111;add_test;/home/claude/phog/CMakeLists.txt;0;")
subdirs("_deps/juce-build")
