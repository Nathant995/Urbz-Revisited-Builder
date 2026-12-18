# Source credits and scope

Urbz Revisited is an unofficial UWP adaptation maintained for this build by S3RVStudios. The included Windows builder, UWP integration, rendering and streaming modifications are provided in source form. This package preserves the licences on the components below. No blanket licence is asserted over the game, artwork, trademarks or separate title-specific upstream project.

| Component | Origin and terms |
| --- | --- |
| Runtime base, recompiler and layout metadata | [XboxXBERecomp](https://github.com/abilliontokens/XboxXBERecomp/tree/07ae85cb9dfcb5fb6338ef374e7e1622335b5fcd), MIT, see SDK-LICENSE.txt. UWP, MSVC and runtime changes are local modifications. |
| Title-specific configuration and hooks | [urbz-recomp revision aac2198](https://github.com/abilliontokens/urbz-recomp/tree/aac2198e767fece3d690863fab6ff3d42776fb3f). Seven files obtained separately for the local build. Their hashes and paths are in Tools/upstream.go. No licence for that repository is inferred from the SDK. |
| Zydis and Zycore | See Recompiler/zydis/LICENSE and Recompiler/zycore/LICENSE. |
| Dear ImGui and toml++ | See Vendor/imgui/LICENSE.txt, Vendor/toml++/LICENSE and THIRD_PARTY.txt. |
| SMAA | See SMAA-LICENSE.txt and Source/gpu/smaa/LICENSE.txt. |
| Go standard library | See Tools/GO-LICENSE.txt for the local packer. |
| Presentation assets | Project-supplied splash and tile artwork in Package/Brand. Third-party branding and marks remain subject to their owners' rights. |

Use your own disc and only inputs you are entitled to use. The locally generated executable, game assets, disc and completed package are outside the source distribution. No rights to distribute them are granted here.
