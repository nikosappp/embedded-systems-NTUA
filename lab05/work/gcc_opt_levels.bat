@echo off
setlocal
set "OUT=%~dp0gcc_opt_levels.txt"
set "BIN=D:\AMDDesignTools\2026.2\gnu\aarch64\nt\aarch64-none\bin"
set "GCC=%BIN%\aarch64-none-elf-gcc.exe"
set "SRC=%TEMP%\gcc_empty.c"
type nul > "%SRC%"
> "%OUT%" echo === used: %GCC% ===
"%GCC%" --version >> "%OUT%" 2>&1
for %%L in (O0 O1 O2 O3) do (
  >> "%OUT%" echo ===== -%%L =====
  "%GCC%" -Q --help=optimizers -%%L -c "%SRC%" -o "%TEMP%\gcc_empty.o" >> "%OUT%" 2>&1
)
echo Done. Output written to gcc_opt_levels.txt
pause
