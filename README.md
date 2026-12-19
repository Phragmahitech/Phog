# Phog

Synthé d'atmos et de nappes (VST3, instrument) de Phragma : nappe polyphonique (WAVE ou NOISE),
épices (PING / PLUCK / DUST), air, évolution lente, reverb, ducking et coupe-bas.

Construit avec JUCE 8 (CMake). Voir `INSTALLATION.txt`.

    cmake -S . -B build -DPHOG_BUILD_TESTS=ON
    cmake --build build --target Phog_VST3 PhogEngineTests
