# Security Policy

## Scope

LingoHimal processes untrusted local inputs including user text, imported documents, model files, configuration files, audio streams, and file paths.

## Reporting a Vulnerability

Do not open a public issue for security vulnerabilities. Report suspected issues directly to the maintainers with:

* A clear description of the vulnerability
* Steps to reproduce
* Affected version and platform
* Potential impact

## Security Controls

* No network access, telemetry, or automatic uploads at runtime
* No execution of imported model files or documents
* Path validation to block directory traversal during model import and file operations
* Strict UTF-8 validation and bounded memory limits for caches and inputs
* Model manifest validation and integrity checksum verification before loading
* Safe C++20 ownership semantics (RAII, smart pointers, bounds checked containers)
* No sensitive user text logged by default
