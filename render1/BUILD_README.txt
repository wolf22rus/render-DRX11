GTA RenderHook - папка ТОЛЬКО ДЛЯ EXE (x64 драйвер)
====================================================

ЗАПУСК:  BUILD.bat

Собирает только gta_sa_render_driver.exe (x64).
Результат: D:\GAME\GTA\gta_sa_render_driver.exe
(скопировать в D:\GAME\GTA San Andreas\ вручную)

Что НЕ собирается здесь:
  - gta_sa_render_hook.asi (x86) — берётся из папки render
  - x86-батники убраны в render\_archive

Требуется:
  - VS Build Tools 18 (vcvarsall.bat, cmake, ninja)
  - vcpkg в C:\v\vcpkg
  - игра D:\GAME\GTA San Andreas