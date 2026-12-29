#!/bin/sh
# compila o servidor e o núcleo para os testes no PC
cd "$(dirname "$0")" || exit 1
export PATH=/c/devkitPro/msys2/clang64/bin:$PATH
/c/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe -nologo -codepage:65001 -optimize+ -out:ServidorTeste.exe -r:System.Core.dll ServidorTeste.cs FtpServer.cs &&
clang -O2 -w -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_STDIO -c -o miniz.o ../terceiros/miniz.c &&
clang++ -std=c++17 -O2 -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES -Wall -Wno-deprecated-declarations -o teste.exe teste.cpp plat_pc.cpp ../core/*.cpp miniz.o -lz -lws2_32 -static
