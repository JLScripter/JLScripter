# Inventario de dependencias distribuídas

A fonte de versao e `installer/version.json`; `scripts/Generate-Sbom.ps1` registra hashes e versoes observadas no build. Principais dependencias incorporadas ou distribuidas: SQLite 3.53.4 (public domain), stb_image/stb_image_write (public domain/MIT), OpenSSL, libcurl, libarchive e runtimes GCC/MinGW/MSYS2. As DLLs esperadas sao a lista fechada `JLS_WINDOWS_RUNTIME_DLLS` em `CMakeLists.txt`; o runtime nao baixa DLL ausente.

Antes de release, execute o gerador de SBOM e revise advisories aplicaveis. Dependencias nao devem apontar para `latest`, `main` ou `master`; atualizacoes exigem versao identificavel, testes e novo SBOM.
