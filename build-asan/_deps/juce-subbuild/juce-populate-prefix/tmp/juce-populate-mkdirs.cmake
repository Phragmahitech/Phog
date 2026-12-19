# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

file(MAKE_DIRECTORY
  "/home/claude/phog/build-asan/_deps/juce-src"
  "/home/claude/phog/build-asan/_deps/juce-build"
  "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix"
  "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix/tmp"
  "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix/src/juce-populate-stamp"
  "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix/src"
  "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix/src/juce-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix/src/juce-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/home/claude/phog/build-asan/_deps/juce-subbuild/juce-populate-prefix/src/juce-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
