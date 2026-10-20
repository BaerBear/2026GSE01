# Vendored loader dependencies

Unmodified upstream headers; no runtime network access or package install is required.

- cgltf 1.15 — https://github.com/jkuhlmann/cgltf/tree/v1.15 — MIT, license in cgltf/LICENSE and header.
  - Source: https://raw.githubusercontent.com/jkuhlmann/cgltf/v1.15/cgltf.h
  - SHA-256: e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec
  - Implementation is compiled only in ModelAsset.cpp.
- nlohmann/json 3.12.0 — https://github.com/nlohmann/json/tree/v3.12.0 — MIT, license in nlohmann/LICENSE.MIT.
  - Source: https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp
  - SHA-256: aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63

Format reference: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html

Updates must be deliberate: review upstream changes, retain licenses, update these versions/hashes, and run the opt-in --check-art suite. Headers above were downloaded from the pinned upstream release URLs; local engine adapters are separate files.
