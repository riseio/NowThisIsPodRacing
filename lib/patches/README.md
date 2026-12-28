# Dependency patches

These patches apply to the pinned dependency revisions in `lib/`, including
their nested submodules. Apply each patch from its dependency directory with
`git apply <patch>`.

| Patch | Dependency directory |
| --- | --- |
| N64ModernRuntime.patch | lib/N64ModernRuntime |
| RecompFrontend.patch | lib/RecompFrontend |
| rt64.patch | lib/rt64 |
| plume.patch | lib/rt64/src/contrib/plume |
| re-spirv.patch | lib/rt64/src/contrib/re-spirv |
| libdatachannel.patch | lib/libdatachannel |
| libjuice.patch | lib/libdatachannel/deps/libjuice |
| libplum.patch | lib/libplum |

`rt64.patch` also moves `lib/rt64/src/contrib/dxc` to `0cffb90de0cd6a302b6df5db99c7f04a31b5ecc3`.
Check that revision out there after applying the patch.
