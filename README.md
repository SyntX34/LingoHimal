# LingoHimal

<p align="center">
  <img src="resources/icons/lingohimal.png" alt="LingoHimal Icon" width="128" height="128">
</p>

<p align="center">
  <a href="https://github.com/SyntX34/LingoHimal/actions/workflows/build-and-release.yml">
    <img src="https://github.com/SyntX34/LingoHimal/actions/workflows/build-and-release.yml/badge.svg" alt="Build Status">
  </a>
  <a href="https://github.com/SyntX34/LingoHimal/releases">
    <img src="https://img.shields.io/github/v/release/SyntX34/LingoHimal?include_prereleases&label=release" alt="Latest Release">
  </a>
  <a href="https://github.com/SyntX34/LingoHimal/releases">
    <img src="https://img.shields.io/github/downloads/SyntX34/LingoHimal/total?label=downloads" alt="Total Downloads">
  </a>
  <a href="https://github.com/SyntX34/LingoHimal/stargazers">
    <img src="https://img.shields.io/github/stars/SyntX34/LingoHimal?style=flat" alt="GitHub Stars">
  </a>
  <a href="https://github.com/SyntX34/LingoHimal/network/members">
    <img src="https://img.shields.io/github/forks/SyntX34/LingoHimal?style=flat" alt="GitHub Forks">
  </a>
  <a href="LICENSE">
    <img src="https://img.shields.io/github/license/SyntX34/LingoHimal" alt="License">
  </a>
</p>

Offline, privacy focused, open source C++20 translation software designed for Nepali, English, and extensible user imported language models.

All processing runs locally on your machine with no cloud APIs, no telemetry, no accounts, and no runtime internet requirements.

Repository: [https://github.com/SyntX34/LingoHimal](https://github.com/SyntX34/LingoHimal)

## Features (Phase 1 Core Foundation)

* Cross platform C++20 core library (`lingohimal_core`) with no GUI dependency
* Modular `ITranslationBackend` interface supporting custom user imported models and additional language pairs
* Local model manifest parsing, discovery, import, path traversal protection, and file verification
* Strict UTF-8 validation, codepoint counting, word counting, line splitting, and script based language detection (Devanagari and Latin)
* Thread safe bounded LRU translation cache with configurable entry limit
* Thread safe cancellation tokens and progress reporting
* Functional CLI (`lingohimal`) sharing the exact core engine
* Windows Inno Setup installer script (`installer/windows/LingoHimal.iss`)
* Automated unit tests via CTest

## Roadmap

* **Phase 1 (Complete):** Core C++20 library, model manager, language detector, cache, CLI, unit tests, CI workflow, installer script
* **Phase 2:** Qt 6 desktop GUI with live translation, history, settings, themes, and Devanagari rendering
* **Phase 3:** Document translation (TXT, MD, CSV, SRT, VTT, JSON, DOCX, text PDFs)
* **Phase 4:** Offline speech recognition (`whisper.cpp`), synthesis (`eSpeak NG` / Piper), and two way conversation mode
* **Phase 5:** Model quantization, memory profiling, and optional GPU acceleration
* **Phase 6:** Signed Windows, Linux, and macOS release packages

## Requirements

* CMake 3.20 or newer
* C++20 compiler (GCC 11+, Clang 14+, or MSVC 2022+)
* Ninja (recommended)
* Optional on Windows: Inno Setup 6 (`ISCC.exe`) for building the `.exe` installer

## Build and Test

```bash
git clone https://github.com/SyntX34/LingoHimal.git
cd LingoHimal
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

For a release build:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
```

## CLI Usage

```bash
lingohimal --version
lingohimal --help
lingohimal detect --text "म आज बजार जान्छु।"
lingohimal models list
lingohimal models import ./path/to/model_dir
lingohimal models verify
lingohimal devices list
lingohimal translate --from ne --to en --text "नमस्ते"
lingohimal translate --auto --text "Hello world"
```

When `--text` is omitted for `translate` or `detect`, input is read from `stdin` so commands can be piped.

When no translation backend model is loaded for a requested language pair, the CLI reports the missing model clearly with a non zero exit code instead of producing fake output.

## Offline Model Distribution

Language models are distributed separately from the application binary so users can install only the pairs they need (for example `en-ne`, `ne-en`, or any other pair supported by an installed backend).

Each model directory contains a `manifest.json`:

```json
{
  "id": "opus-en-ne",
  "name": "English to Nepali",
  "version": "1.0.0",
  "backend": "onnxruntime",
  "source_lang": "en",
  "target_lang": "ne"
}
```

Import a local model directory using:

```bash
lingohimal models import ./path/to/opus-en-ne
```

## Windows Installer

To build the Windows setup executable after staging binaries into `dist/stage-x64`:

```powershell
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" `
  /DMyAppVersion=0.1.0 `
  /DMyAppArch=x64 `
  /DMySourceDir=..\..\dist\stage-x64 `
  /DMyOutputDir=..\..\dist\out-x64 `
  installer\windows\LingoHimal.iss
```

## Security and Privacy

* Zero network requests, telemetry, or analytics at runtime
* No execution of imported model files or documents
* Path traversal checks on model import and verification
* Strict UTF-8 validation and bounded cache/input limits
* See [SECURITY.md](SECURITY.md) for reporting guidelines

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) and [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).

## Repository Activity

<p align="center">
  <a href="https://star-history.com/#SyntX34/LingoHimal&Date">
    <img src="https://api.star-history.com/svg?repos=SyntX34/LingoHimal&type=Date" alt="Star History Chart" width="720">
  </a>
</p>

## License

MIT License. Copyright (c) 2027 syntx. See [LICENSE](LICENSE).
