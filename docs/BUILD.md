# Building the IPA

The IPA is built on Windows, without a Mac. The build recompiles the game from your own
copy of it, so it needs the game's disc image and Title Update 3 as well as the toolchains.
[HOW_IT_WORKS.md](HOW_IT_WORKS.md) explains what each step does.

## 1. Install the tools

| Tool                                                                                 | Notes                                                                                                                               |
| ------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------- |
| Windows 10 or 11, x64                                                                |                                                                                                                                     |
| [Python](https://www.python.org/) 3.10 or newer                                      | then `pip install pillow pyyaml`                                                                                                    |
| [LLVM](https://github.com/llvm/llvm-project/releases)                                | clang and lld; tested with 23.1                                                                                                     |
| [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) 2026 (18) | the "Desktop development with C++" workload, with CMake. It builds XenonRecomp and the two small tools that read the game's program |
| [Git for Windows](https://git-scm.com/)                                              | `git` on PATH; its `bash.exe` runs FFmpeg's configure                                                                               |

## 2. Get the toolchains

Put them anywhere; `toolchain/` in the project folder is ignored by git, so it is a good
place.

**XenonRecomp**, at the commit this project's patch is for, with its submodules. The build
applies `recomp/xenonrecomp.patch` to it and builds it.

```powershell
git clone --recursive https://github.com/hedge-dev/XenonRecomp.git toolchain/XenonRecomp
```

```powershell
git -C toolchain/XenonRecomp checkout ddd128b
```

```powershell
git -C toolchain/XenonRecomp submodule update --init --recursive
```

**FFmpeg** n9.1. Only its audio decoders are built.

```powershell
git clone --depth 1 --branch n9.1 https://github.com/FFmpeg/FFmpeg.git toolchain/ffmpeg
```

**The iPhoneOS SDK** (27.2), from Xcode. Download `Xcode_27.2.xip` from
[Apple's developer downloads](https://developer.apple.com/download/all/) (an Apple account
is enough), then take the SDK out of it:

```powershell
python tools/extract_sdk.py Xcode_27.2.xip toolchain/sdk
```

That makes `toolchain/sdk/iPhoneOS27.2.sdk`.

## 3. The game

- **The disc image**: the US Xbox 360 disc of Need for Speed Shift as an `.iso` (Title ID
  `454108B4`, Media ID `1C48E402`), dumped from your own disc.
- **Title Update 3**: `TU3.zip` with the title-update packages, or just the package for the
  US disc.

## 4. toolchain.yml

Copy `toolchain-example.yml` to `toolchain.yml` at the project root and set where each of
the above is. Relative paths are relative to the file itself. `toolchain.yml` isn't
committed. A toolchain file kept elsewhere is passed with `--toolchains <file>`.

## 5. version.yml

The app's version is in `version.yml` at the project root:

```yaml
version: 0.1.0
```

It must be one to three numbers separated by dots, with `-1`, `-2` ... after them for a test build (`0.1.1-1`). `--version` overrides it for one build.

## 6. Build

```powershell
python tools/build_ipa.py
```

Or, with a toolchain file elsewhere and another version:

```powershell
python tools/build_ipa.py --toolchains D:/Shift/toolchain.yml --version 0.1.0
```

The IPA is `builds/Shift-<version>.ipa`. The first build takes a while: it builds
XenonRecomp, recompiles the game and compiles about 330 files of generated code. After
that, a step only runs again when what it reads has changed. Build output is in `out/`;
deleting it starts over.

The steps, in order:

1. XenonRecomp: applies `recomp/xenonrecomp.patch` to the clone, builds it
2. `out/xexdump.exe` and `out/xexpatch.exe` (from `tools/xexdump/`)
3. `tools/tu3.py`: the game's program, with Title Update 3 applied, to `out/private/tu3`
4. `tools/recomp.py`: the program recompiled to C++, in `out/recomp/ppc`
5. `tools/build_guest.py`: that code compiled for arm64
6. `tools/build_ffmpeg.py`: FFmpeg's XMA decoder (with a few changes, listed in that file)
7. The app, linked and packed into the IPA

The app builds the game's shaders before its first start, from a list (`assets/pipelines.txt`). What
a phone met beyond that list is in `cache/pipelines.bin`, in the app's folder in the Files app. Put that
file at the project root and the next build adds it to the list and the IPA. The file has shaders of
the game in it, so git ignores it; the list has none. Most of Shift's shaders are in its packed data and not in
its program, where the list could point at them: those are kept in `shaders.local.bin` at the project root, which git
ignores too. Without that file the build works all the same, but the app stutters more the first time it draws something.
Both files are also found in the folder your `toolchain.yml` is in, for a build from another checkout.

## 7. Install

The IPA is unsigned. Sign and install it with your sideloading tool of choice. Then put the
disc image (and DLC, if you have any) in the app's folder in the Files app: see the
[README](../README.md).

## Building with GitHub Actions

`.github/workflows/build-ipa.yml` builds the IPA on your own machine and makes a draft release of it. It needs a
[self-hosted runner](https://docs.github.com/en/actions/hosting-your-own-runners) (Windows, x64) registered to the repo,
on a machine that has all of the above, with `python` and `git` on PATH.

1. Set the version in `version.yml` and push it. It must not have a release or tag yet.
2. In the Actions tab pick **build-ipa**, then **Run workflow**, and give the full path of `toolchain.yml` on the
   runner's machine, such as `D:/Shift/toolchain.yml`.
3. The draft release has the version as its tag and title, and the IPA attached. Check it and publish it on GitHub.
